#include "games/rachel/scene/SceneDoc.h"

#include <cstdlib>
#include <cstring>
#include <map>
#include <string>

#include "assets/Xml.h"

namespace choco::games::rachel {

const std::string& Attrs::empty() {
  static const std::string e;
  return e;
}

const std::string& Attrs::get(std::string_view key, const std::string& def) const {
  auto it = map_.find(std::string(key));
  return it == map_.end() ? def : it->second;
}

double Attrs::number(std::string_view key, double def) const {
  auto it = map_.find(std::string(key));
  if (it == map_.end()) return def;
  const char* s = it->second.c_str();
  char* end = nullptr;
  const double v = std::strtod(s, &end);
  return end == s ? def : v;
}

gfx::PointF Attrs::point(std::string_view key, gfx::PointF def) const {
  auto it = map_.find(std::string(key));
  if (it == map_.end()) return def;
  const std::vector<double> v = parseNumbers(it->second);
  if (v.size() < 2) return def;
  return {static_cast<float>(v[0]), static_cast<float>(v[1])};
}

std::vector<double> parseNumbers(std::string_view text) {
  std::vector<double> out;
  std::string item;
  auto flush = [&] {
    if (item.empty()) return;
    char* end = nullptr;
    const double v = std::strtod(item.c_str(), &end);
    if (end != item.c_str()) out.push_back(v);
    item.clear();
  };
  for (char c : text) {
    if (c == ',' || c == ' ' || c == '\t' || c == '\n' || c == '\r') flush();
    else item += c;
  }
  flush();
  return out;
}

const StateDoc* ObjectDoc::state(std::string_view stateId) const {
  for (const StateDoc& s : states)
    if (s.id == stateId) return &s;
  return nullptr;
}

namespace {

// The character data of an element as written: whitespace kept, so Lua error lines stay meaningful.
std::string rawText(const pugi::xml_node& n) {
  std::string out;
  for (pugi::xml_node c = n.first_child(); c; c = c.next_sibling())
    if (c.type() == pugi::node_pcdata || c.type() == pugi::node_cdata) out += c.value();
  return out;
}

Attrs attrsOf(const pugi::xml_node& n, std::initializer_list<const char*> skip) {
  Attrs a;
  for (pugi::xml_attribute at = n.first_attribute(); at; at = at.next_attribute()) {
    bool skipped = false;
    for (const char* s : skip) skipped = skipped || std::strcmp(at.name(), s) == 0;
    if (!skipped) a.set(at.name(), at.value());
  }
  return a;
}

void readSets(const pugi::xml_node& parent, std::vector<SetDoc>& out) {
  for (pugi::xml_node s = parent.child("set"); s; s = s.next_sibling("set")) {
    SetDoc set;
    const pugi::xml_attribute type = s.attribute("type");
    set.type = type ? type.as_int(-1) : -1;
    set.object = s.attribute("object").value();
    set.attrs = attrsOf(s, {"type", "object"});
    out.push_back(std::move(set));
  }
}

void readHandler(const pugi::xml_node& n, MouseHandlerDoc& h) {
  if (!n) return;
  h.present = true;
  if (pugi::xml_node w = n.child("watch")) h.watchT = w.attribute("t").as_int(-1);
  h.script = rawText(n.child("script"));
  h.windowScript = rawText(n.child("window_script"));
  readSets(n.child("sets"), h.sets);
}

void readState(const pugi::xml_node& n, StateDoc& st) {
  st.id = n.attribute("id").value();
  st.attrs = attrsOf(n, {"id"});
  for (pugi::xml_node a = n.child("animators").child("animator"); a; a = a.next_sibling("animator"))
    st.animators.push_back({a.attribute("type").value(), attrsOf(a, {"type"})});
  readSets(n.child("in_sets"), st.inSets);
  // Map level_template and many other states put enter sets in <sets>, not <in_sets>.
  if (st.inSets.empty()) readSets(n.child("sets"), st.inSets);
  readSets(n.child("out_sets"), st.outSets);
  st.inScript = rawText(n.child("in_script"));
  // Shipped scenes put a state's enter script in <script>, not <in_script>.
  if (st.inScript.empty()) st.inScript = rawText(n.child("script"));
  st.outScript = rawText(n.child("out_script"));
  st.inWindowScript = rawText(n.child("in_window_script"));
  st.outWindowScript = rawText(n.child("out_window_script"));
}

// A <template> in <templates>: its child markup, and the attributes other than name (the %param% defaults).
struct TemplateDoc {
  std::map<std::string, std::string> defaults;
  std::string inner;
  bool statesOnly = false;  // the body is bare <st> elements (a states template)
};

struct XmlWriter : pugi::xml_writer {
  std::string out;
  void write(const void* data, std::size_t size) override { out.append(static_cast<const char*>(data), size); }
};

std::string nodeInner(const pugi::xml_node& n) {
  XmlWriter w;
  for (pugi::xml_node c = n.first_child(); c; c = c.next_sibling())
    c.print(w, "", pugi::format_raw | pugi::format_no_declaration);
  return w.out;
}

void replaceAll(std::string& s, const std::string& from, const std::string& to) {
  if (from.empty()) return;
  for (std::size_t i = 0; (i = s.find(from, i)) != std::string::npos; i += to.size()) s.replace(i, from.size(), to);
}

std::string substitute(std::string xml, const std::map<std::string, std::string>& params) {
  for (const auto& [key, value] : params) replaceAll(xml, "%" + key + "%", value);
  return xml;
}

using TemplateMap = std::map<std::string, TemplateDoc>;

void readObject(const pugi::xml_node& n, ObjectDoc& obj, const TemplateMap& templates);

void mergeTemplate(ObjectDoc& obj, const ObjectDoc& extra) {
  if (obj.states.empty()) obj.states = extra.states;
  if (!obj.mouseIn.present) obj.mouseIn = extra.mouseIn;
  if (!obj.mouseOut.present) obj.mouseOut = extra.mouseOut;
  if (!obj.mouseDown.present) obj.mouseDown = extra.mouseDown;
  if (!obj.mouseUp.present) obj.mouseUp = extra.mouseUp;
  obj.children.insert(obj.children.end(), extra.children.begin(), extra.children.end());
}

// Instance a template. `params` already includes the template's defaults. A states template is wrapped so its <st>
// elements land in the object's state list; any other template is the body of an object (states, mouse handlers, children).
bool instantiate(const TemplateDoc& t, const std::map<std::string, std::string>& params, const TemplateMap& templates,
                 ObjectDoc& out) {
  const std::string body = substitute(t.inner, params);
  const std::string wrapped = t.statesOnly ? "<object><states>" + body + "</states></object>" : "<object>" + body + "</object>";
  assets::Xml xml;
  if (!xml.parse(wrapped)) return false;
  readObject(xml.root(), out, templates);
  return true;
}

std::map<std::string, std::string> paramsOf(const TemplateDoc& t, const pugi::xml_node& params) {
  std::map<std::string, std::string> out = t.defaults;
  for (pugi::xml_attribute at = params.first_attribute(); at; at = at.next_attribute()) out[at.name()] = at.value();
  return out;
}

void readStates(const pugi::xml_node& states, ObjectDoc& obj, const TemplateMap& templates) {
  const char* name = states.attribute("template").value();
  if (name[0] != '\0') {
    auto it = templates.find(name);
    if (it != templates.end()) {
      ObjectDoc extra;
      if (instantiate(it->second, paramsOf(it->second, states.child("params")), templates, extra)) obj.states = std::move(extra.states);
      return;
    }
  }
  for (pugi::xml_node s = states.child("st"); s; s = s.next_sibling("st")) {
    obj.states.emplace_back();
    readState(s, obj.states.back());
  }
}

void readObject(const pugi::xml_node& n, ObjectDoc& obj, const TemplateMap& templates) {
  obj.type = n.attribute("type").value();
  obj.id = n.attribute("id").value();
  obj.attrs = attrsOf(n, {"type", "id"});
  readStates(n.child("states"), obj, templates);
  readHandler(n.child("on_mouse_in"), obj.mouseIn);
  readHandler(n.child("on_mouse_out"), obj.mouseOut);
  readHandler(n.child("on_mouse_down"), obj.mouseDown);
  readHandler(n.child("on_mouse_up"), obj.mouseUp);
  for (pugi::xml_node c = n.child("objects").child("object"); c; c = c.next_sibling("object")) {
    obj.children.emplace_back();
    readObject(c, obj.children.back(), templates);
  }
  const char* name = n.attribute("template").value();
  if (name[0] == '\0') return;
  auto it = templates.find(name);
  if (it == templates.end()) return;
  ObjectDoc extra;
  if (instantiate(it->second, paramsOf(it->second, n.child("params")), templates, extra)) mergeTemplate(obj, extra);
}

void collectTemplates(const pugi::xml_node& n, TemplateMap& out) {
  for (pugi::xml_node c = n.first_child(); c; c = c.next_sibling()) {
    if (std::strcmp(c.name(), "template") != 0) {
      collectTemplates(c, out);
      continue;
    }
    const char* name = c.attribute("name").value();
    if (name[0] == '\0') continue;
    TemplateDoc t;
    bool any = false, onlyStates = true;
    for (pugi::xml_node k = c.first_child(); k; k = k.next_sibling()) {
      if (k.type() != pugi::node_element) continue;
      any = true;
      if (std::strcmp(k.name(), "st") != 0) onlyStates = false;
    }
    t.statesOnly = any && onlyStates;
    t.inner = nodeInner(c);
    for (pugi::xml_attribute at = c.first_attribute(); at; at = at.next_attribute())
      if (std::strcmp(at.name(), "name") != 0) t.defaults[at.name()] = at.value();
    out[name] = std::move(t);
  }
}

}  // namespace

bool SceneDoc::parse(std::string_view text, SceneDoc& out, std::string& error) {
  assets::Xml xml;
  if (!xml.parse(text)) {
    error = xml.error();
    return false;
  }
  const pugi::xml_node root = xml.root();
  if (std::strcmp(root.name(), "scene") != 0) {
    error = std::string("root element is <") + root.name() + ">, not <scene>";
    return false;
  }
  out = SceneDoc{};
  out.id = root.attribute("id").value();
  TemplateMap templates;
  for (pugi::xml_node t = root.child("templates"); t; t = t.next_sibling("templates")) collectTemplates(t, templates);
  for (pugi::xml_node r = root.child("resources"); r; r = r.next_sibling("resources"))
    out.resources.emplace_back(r.attribute("id").value());
  for (pugi::xml_node table = root.child("states_table"); table; table = table.next_sibling("states_table")) {
    for (pugi::xml_node pack = table.child("states"); pack; pack = pack.next_sibling("states")) {
      const char* name = pack.attribute("id").value();
      if (name[0] == '\0') continue;
      ObjectDoc holder;
      readStates(pack, holder, templates);
      out.stateTables[name] = std::move(holder.states);
    }
  }
  for (pugi::xml_node o = root.child("objects").child("object"); o; o = o.next_sibling("object")) {
    out.objects.emplace_back();
    readObject(o, out.objects.back(), templates);
  }
  return true;
}

}  // namespace choco::games::rachel
