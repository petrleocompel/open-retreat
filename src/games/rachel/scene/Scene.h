#pragma once

// A running Rachel's Retreat scene (docs/design/rachel.md section 3): the objects of one `.sxm`, the state machine its
// states, sets and animators describe, drawing in document order (a parent before its children), and the mouse routing that
// runs the objects' on_mouse_* handlers. It knows nothing of Lua: scripts go through SceneHost.

#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "games/rachel/scene/Atlas.h"
#include "games/rachel/scene/SceneDoc.h"
#include "games/rachel/scene/SceneObjects.h"
#include "gfx/Renderer.h"

namespace choco::assets {
class AssetFS;
}
namespace choco::gfx {
class Texture;
class TextureCache;
}
namespace choco::gfx::text {
class TextSystem;
}

namespace choco::games::rachel {

class Scene;

// What a scene needs from its owner.
class SceneHost {
 public:
  virtual ~SceneHost() = default;
  // A script of `self`: scene-local (script, in_script, out_script) when `window` is false, main-state Lua otherwise
  // (window_script, in_window_script, out_window_script), which the owner injects into Main.
  virtual void runScript(Scene& scene, SceneObject& self, const std::string& code, bool window) = 0;
  // A state's snd_n or a set's snd_n: a SoundEvent name.
  virtual void playSound(const std::string& name) { (void)name; }
  // The text a TTextObject shows for its txt: the string table's entry for a key it holds, else the txt itself.
  virtual std::string lookupText(const std::string& txt) { return txt; }
  virtual void log(const std::string& line) { (void)line; }
};

class Scene {
 public:
  Scene(SceneHost& host, gfx::TextureCache* textures, gfx::text::TextSystem* text);
  ~Scene();
  Scene(const Scene&) = delete;
  Scene& operator=(const Scene&) = delete;

  // Reads the .sxm and every .rxm it names. False (with `error`) when the scene file is missing or not a scene; a missing
  // or unreadable atlas is logged and leaves its images undrawn.
  bool load(const assets::AssetFS& fs, const std::string& sxmPath, std::string& error);
  // The same from text (tests): the atlas is `rxm` whatever the scene names.
  bool loadText(std::string_view sxm, std::string_view rxm, std::string& error);
  const std::string& path() const { return path_; }
  const Atlas& atlas() const { return atlas_; }
  // The id script closures use to find the scene again (SceneScript); 0 until the owner sets it.
  int id() const { return id_; }
  void setId(int id) { id_ = id; }

  // ---- objects ----
  std::vector<std::unique_ptr<SceneObject>>& roots() { return roots_; }
  // Breadth first over the whole scene, so a top-level object wins over a nested one of the same id.
  SceneObject* find(std::string_view id) const;
  // A set's target: type 1 searches `owner`'s subtree first, 2 and 3 its parent's, 0 and none the whole scene; every type
  // falls back to the whole scene.
  SceneObject* findFrom(const SceneObject* owner, int type, std::string_view id) const;
  // Adds the logos of logo/logo.xml to the TButtonLogo objects button_logo_0.. (the menu screen).
  void attachLogos(const std::vector<LogoDoc>& logos);

  // ---- the state machine ----
  // Enters every object's initial state (its `st`), parents first, at `nowMs`. Once, before the first update.
  void start(double nowMs);
  bool started() const { return started_; }
  // Leaves the object's state (out_sets, out_script, out_window_script) and enters `state` (its attributes, animators,
  // in_sets, snd_n, in_script, in_window_script). Entering the current state again restarts it. False when the object
  // has no such state.
  bool setState(SceneObject& obj, const std::string& state);
  bool setState(std::string_view id, const std::string& state);
  // A <set>: the target found from `owner`, its state (st) changed, then the other attributes written.
  void applySet(SceneObject* owner, const SetDoc& set);
  // Advances every animator to `nowMs`; an object whose `sc` animator finished moves to its `sn` state.
  void update(double nowMs);
  double now() const { return now_; }
  // Writes a TTextObject's text (MMPlayerChoices): literal, no lookup.
  void setText(SceneObject& obj, std::string text);

