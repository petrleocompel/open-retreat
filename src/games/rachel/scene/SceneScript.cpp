#include "games/rachel/scene/SceneScript.h"

#include <cctype>
#include <exception>

#include "games/rachel/RachelWorld.h"
#include "games/rachel/scene/Scene.h"
#include "script/Bind.h"
#include "script/Loaders.h"
#include "script/ScriptHost.h"

namespace choco::games::rachel {

namespace {

std::string quoted(const std::string& id) {
  std::string out = "'";
  for (char c : id) {
    if (c == '\'' || c == '\\') out += '\\';
    out += c;
  }
  return out + "'";
}

bool startsWith(std::string_view s, std::string_view prefix) { return s.substr(0, prefix.size()) == prefix; }

Scene* sceneOf(lua_State* L) {
  script::ScriptContext& ctx = script::contextOf(L);
  RachelWorld* w = worldOf(ctx);
  return w ? w->scene(static_cast<int>(lua_tonumber(L, lua_upvalueindex(3)))) : nullptr;
}

std::string argString(lua_State* L, int i) {
  const int t = lua_type(L, i);
  if (t != LUA_TSTRING && t != LUA_TNUMBER) return {};
  return std::string(lua_tostring(L, i), lua_strlen(L, i));
}

// setSt(object, state)
int verbSetSt(lua_State* L) {
  if (Scene* s = sceneOf(L)) s->setState(argString(L, 1), argString(L, 2));
  return 0;
}

// getTeg(object) -> number (SceneObject::t)
int verbGetTeg(lua_State* L) {
  Scene* s = sceneOf(L);
  const SceneObject* obj = s ? s->find(argString(L, 1)) : nullptr;
  lua_pushnumber(L, obj ? obj->t : 0);
  return 1;
}

// setTeg(object, value)
int verbSetTeg(lua_State* L) {
  Scene* s = sceneOf(L);
  SceneObject* obj = s ? s->find(argString(L, 1)) : nullptr;
  if (obj) obj->t = static_cast<int>(lua_tonumber(L, 2));
  return 0;
}

// setFrame(object, frame)
int verbSetFrame(lua_State* L) {
  Scene* s = sceneOf(L);
  SceneObject* obj = s ? s->find(argString(L, 1)) : nullptr;
  if (obj) obj->frame = argString(L, 2);
  return 0;
}

// setStateIfState(object, state, condObject, condState): `object` to `state` when condObject is in condState;
// setStateIfnState when it is not.
template <bool Is>
int verbSetStateIf(lua_State* L) {
  Scene* s = sceneOf(L);
  if (!s) return 0;
  const SceneObject* cond = s->find(argString(L, 3));
  if (!cond) {
    s->warnOnce("[rachel] scene " + s->path() + ": " + script::nativeNameOf(L) + " tests unknown object '" +
                argString(L, 3) + "'");
    return 0;
  }
  if ((cond->stateId() == argString(L, 4)) == Is) s->setState(argString(L, 1), argString(L, 2));
  return 0;
}

// setStateIfTag(object, state, condObject, teg): `object` to `state` when condObject->t equals teg;
// setStateIfnTag when it does not. Retail scripts spell it Tag; getTeg/setTeg use the same SceneObject::t.
template <bool Is>
int verbSetStateIfTag(lua_State* L) {
  Scene* s = sceneOf(L);
  if (!s) return 0;
  const SceneObject* cond = s->find(argString(L, 3));
  if (!cond) {
    s->warnOnce("[rachel] scene " + s->path() + ": " + script::nativeNameOf(L) + " tests unknown object '" +
                argString(L, 3) + "'");
    return 0;
  }
  const int want = static_cast<int>(lua_tonumber(L, 4));
  if ((cond->t == want) == Is) s->setState(argString(L, 1), argString(L, 2));
  return 0;
}

// Lua is C: nothing may escape a native.
template <lua_CFunction Fn>
int guarded(lua_State* L) {
  try {
    return Fn(L);
  } catch (const std::exception& e) {
    script::contextOf(L).log.write(std::string("[native-error] ") + script::nativeNameOf(L) + ": " + e.what());
  } catch (...) {
    script::contextOf(L).log.write(std::string("[native-error] ") + script::nativeNameOf(L) + ": unknown exception");
  }
  return 0;
}

}  // namespace

std::string substituteMacros(std::string_view code, const SceneObject& self) {
  std::string out;
  out.reserve(code.size());
  for (std::size_t i = 0; i < code.size();) {
    if (code[i] != '$') {
      out += code[i++];
      continue;
    }
    const std::string_view rest = code.substr(i);
    if (startsWith(rest, "$this.id")) {
      out += quoted(self.id());
      i += 8;
      continue;
    }
    if (startsWith(rest, "$owner.id")) {
      out += self.parent() ? quoted(self.parent()->id()) : std::string("nil");
      i += 9;
      continue;
    }
    if (startsWith(rest, "$owner(")) {
      std::size_t j = 7;
      int n = 0;
      while (j < rest.size() && std::isdigit(static_cast<unsigned char>(rest[j]))) n = n * 10 + (rest[j++] - '0');
      if (startsWith(rest.substr(j), ").id")) {
        const SceneObject* o = self.parent();
        for (int k = 0; k < n && o; ++k) o = o->parent();
        out += o ? quoted(o->id()) : std::string("nil");
        i += j + 4;
        continue;
      }
    }
    // Another macro: '$' and the name with its dotted parts.
    std::size_t j = 1;
    while (j < rest.size() && (std::isalnum(static_cast<unsigned char>(rest[j])) || rest[j] == '_' || rest[j] == '.')) ++j;
    out += "nil";
    i += j;
  }
  return out;
}

SceneScript::SceneScript(script::ScriptContext& ctx) : ctx_(ctx) {}
SceneScript::~SceneScript() = default;

void SceneScript::pushVerbs(lua_State* L, script::ScriptContext& ctx, int sceneId) {
  const struct {
    const char* name;
    lua_CFunction fn;
  } verbs[] = {{"setSt", &guarded<verbSetSt>},
               {"getTeg", &guarded<verbGetTeg>},
               {"setTeg", &guarded<verbSetTeg>},
               {"setFrame", &guarded<verbSetFrame>},
               {"setStateIfState", &guarded<verbSetStateIf<true>>},
               {"setStateIfnState", &guarded<verbSetStateIf<false>>},
               {"setStateIfTag", &guarded<verbSetStateIfTag<true>>},
               {"setStateIfnTag", &guarded<verbSetStateIfTag<false>>}};
  for (const auto& v : verbs) {
    lua_pushstring(L, v.name);
    lua_pushlightuserdata(L, &ctx);
    lua_pushstring(L, v.name);
    lua_pushnumber(L, sceneId);
    lua_pushcclosure(L, v.fn, 3);
    lua_rawset(L, -3);
  }
}

bool SceneScript::compiled(Scene& scene, SceneObject& self, const std::string& code, bool local, script::LuaRef*& out) {
  auto found = chunks_.find(&code);
  if (found != chunks_.end()) {
    out = &found->second;
    return out->valid();
  }
  lua_State* L = ctx_.lua.L();
  const int top = lua_gettop(L);
  const std::string name = scene.path() + ":" + self.id();
  script::LuaRef ref;
  if (script::loadBuffer(L, substituteMacros(code, self), name.c_str()) != 0) {
    ctx_.log.write(std::string("[lua-error] ") + (lua_tostring(L, -1) ? lua_tostring(L, -1) : "scene script does not compile"));
  } else {
    if (local) {
      auto env = envs_.find(scene.id());
      if (env == envs_.end()) {
        lua_newtable(L);
        pushVerbs(L, ctx_, scene.id());
        lua_newtable(L);
        lua_pushstring(L, "__index");
        lua_pushvalue(L, LUA_GLOBALSINDEX);
        lua_rawset(L, -3);
        lua_pushstring(L, "__newindex");
        lua_pushvalue(L, LUA_GLOBALSINDEX);
        lua_rawset(L, -3);
        lua_setmetatable(L, -2);
        env = envs_.emplace(scene.id(), script::LuaRef(ctx_.lua, L, -1)).first;
        lua_pop(L, 1);
      }
      env->second.push(L);
      lua_setfenv(L, -2);
    }
    ref = script::LuaRef(ctx_.lua, L, -1);
  }
  lua_settop(L, top);
  out = &chunks_.emplace(&code, std::move(ref)).first->second;
  return out->valid();
}

void SceneScript::runLocal(Scene& scene, SceneObject& self, const std::string& code) {
  script::LuaRef* fn = nullptr;
  if (!compiled(scene, self, code, true, fn)) return;
  lua_State* L = ctx_.lua.L();
  const int top = lua_gettop(L);
  fn->push(L);
  if (lua_pcall(L, 0, 0, 0) != 0) {
    if (ctx_.host) ctx_.host->logLuaError(L);
    else ctx_.log.write(std::string("[lua-error] ") + (lua_tostring(L, -1) ? lua_tostring(L, -1) : "?"));
  }
  lua_settop(L, top);
}

void SceneScript::runWindow(Scene& scene, SceneObject& self, const std::string& code) {
  script::LuaRef* fn = nullptr;
  if (!compiled(scene, self, code, false, fn)) return;
  if (ui::ScriptSink* sink = ctx_.wm.scriptSink()) sink->runInScript(*fn);
}

}  // namespace choco::games::rachel
