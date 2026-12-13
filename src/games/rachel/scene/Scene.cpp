#include "games/rachel/scene/Scene.h"

#include <deque>

#include "assets/AssetFS.h"
#include "gfx/TextureCache.h"
#include "gfx/text/TextLayout.h"

namespace choco::games::rachel {

namespace {
constexpr int kMaxDepth = 64;
}  // namespace

Scene::Scene(SceneHost& host, gfx::TextureCache* textures, gfx::text::TextSystem* text)
    : host_(host), textures_(textures), text_(text) {}

Scene::~Scene() = default;

void Scene::warnOnce(const std::string& line) {
  if (warned_.insert(line).second) host_.log(line);
}

const std::vector<StateDoc>* Scene::stateTable(std::string_view id) const {
  if (!doc_) return nullptr;
  auto it = doc_->stateTables.find(std::string(id));
  return it == doc_->stateTables.end() ? nullptr : &it->second;
}

bool Scene::load(const assets::AssetFS& fs, const std::string& sxmPath, std::string& error) {
  const std::optional<std::string> sxm = fs.readText(sxmPath);
  if (!sxm) {
    error = sxmPath + " is not in the assets";
    return false;
  }
  auto doc = std::make_unique<SceneDoc>();
  if (!SceneDoc::parse(*sxm, *doc, error)) {
    error = sxmPath + ": " + error;
    return false;
  }
  path_ = sxmPath;
  for (const std::string& rxmPath : doc->resources) {
    const std::optional<std::string> rxm = fs.readText(rxmPath);
    Atlas part;
    std::string why;
    if (!rxm) {
      warnOnce("[rachel] scene " + sxmPath + ": atlas " + rxmPath + " is not in the assets");
    } else if (!part.parse(*rxm, why)) {
      warnOnce("[rachel] scene " + sxmPath + ": atlas " + rxmPath + ": " + why);
    } else {
      atlas_.merge(part);
    }
  }
  doc_ = std::move(doc);
  roots_.clear();
  for (const ObjectDoc& o : doc_->objects) build(o, nullptr, roots_);
  return true;
}

bool Scene::loadText(std::string_view sxm, std::string_view rxm, std::string& error) {
  auto doc = std::make_unique<SceneDoc>();
  if (!SceneDoc::parse(sxm, *doc, error)) return false;
  if (!rxm.empty() && !atlas_.parse(rxm, error)) return false;
  path_ = doc->id;
  doc_ = std::move(doc);
  roots_.clear();
  for (const ObjectDoc& o : doc_->objects) build(o, nullptr, roots_);
  return true;
}

void Scene::build(const ObjectDoc& doc, SceneObject* parent, std::vector<std::unique_ptr<SceneObject>>& into) {
  auto obj = std::make_unique<SceneObject>(doc, parent);
  if (doc.type == "TTextObject" || doc.type == "TShadowTextObject") obj->kind = ObjectKind::Text;
  else if (doc.type == "TButtonLogo") obj->kind = ObjectKind::ButtonLogo;
  if (!doc.type.empty() && doc.type != "TImageObject" && doc.type != "TTextObject" && doc.type != "TButtonLogo") {
    obj->standIn = true;
    warnOnce("[rachel] scene object class " + doc.type + " is drawn as " +
             (obj->kind == ObjectKind::Text ? "TTextObject" : "TImageObject"));
  }
  // Button captions without an explicit text box (e.g. the comic skip button) sit on the parent's pivot.
  if (obj->kind == ObjectKind::Text && !doc.attrs.has("sz") && !doc.attrs.has("pv")) {
    obj->boxPivot = {obj->boxSize.x / 2, obj->boxSize.y / 2};
    obj->textFlags = textFlagsFromTal("cc");
  }
  applyLook(*obj, doc.attrs);
  // Retail scenes often omit ht on buttons that still have on_mouse_*; those must take the click.
  // An explicit ht="0" (stations, captions) stays untouchable so SpaSim / parents keep the hit.
  if (!doc.attrs.has("ht") &&
      (doc.mouseIn.present || doc.mouseOut.present || doc.mouseDown.present || doc.mouseUp.present))
    obj->hitTest = true;
  SceneObject& ref = *obj;
  into.push_back(std::move(obj));
  for (const ObjectDoc& c : doc.children) build(c, &ref, ref.children());
}

SceneObject* Scene::find(std::string_view id) const {
  std::deque<SceneObject*> queue;
  for (const auto& r : roots_) queue.push_back(r.get());
  while (!queue.empty()) {
    SceneObject* o = queue.front();
    queue.pop_front();
    if (o->id() == id) return o;
    for (const auto& c : o->children()) queue.push_back(c.get());
  }
  return nullptr;
}

namespace {
SceneObject* findBelow(const SceneObject& from, std::string_view id) {
  std::deque<SceneObject*> queue;
  for (const auto& c : from.children()) queue.push_back(c.get());
  while (!queue.empty()) {
    SceneObject* o = queue.front();
    queue.pop_front();
    if (o->id() == id) return o;
    for (const auto& c : o->children()) queue.push_back(c.get());
  }
  return nullptr;
}
}  // namespace

SceneObject* Scene::findFrom(const SceneObject* owner, int type, std::string_view id) const {
  if (owner) {
    if (owner->id() == id && type == 1) return const_cast<SceneObject*>(owner);
    if (type == 1 || type == 3)
      if (SceneObject* o = findBelow(*owner, id)) return o;
    if ((type == 2 || type == 3) && owner->parent())
      if (SceneObject* o = findBelow(*owner->parent(), id)) return o;
  }
  return find(id);
}

void Scene::attachLogos(const std::vector<LogoDoc>& logos) {
  for (std::size_t i = 0; i < logos.size(); ++i) {
    SceneObject* o = find("button_logo_" + std::to_string(i));
    if (!o || o->kind != ObjectKind::ButtonLogo) continue;
    o->logo = logos[i];
    o->pos = logos[i].position;
  }
}

// ---- the state machine ----

void Scene::start(double nowMs) {
  if (started_) return;
  started_ = true;
  now_ = nowMs;
  for (std::size_t i = 0; i < roots_.size(); ++i) startObject(*roots_[i]);
}

void Scene::startObject(SceneObject& obj) {
  const std::string& initial = obj.doc().attrs.get("st");
  // Static objects often say st="normal" without defining any states. Templates are expanded while the document is parsed.
  if (!initial.empty() && !obj.state && !obj.doc().states.empty()) setState(obj, initial);
  // Hire +/- and similar buttons declare up/over/down but omit st=. Without an idle state,
  // setStateIfState(... 'up') hover chains never start under ordinary mouse input. Limit the
  // default to mouse-handled objects so decorative state machines do not suddenly run in_scripts.
  if (!obj.state && !obj.doc().states.empty() && initial.empty()) {
    const ObjectDoc& d = obj.doc();
    if (d.mouseIn.present || d.mouseOut.present || d.mouseDown.present || d.mouseUp.present) {
      if (obj.findState("up")) setState(obj, "up");
      else if (obj.findState("normal")) setState(obj, "normal");
      else setState(obj, d.states.front().id);
    }
  }
  for (std::size_t i = 0; i < obj.children().size(); ++i) startObject(*obj.children()[i]);
}

bool Scene::setState(std::string_view id, const std::string& state) {
  SceneObject* o = find(id);
  if (!o) {
    warnOnce("[rachel] scene " + path_ + ": no object '" + std::string(id) + "' for state '" + state + "'");
    return false;
  }
  return setState(*o, state);
}

bool Scene::setState(SceneObject& obj, const std::string& stateId) {
  const StateDoc* next = obj.findState(stateId);
  if (!next) {
    warnOnce("[rachel] scene " + path_ + ": object '" + obj.id() + "' has no state '" + stateId + "'");
    return false;
  }
  if (depth_ >= kMaxDepth) {
    warnOnce("[rachel] scene " + path_ + ": state changes nested " + std::to_string(kMaxDepth) + " deep at '" + obj.id() +
             "' -> '" + stateId + "'; stopped");
    return false;
  }
  ++depth_;
  if (const StateDoc* prev = obj.state) {
    for (const SetDoc& s : prev->outSets) applySet(&obj, s);
    if (!prev->outScript.empty()) host_.runScript(*this, obj, prev->outScript, false);
    if (!prev->outWindowScript.empty()) host_.runScript(*this, obj, prev->outWindowScript, true);
  }
  enter(obj, *next);
  --depth_;
  return true;
}

// Each step stops the rest when a script or set before it has already moved the object to another state.
void Scene::enter(SceneObject& obj, const StateDoc& st) {
  obj.state = &st;
  obj.animators.clear();
  applyLook(obj, st.attrs);
  for (const AnimatorDoc& a : st.animators) {
    bool supported = true;
    obj.animators.push_back(Animator::make(a, now_, supported));
    if (!supported) warnOnce("[rachel] animator " + a.type + " is timing only (it ends after its delay, nothing moves)");
    obj.animators.back()->apply(obj, now_);
  }
  for (const SetDoc& s : st.inSets) {
    applySet(&obj, s);
    if (obj.state != &st) return;
  }
  if (const std::string& snd = st.attrs.get("snd_n"); !snd.empty()) host_.playSound(snd);
  if (!st.inScript.empty()) {
    host_.runScript(*this, obj, st.inScript, false);
    if (obj.state != &st) return;
  }
  if (!st.inWindowScript.empty()) host_.runScript(*this, obj, st.inWindowScript, true);
}

void Scene::applyLook(SceneObject& obj, const Attrs& a) {
  if (a.has("v")) obj.visible = a.number("v", 1) != 0;
  if (a.has("a")) obj.alpha = static_cast<float>(a.number("a", 1));
  if (a.has("ht")) obj.hitTest = a.number("ht", 0) != 0;
  if (a.has("wm")) obj.hflip = a.number("wm", 0) != 0;
  if (a.has("f")) obj.frame = a.get("f");
  if (a.has("p")) obj.pos = a.point("p", obj.pos);
  if (a.has("t")) obj.t = static_cast<int>(a.number("t", 0));
  if (a.has("r")) obj.rotation = static_cast<float>(a.number("r", 0));
  if (a.has("s")) {
    const std::vector<double> s = parseNumbers(a.get("s"));
    if (s.size() == 1) obj.scale = {static_cast<float>(s[0]), static_cast<float>(s[0])};
    else if (s.size() >= 2) obj.scale = {static_cast<float>(s[0]), static_cast<float>(s[1])};
  }
  if (a.has("wr")) {
    obj.hasWindowRect = true;
    obj.windowRect = a.point("wr", obj.windowRect);
  }
  bool textChanged = false;
  if (a.has("txt")) {
    obj.text = host_.lookupText(a.get("txt"));
    textChanged = true;
  }
  if (a.has("sz")) obj.boxSize = a.point("sz", obj.boxSize), textChanged = true;
  if (a.has("pv")) obj.boxPivot = a.point("pv", obj.boxPivot), textChanged = true;
  if (a.has("tal")) obj.textFlags = textFlagsFromTal(a.get("tal")), textChanged = true;
  if (a.has("fn")) obj.font = a.get("fn"), textChanged = true;
  if (a.has("fs")) obj.fontSize = static_cast<float>(a.number("fs", obj.fontSize)), textChanged = true;
  if (a.has("fc")) {
    const std::vector<double> c = parseNumbers(a.get("fc"));
    if (c.size() >= 3)
      obj.textColor = {static_cast<float>(c[0]), static_cast<float>(c[1]), static_cast<float>(c[2]),
                       c.size() >= 4 ? static_cast<float>(c[3]) : 1.0f};
    textChanged = true;
  }
  if (textChanged) obj.invalidateText();
}

void Scene::applySet(SceneObject* owner, const SetDoc& set) {
  SceneObject* target = set.object.empty() ? owner : findFrom(owner, set.type, set.object);
  if (!target) {
    warnOnce("[rachel] scene " + path_ + ": set on '" + set.object + "' from '" + (owner ? owner->id() : std::string()) +
             "': no such object");
    return;
  }
  if (const std::string& st = set.attrs.get("st"); !st.empty()) setState(*target, st);
  applyLook(*target, set.attrs);
  if (const std::string& snd = set.attrs.get("snd_n"); !snd.empty()) host_.playSound(snd);
}

void Scene::setText(SceneObject& obj, std::string text) {
  obj.text = std::move(text);
  obj.invalidateText();
}

void Scene::updateObject(SceneObject& obj, std::vector<std::pair<SceneObject*, const StateDoc*>>& done) {
  if (obj.state && !obj.animators.empty()) {
    const std::string& sc = obj.state->attrs.get("sc");
    bool chain = false;
    for (const auto& a : obj.animators)
      if (a->apply(obj, now_) && !sc.empty() && a->type() == sc) chain = true;
    if (chain && obj.state->attrs.has("sn")) done.emplace_back(&obj, obj.state);
  }
  for (std::size_t i = 0; i < obj.children().size(); ++i) updateObject(*obj.children()[i], done);
}

void Scene::update(double nowMs) {
  if (!started_) start(nowMs);
  now_ = nowMs;
  std::vector<std::pair<SceneObject*, const StateDoc*>> done;
  for (std::size_t i = 0; i < roots_.size(); ++i) updateObject(*roots_[i], done);
  for (const auto& [obj, from] : done)
    if (obj->state == from) setState(*obj, from->attrs.get("sn"));
}

// ---- input ----

// Bottom HUD tabs share one slot; only the open tab's body (platforms, stations, drinks, …) should draw and
// receive hits. Closed tabs keep their header frame hittable so the player can switch.
static bool isHudTab(const SceneObject& o) {
  const std::string& id = o.id();
  return id == "tab_Hire" || id == "tab_Build" || id == "tab_Improvements";
}

static bool hudTabShowsBody(const SceneObject& o) { return o.stateId() == "open"; }

SceneObject* Scene::hitIn(const std::vector<std::unique_ptr<SceneObject>>& list, float x, float y) const {
  for (auto it = list.rbegin(); it != list.rend(); ++it) {
    const SceneObject& o = **it;
    if (!o.visible) continue;
    if (!(isHudTab(o) && !hudTabShowsBody(o))) {
      if (SceneObject* c = hitIn(o.children(), x, y)) return c;
    }
    // A hit-testable caption with no handlers must leave the click to the button underneath.
    const ObjectDoc& d = o.doc();
    if (o.kind == ObjectKind::Text && !d.mouseIn.present && !d.mouseOut.present &&
        !d.mouseDown.present && !d.mouseUp.present) continue;
    if (!hits(o, x, y)) continue;
    // Open Hire/Build/Improvements chrome is a wide frame that covers sibling tab headers.
    // Prefer a closed sibling header so ordinary mouse input can switch tabs.
    if (isHudTab(o) && hudTabShowsBody(o)) {
      bool siblingHeader = false;
      for (const auto& sib : list) {
        if (sib.get() == &o || !sib->visible || !isHudTab(*sib) || hudTabShowsBody(*sib)) continue;
        if (hits(*sib, x, y)) {
          siblingHeader = true;
          break;
        }
      }
      if (siblingHeader) continue;
    }
    return it->get();
  }
  return nullptr;
}

SceneObject* Scene::hitAt(float x, float y) const { return hitIn(roots_, x, y); }

void Scene::runHandler(SceneObject& obj, const MouseHandlerDoc& h) {
  if (!h.present) return;
  if (h.watchT >= 0 && obj.t != h.watchT) return;
  if (!h.script.empty()) host_.runScript(*this, obj, h.script, false);
  for (const SetDoc& s : h.sets) applySet(&obj, s);
  if (!h.windowScript.empty()) {
    windowScriptRan_ = true;
    host_.runScript(*this, obj, h.windowScript, true);
  }
}

const std::string* buttonScript(const std::vector<std::unique_ptr<SceneObject>>& list, SceneObject*& owner) {
  for (const auto& o : list) {
    if (!o->doc().mouseUp.windowScript.empty()) {
      owner = o.get();
      return &o->doc().mouseUp.windowScript;
    }
    if (const std::string* nested = buttonScript(o->children(), owner)) return nested;
  }
  return nullptr;
}

bool Scene::runButtonWindowScript() {
  SceneObject* owner = nullptr;
  const std::string* code = buttonScript(roots_, owner);
  if (!code || !owner) return false;
  windowScriptRan_ = true;
  host_.runScript(*this, *owner, *code, true);
  return true;
}

// TButtonLogo has no handlers in the scene: the class shows over and down itself, and a release on it opens its link,
// which the engine never does (an iWin web page).
void Scene::logoEvent(SceneObject& obj, int event) {
  switch (event) {
    case 0: obj.logoState = 1; break;
    case 1: obj.logoState = 0; break;
    case 2: obj.logoState = 2; break;
    case 3:
      if (obj.logoState == 2) host_.log("[rachel] logo " + obj.id() + " clicked: " + obj.logo.url + " (links are not opened)");
      obj.logoState = 1;
      break;
  }
}

bool Scene::mouseMove(float x, float y) {
  SceneObject* hit = hitAt(x, y);
  if (hit != hover_) {
    SceneObject* old = hover_;
    hover_ = hit;
    if (old) {
      if (old->kind == ObjectKind::ButtonLogo) logoEvent(*old, 1);
      else runHandler(*old, old->doc().mouseOut);
    }
    if (hit) {
      if (hit->kind == ObjectKind::ButtonLogo) logoEvent(*hit, 0);
      else runHandler(*hit, hit->doc().mouseIn);
    }
  }
  return hover_ != nullptr;
}

bool Scene::mouseDown(float x, float y) {
  mouseMove(x, y);
  if (!hover_) return false;
  if (hover_->kind == ObjectKind::ButtonLogo) logoEvent(*hover_, 2);
  else runHandler(*hover_, hover_->doc().mouseDown);
  return true;
}

bool Scene::mouseUp(float x, float y) {
  mouseMove(x, y);
  windowScriptRan_ = false;
  if (!hover_) return false;
  if (hover_->kind == ObjectKind::ButtonLogo) logoEvent(*hover_, 3);
  else runHandler(*hover_, hover_->doc().mouseUp);
  return true;
}

void Scene::mouseLeave() {
  if (!hover_) return;
  SceneObject* old = hover_;
  hover_ = nullptr;
  if (old->kind == ObjectKind::ButtonLogo) logoEvent(*old, 1);
  else runHandler(*old, old->doc().mouseOut);
}

// ---- drawing ----

void Scene::draw(gfx::Renderer& r, gfx::PointF origin, float alpha) const {
  for (const auto& o : roots_) drawObject(r, *o, origin, alpha);
}

void Scene::drawObject(gfx::Renderer& r, const SceneObject& obj, gfx::PointF parentPos, float parentAlpha) const {
  if (!obj.visible) return;
  const float a = parentAlpha * obj.alpha;
  if (a <= 0) return;
  const gfx::PointF pos{parentPos.x + obj.pos.x, parentPos.y + obj.pos.y};
  switch (obj.kind) {
    case ObjectKind::Image: drawImage(r, obj, pos, a); break;
    case ObjectKind::Text: drawText(r, obj, pos, a); break;
    case ObjectKind::ButtonLogo: drawLogo(r, obj, pos, a); break;
  }
  if (isHudTab(obj) && !hudTabShowsBody(obj)) return;
  for (const auto& c : obj.children()) drawObject(r, *c, pos, a);
}

}  // namespace choco::games::rachel
