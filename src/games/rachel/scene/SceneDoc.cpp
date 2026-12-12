#include "games/rachel/scene/SceneDoc.h"

#include <cstdlib>
#include <cstring>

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
  readSets(n.child("out_sets"), st.outSets);
  st.inScript = rawText(n.child("in_script"));
  st.outScript = rawText(n.child("out_script"));
  st.inWindowScript = rawText(n.child("in_window_script"));
  st.outWindowScript = rawText(n.child("out_window_script"));
}

void readObject(const pugi::xml_node& n, ObjectDoc& obj) {
  obj.type = n.attribute("type").value();
  obj.id = n.attribute("id").value();
  obj.attrs = attrsOf(n, {"type", "id"});
  for (pugi::xml_node s = n.child("states").child("st"); s; s = s.next_sibling("st")) {
    obj.states.emplace_back();
    readState(s, obj.states.back());
  }
  readHandler(n.child("on_mouse_in"), obj.mouseIn);
  readHandler(n.child("on_mouse_out"), obj.mouseOut);
  readHandler(n.child("on_mouse_down"), obj.mouseDown);
  readHandler(n.child("on_mouse_up"), obj.mouseUp);
  for (pugi::xml_node c = n.child("objects").child("object"); c; c = c.next_sibling("object")) {
    obj.children.emplace_back();
    readObject(c, obj.children.back());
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
  for (pugi::xml_node r = root.child("resources"); r; r = r.next_sibling("resources"))
    out.resources.emplace_back(r.attribute("id").value());
  for (pugi::xml_node o = root.child("objects").child("object"); o; o = o.next_sibling("object")) {
    out.objects.emplace_back();
    readObject(o, out.objects.back());
  }
  return true;
}

}  // namespace choco::games::rachel
