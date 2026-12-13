#pragma once

// The Lua side of a scene (docs/design/rachel.md section 3.3, port/GAP-M2.md section 5). Scene-local scripts (script,
// in_script, out_script) are compiled once, after the $this / $owner macros are replaced by quoted ids, and run with pcall
// in an environment that holds the scene verbs (setSt, setStateIfState/nState, setStateIfTag/nTag) and reads and writes every other
// name in the globals. Window scripts (window_script, in_window_script, out_window_script) are main-state Lua: they may
// open dialogs, so they are injected into Main (ScriptSink::runInScript) instead.

#include <map>
#include <string>
#include <string_view>

#include "script/LuaState.h"

struct lua_State;

namespace choco::script {
struct ScriptContext;
}

namespace choco::games::rachel {

class Scene;
class SceneObject;

// $this.id -> 'self', $owner.id -> 'parent', $owner(n).id -> the id n + 1 levels up (I: 0 is the parent). Other $ macros
// ($owner.tag) become nil.
std::string substituteMacros(std::string_view code, const SceneObject& self);

class SceneScript {
 public:
  explicit SceneScript(script::ScriptContext& ctx);
  ~SceneScript();
  SceneScript(const SceneScript&) = delete;
  SceneScript& operator=(const SceneScript&) = delete;

  // `code` must be a string the scene document owns: its address keys the compiled chunk.
  void runLocal(Scene& scene, SceneObject& self, const std::string& code);
  void runWindow(Scene& scene, SceneObject& self, const std::string& code);
  // Drops every compiled chunk and environment (before the scene they belong to goes).
  void clear() {
    chunks_.clear();
    envs_.clear();
  }

  // Binds the verbs into `env` (a table on top of L's stack) for the scene with that id.
  static void pushVerbs(lua_State* L, script::ScriptContext& ctx, int sceneId);

 private:
  // The compiled chunk for (`self`, `code`): pushes it, or returns false (the error logged once).
  bool compiled(Scene& scene, SceneObject& self, const std::string& code, bool local, script::LuaRef*& out);
  script::ScriptContext& ctx_;
  std::map<const std::string*, script::LuaRef> chunks_;
  std::map<int, script::LuaRef> envs_;  // per scene id
};

}  // namespace choco::games::rachel