  // ---- input, in scene coordinates ----
  // The topmost hit-testable object under the point: visible, `ht` on, and the point on its image (mask alpha >= 16) or
  // its text box. Null when none.
  SceneObject* hitAt(float x, float y) const;
  // Each returns true when an object took the event.
  bool mouseMove(float x, float y);
  bool mouseDown(float x, float y);
  bool mouseUp(float x, float y);
  void mouseLeave();
  SceneObject* hover() const { return hover_; }
  // True when the last mouse-up ran a window script (the <watch t/> gate passed).
  bool windowScriptRan() const { return windowScriptRan_; }
  // The dialog buttons (options OK, quit No, pre-level Start) keep their action in one mouse-up window script.
  // A click the image did not take still runs that script: the widget is the control.
  bool runButtonWindowScript();

  // ---- drawing ----
  void draw(gfx::Renderer& r, gfx::PointF origin, float alpha) const;
  // Draws one atlas frame with its pivot on `pos` (already in the renderer's coordinates). False when the frame
  // is not in this scene's atlas. `hflip` mirrors the art inside its rectangle and keeps the pivot on `pos`.
  bool drawFrame(gfx::Renderer& r, std::string_view frame, gfx::PointF pos, float alpha, bool hflip = false) const;

  // Logs `line` once per scene.
  void warnOnce(const std::string& line);
  SceneHost& host() { return host_; }
  // Archetype packs from <states_table> (R12). Null when the scene has no pack of that id.
  const std::vector<StateDoc>* stateTable(std::string_view id) const;

 private:
  void build(const ObjectDoc& doc, SceneObject* parent, std::vector<std::unique_ptr<SceneObject>>& into);
  void startObject(SceneObject& obj);
  void enter(SceneObject& obj, const StateDoc& st);
  void applyLook(SceneObject& obj, const Attrs& a);
  void runHandler(SceneObject& obj, const MouseHandlerDoc& h);
  void logoEvent(SceneObject& obj, int event);
  void updateObject(SceneObject& obj, std::vector<std::pair<SceneObject*, const StateDoc*>>& done);
  void drawObject(gfx::Renderer& r, const SceneObject& obj, gfx::PointF parentPos, float parentAlpha) const;
  void drawImage(gfx::Renderer& r, const SceneObject& obj, gfx::PointF pos, float alpha) const;
  void drawText(gfx::Renderer& r, const SceneObject& obj, gfx::PointF pos, float alpha) const;
  void drawLogo(gfx::Renderer& r, const SceneObject& obj, gfx::PointF pos, float alpha) const;
  bool hits(const SceneObject& obj, float x, float y) const;
  SceneObject* hitIn(const std::vector<std::unique_ptr<SceneObject>>& list, float x, float y) const;
  std::shared_ptr<gfx::Texture> pageTexture(int page) const;
  std::shared_ptr<gfx::Texture> looseTexture(const std::string& name) const;
  const std::string& logoImage(const SceneObject& obj) const;

  SceneHost& host_;
  gfx::TextureCache* textures_;
  gfx::text::TextSystem* text_;
  std::string path_;
  std::unique_ptr<SceneDoc> doc_;
  Atlas atlas_;
  std::vector<std::unique_ptr<SceneObject>> roots_;
  int id_ = 0;
  bool started_ = false;
  double now_ = 0;
  int depth_ = 0;  // nested setState calls (a runaway chain of sets and scripts stops at kMaxDepth)
  SceneObject* hover_ = nullptr;
  bool windowScriptRan_ = false;
  std::set<std::string> warned_;
  mutable std::vector<std::shared_ptr<gfx::Texture>> pages_;
  mutable std::vector<bool> pageTried_;
  mutable std::map<std::string, std::shared_ptr<gfx::Texture>> loose_;
};

}  // namespace choco::games::rachel
