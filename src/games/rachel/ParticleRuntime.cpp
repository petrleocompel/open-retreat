#include "games/rachel/ParticleRuntime.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <optional>

#include "gfx/TextureCache.h"
#include "script/LuaApi.h"
#include "script/LuaCompat.h"
#include "script/ScriptContext.h"

namespace choco::games::rachel {
namespace {

constexpr float kPi = 3.1415927f;

// Embedded copy of particles_prelude.lua (chunk0.lst globals; 5.0-safe metamethods).
constexpr char kPrelude[] = R"LUA(
kBlendNormal = 0
kBlendOpaque = 1
kBlendAdditiveAlpha = 2
kBlendSubtractive = 3
kBlendMultiplicative = 4
kBlendMode = "blendmode"

ValueMT = {}
ParticleMemberMT = ParticleMemberMT or {}

function CreateValue(name, args)
  local t = { cmd = name, params = args }
  setmetatable(t, ValueMT)
  return t
end

function ValueMT.__lt(a, b) return CreateValue("lt", {a, b}) end
function ValueMT.__le(a, b) return CreateValue("le", {a, b}) end
function ValueMT.__add(a, b) return CreateValue("add", {a, b}) end
function ValueMT.__sub(a, b) return CreateValue("sub", {a, b}) end
function ValueMT.__div(a, b) return CreateValue("div", {a, b}) end
function ValueMT.__mul(a, b) return CreateValue("mul", {a, b}) end
function ValueMT.__unm(a) return CreateValue("unm", {a}) end
function ValueMT.__index(value, key)
  if type(key) == "number" then
    return CreateValue("vindex", {value, key})
  end
  return ValueMT[key]
end

function ParticleMemberMT.__lt(a, b) return CreateValue("lt", {a, b}) end
function ParticleMemberMT.__le(a, b) return CreateValue("le", {a, b}) end
function ParticleMemberMT.__add(a, b) return CreateValue("add", {a, b}) end
function ParticleMemberMT.__sub(a, b) return CreateValue("sub", {a, b}) end
function ParticleMemberMT.__div(a, b) return CreateValue("div", {a, b}) end
function ParticleMemberMT.__mul(a, b) return CreateValue("mul", {a, b}) end
function ParticleMemberMT.__unm(a) return CreateValue("unm", {a}) end
function ParticleMemberMT.__index(pm, key)
  if type(key) == "number" then
    local base, size = GetParticleMemberParts(pm)
    return CreateValue("index", {base, key})
  end
  return ParticleMemberMT[key]
end

function ParticleMemberMT.Init(pm, p)
  local base, size = GetParticleMemberParts(pm)
  CompileParameters({ CreateValue("assign", {p, base, size}) })
  AccumulateInitStream()
end

function ParticleMemberMT.Anim(pm, p)
  local base, size = GetParticleMemberParts(pm)
  CompileParameters({ CreateValue("assign", {p, base, size}) })
  AccumulateAnimStream()
end

function fGreater(a, b) return fLess(b, a) end
function fGreaterEqual(a, b) return fLessEqual(b, a) end

function Init(statement)
  CompileParameters({ statement })
  AccumulateAnimStream()
end

function Anim(statement)
  CompileParameters({ statement })
  AccumulateAnimStream()
end

function CompileParameters(t)
  sizes = {}
  if t then
    local i = 1
    while t[i] ~= nil do
      CompileParam(t[i])
      i = i + 1
    end
  end
  return sizes
end

function Spawn(t)
  CreateParticles(t)
end

function Value(x) return CreateValue("value", {x}) end
function Vec2(a, b) return CreateValue("vec2", {a, b}) end
function Vec3(a, b, c) return CreateValue("vec3", {a, b, c}) end
function Color(a, b, c, d)
  if d == nil then return CreateValue("color", {a, b, c}) end
  return CreateValue("color", {a, b, c, d})
end

function SetBlendMode(m) _SetBlendMode(m) end
function SetTexture(name) _SetTexture(name) end

function fLess(a, b) return CreateValue("less", {a, b}) end
function fLessEqual(a, b) return CreateValue("lessequal", {a, b}) end
function fFade(t, c0, T, c1) return CreateValue("fade", {t, c0, T, c1}) end
function fAge() return CreateValue("age", {}) end
function fExpire(x) return CreateValue("expire", {x}) end
function fTimeScale(v) return CreateValue("timescale", {v}) end
function fRange(a, b) return CreateValue("range", {a, b}) end
function f2dRotation(a) return CreateValue("rot2d", {a}) end
function fPick(a, b) return CreateValue("pick", {a, b}) end

function NewParticleGenerator() return function() end end
function NewTimeout(t) return function() end end
function RequireVelocity() end
function SetUpGravity() end
function Update(seconds) end
function GUI_Slider() end
function GUI_Texture() end
function GUI_Select() end
function GUI_PickTexture() end
function GUI_ColorPick() end
function GUI_Graph() end

pPosition = Allocate(2)
pUp = Allocate(2)
pScale = Allocate(1)
pColor = Allocate(4)
pFrame = Allocate(1)
)LUA";

gfx::ColorF fadeColor(float ageMs, const gfx::ColorF& c0, float durationMs, const gfx::ColorF& c1) {
  const float t = durationMs > 0 ? std::max(ageMs, 0.0f) / durationMs : 1.0f;
  return {c0.r + (c1.r - c0.r) * t, c0.g + (c1.g - c0.g) * t, c0.b + (c1.b - c0.b) * t, c0.a + (c1.a - c0.a) * t};
}

}  // namespace

// ---- ParticlePool ----

ParticlePool::ParticlePool(script::Rng& rng) : rng_(&rng) {}

float ParticlePool::sample(float lo, float hi) const {
  if (lo == hi) return lo;
  return lo + (hi - lo) * static_cast<float>(rng_->fxUniform());
}

int ParticlePool::create(float x) {
  acc_ += x;
  int made = 0;
  while (acc_ > 0.0f) {
    acc_ -= 1.0f;
    if (static_cast<int>(active_.size()) >= poolSize_) break;
    Particle q;
    // client_soothers.lua: dPos + f2dRotation(fRange(0,6.28))*pRadius + fRange(Vec2(-1,-1),Vec2(1,1))
    const float ang = sample(0.0f, 2 * kPi);
    q.radius = ringRadius_;
    q.x = std::cos(ang) * q.radius + sample(-1.0f, 1.0f);
    q.y = std::sin(ang) * q.radius + sample(-1.0f, 1.0f);
    q.scale = scaleStart_;
    q.spin = 0;
    q.spinSpeed = sample(-2.0f, 2.0f);  // fPick(-2, 2)
    q.ageMs = 0;
    q.color = colorStart_;
    active_.push_back(q);
    ++made;
  }
  return made;
}

void ParticlePool::process(int ms) {
  const float dt = static_cast<float>(ms) / 1000.0f;
  for (Particle& q : active_) {
    q.color = fadeColor(q.ageMs, colorStart_, lifeMs_, colorEnd_);
    q.scale += scaleGrow_ * dt;  // pScale + fTimeScale(0.037)
    q.spin += q.spinSpeed * dt;
    q.ageMs += static_cast<float>(ms);
  }
  std::erase_if(active_, [&](const Particle& q) { return q.ageMs > lifeMs_; });
}

void ParticlePool::draw(gfx::Renderer& r, const gfx::Texture* tex, gfx::PointF origin, float windowAlpha) const {
  if (!tex || active_.empty()) return;
  const float tw = static_cast<float>(tex->width()), th = static_cast<float>(tex->height());
  for (const Particle& q : active_) {
    const float w = tw * q.scale, h = th * q.scale;
    if (w <= 0 || h <= 0) continue;
    gfx::ColorF c = q.color;
    c.a *= windowAlpha;
    const float deg = (q.spin + kPi / 2) * (180.0f / kPi);
    r.drawTexture(*tex, {}, {origin.x + q.x - w / 2, origin.y + q.y - h / 2, w, h}, c, blend_, deg, {w / 2, h / 2});
  }
}

void ParticlePool::clear() {
  active_.clear();
  acc_ = 0;
}

// ---- ParticleEffect ----

ParticleEffect* ParticleEffect::self(lua_State* L) {
  return static_cast<ParticleEffect*>(lua_touserdata(L, lua_upvalueindex(1)));
}

int ParticleEffect::luaNop(lua_State*) { return 0; }

int ParticleEffect::luaCreateParticles(lua_State* L) {
  ParticleEffect* e = self(L);
  const float n = static_cast<float>(luaL_checknumber(L, 1));
  lua_pushnumber(L, e->pool_.create(n));
  return 1;
}

int ParticleEffect::luaSetNumParticles(lua_State* L) {
  ParticleEffect* e = self(L);
  e->pool_.setNumParticles(static_cast<int>(luaL_checknumber(L, 1)));
  return 0;
}

int ParticleEffect::luaSetTexture(lua_State* L) {
  ParticleEffect* e = self(L);
  const char* name = luaL_checkstring(L, 1);
  std::string path = name ? name : "";
  if (path.find('/') == std::string::npos) path = e->scriptDir_ + path;
  // Strip extension if present; TextureCache probes png.
  if (path.size() > 4 && path.compare(path.size() - 4, 4, ".png") == 0) path.resize(path.size() - 4);
  e->textureName_ = path;
  e->texTried_ = false;
  e->tex_.reset();
  return 0;
}

int ParticleEffect::luaSetBlendMode(lua_State* L) {
  ParticleEffect* e = self(L);
  const int mode = static_cast<int>(luaL_checknumber(L, 1));
  // kBlendAdditiveAlpha = 2
  e->pool_.setBlend(mode == 2 ? gfx::Blend::Additive : mode == 4 ? gfx::Blend::Multiply
                                                    : mode == 3   ? gfx::Blend::Subtract
                                                                  : gfx::Blend::Normal);
  return 0;
}

int ParticleEffect::luaAllocate(lua_State* L) {
  ParticleEffect* e = self(L);
  const int n = static_cast<int>(luaL_checknumber(L, 1));
  lua_newtable(L);
  lua_pushstring(L, "base");
  lua_pushnumber(L, e->nextMemberBase_);
  lua_rawset(L, -3);
  lua_pushstring(L, "size");
  lua_pushnumber(L, n);
  lua_rawset(L, -3);
  e->nextMemberBase_ += n;
  lua_getglobal(L, "ParticleMemberMT");
  lua_setmetatable(L, -2);
  return 1;
}

int ParticleEffect::luaGetParticleMemberParts(lua_State* L) {
  luaL_checktype(L, 1, LUA_TTABLE);
  lua_pushstring(L, "base");
  lua_rawget(L, 1);
  const double base = lua_tonumber(L, -1);
  lua_pop(L, 1);
  lua_pushstring(L, "size");
  lua_rawget(L, 1);
  const double size = lua_tonumber(L, -1);
  lua_pop(L, 1);
  lua_pushnumber(L, base);
  lua_pushnumber(L, size);
  return 2;
}

int ParticleEffect::luaCompileParameters(lua_State* L) {
  // Init/Anim ASTs are recorded by the original CompileParam; soother physics are applied in ParticlePool.
  lua_newtable(L);
  return 1;
}

int ParticleEffect::luaAccumulateInit(lua_State*) { return 0; }
int ParticleEffect::luaAccumulateAnim(lua_State*) { return 0; }

void ParticleEffect::bindNatives() {
  auto bind = [this](const char* name, lua_CFunction fn) {
    lua_pushlightuserdata(L_, this);
    lua_pushcclosure(L_, fn, 1);
    lua_setglobal(L_, name);
  };
  lua_newtable(L_);
  lua_setglobal(L_, "ParticleMemberMT");

  bind("Allocate", luaAllocate);
  bind("SetNumParticles", luaSetNumParticles);
  bind("CreateParticles", luaCreateParticles);
  bind("_SetTexture", luaSetTexture);
  bind("_SetBlendMode", luaSetBlendMode);
  bind("GetParticleMemberParts", luaGetParticleMemberParts);
  bind("CompileParam", luaNop);
  bind("CompileParameters", luaCompileParameters);
  bind("AccumulateInitStream", luaAccumulateInit);
  bind("AccumulateAnimStream", luaAccumulateAnim);
  bind("Create", luaNop);
}

bool ParticleEffect::loadPrelude() {
  if (luaL_loadbuffer(L_, kPrelude, sizeof(kPrelude) - 1, "particles_prelude") != 0) {
    ctx_.log.write(std::string("[rachel] particles prelude load: ") + lua_tostring(L_, -1));
    lua_pop(L_, 1);
    return false;
  }
  if (lua_pcall(L_, 0, 0, 0) != 0) {
    ctx_.log.write(std::string("[rachel] particles prelude: ") + lua_tostring(L_, -1));
    lua_pop(L_, 1);
    return false;
  }
  return true;
}

bool ParticleEffect::loadScript(const std::string& rel) {
  const std::optional<std::string> text = ctx_.fs.readText(rel);
  if (!text) {
    ctx_.log.write("[rachel] particles missing " + rel);
    return false;
  }
  // Default locus at local (0,0); world origin is applied at draw time.
  lua_getglobal(L_, "Vec2");
  lua_pushnumber(L_, 0);
  lua_pushnumber(L_, 0);
  if (lua_pcall(L_, 2, 1, 0) != 0) {
    lua_pop(L_, 1);
    lua_pushnil(L_);
  }
  lua_setglobal(L_, "dLocus");
  lua_getglobal(L_, "dLocus");
  lua_setglobal(L_, "dPos");

  if (luaL_loadbuffer(L_, text->data(), text->size(), rel.c_str()) != 0) {
    ctx_.log.write(std::string("[rachel] particles script load: ") + lua_tostring(L_, -1));
    lua_pop(L_, 1);
    return false;
  }
  if (lua_pcall(L_, 0, 0, 0) != 0) {
    ctx_.log.write(std::string("[rachel] particles script: ") + lua_tostring(L_, -1));
    lua_pop(L_, 1);
    return false;
  }
  scriptPath_ = rel;
  if (rel.find('/') != std::string::npos) scriptDir_ = rel.substr(0, rel.rfind('/') + 1);
  return true;
}

void ParticleEffect::callUpdate(double seconds) {
  lua_getglobal(L_, "Update");
  if (!lua_isfunction(L_, -1)) {
    lua_pop(L_, 1);
    return;
  }
  lua_pushnumber(L_, seconds);
  if (lua_pcall(L_, 1, 0, 0) != 0) {
    ctx_.log.write(std::string("[rachel] particles Update: ") + lua_tostring(L_, -1));
    lua_pop(L_, 1);
  }
}

ParticleEffect::ParticleEffect(script::ScriptContext& ctx, int clientIndex, float x, float y)
    : ctx_(ctx), pool_(ctx.rng), client_(clientIndex), ox_(x), oy_(y) {
  L_ = lua_open();
  if (!L_) return;
  luaopen_base(L_);
  luaopen_string(L_);
  script::installGameStringMeta(L_);
  luaopen_table(L_);
  luaopen_math(L_);
  lua_settop(L_, 0);
  bindNatives();
  if (!loadPrelude()) return;
  if (!loadScript(scriptPath_)) return;
  // Soother script sets pool size / blend / texture; reinforce defaults from client_soothers.lua.
  pool_.setNumParticles(10);
  pool_.setBlend(gfx::Blend::Additive);
  pool_.setLifeMs(800);
  pool_.setScaleStart(0.13f);
  pool_.setScaleGrowPerSecond(0.037f);
  pool_.setRingRadius(15);
  // Prime one Update so CreateParticles has a fractional head start, then force a visible burst.
  callUpdate(0.2);
  if (pool_.activeCount() == 0) pool_.create(10);
  ok_ = true;
}

ParticleEffect::~ParticleEffect() {
  if (L_) {
    lua_close(L_);
    L_ = nullptr;
  }
}

void ParticleEffect::update(double dtSec) {
  if (!ok_ || dtSec <= 0) return;
  if (emitLeft_ > 0) {
    callUpdate(dtSec);
    emitLeft_ -= dtSec;
  }
  const int ms = std::max(1, static_cast<int>(dtSec * 1000.0 + 0.5));
  pool_.process(ms);
}

void ParticleEffect::draw(gfx::Renderer& r, gfx::PointF screenOrigin, float alpha) const {
  if (!ok_ || pool_.empty()) return;
  if (!texTried_) {
    texTried_ = true;
    if (gfx::TextureCache* cache = ctx_.wm.textures()) tex_ = cache->load(textureName_);
    if (!tex_) ctx_.log.write("[rachel] particles texture missing " + textureName_);
  }
  pool_.draw(r, tex_.get(), {screenOrigin.x + ox_, screenOrigin.y + oy_}, alpha);
}

// ---- ParticleRuntime ----

std::vector<std::string> ParticleRuntime::expectedPreludeGlobals() {
  // From work/exe_chunks/chunk0.lst main constants / SETGLOBAL names.
  return {"kBlendNormal",
          "kBlendOpaque",
          "kBlendAdditiveAlpha",
          "kBlendSubtractive",
          "kBlendMultiplicative",
          "kBlendMode",
          "ValueMT",
          "CreateValue",
          "ParticleMemberMT",
          "fGreater",
          "fGreaterEqual",
          "Init",
          "Anim",
          "CompileParameters",
          "Spawn",
          "Value",
          "Vec2",
          "Vec3",
          "Color",
          "SetBlendMode",
          "NewParticleGenerator",
          "NewTimeout",
          "SetTexture",
          "RequireVelocity",
          "SetUpGravity",
          "Update",
          "GUI_Slider",
          "GUI_Texture",
          "GUI_Select",
          "GUI_PickTexture",
          "GUI_ColorPick",
          "GUI_Graph"};
}

void ParticleRuntime::spawnSoother(int clientIndex, float x, float y) {
  if (clientIndex < 0) return;
  if (static_cast<std::size_t>(clientIndex) >= spawned_.size()) spawned_.resize(static_cast<std::size_t>(clientIndex) + 1, 0);
  if (spawned_[static_cast<std::size_t>(clientIndex)]) return;
  auto effect = std::make_unique<ParticleEffect>(ctx_, clientIndex, x, y);
  if (!effect->ok()) {
    ctx_.log.write("[rachel] particles spawn failed client " + std::to_string(clientIndex));
    return;
  }
  spawned_[static_cast<std::size_t>(clientIndex)] = 1;
  char buf[160];
  std::snprintf(buf, sizeof buf,
                "[rachel] particles spawn client %d script=%s texture=%s blend=additive active=%d", clientIndex,
                effect->scriptPath().c_str(), effect->textureName().c_str(), effect->activeCount());
  ctx_.log.write(buf);
  effects_.push_back(std::move(effect));
  noteActive();
}

void ParticleRuntime::followClient(int clientIndex, float x, float y) {
  for (auto& e : effects_)
    if (e && e->clientIndex() == clientIndex) e->setOrigin(x, y);
}

void ParticleRuntime::noteActive() {
  const int n = activeCount();
  if (n == lastLoggedActive_) return;
  lastLoggedActive_ = n;
  ctx_.log.write("[rachel] particles active=" + std::to_string(n));
}

void ParticleRuntime::update(double dtSec) {
  for (auto& e : effects_)
    if (e) e->update(dtSec);
  std::erase_if(effects_, [](const std::unique_ptr<ParticleEffect>& e) { return !e || e->finished(); });
  noteActive();
}

void ParticleRuntime::draw(gfx::Renderer& r, gfx::PointF origin, float alpha) const {
  for (const auto& e : effects_)
    if (e) e->draw(r, origin, alpha);
}

void ParticleRuntime::clear() {
  if (!effects_.empty() || !spawned_.empty()) {
    ctx_.log.write("[rachel] particles clear active=" + std::to_string(activeCount()) +
                   " effects=" + std::to_string(effects_.size()));
  }
  effects_.clear();
  spawned_.clear();
}

int ParticleRuntime::activeCount() const {
  int n = 0;
  for (const auto& e : effects_)
    if (e) n += e->activeCount();
  return n;
}

}  // namespace choco::games::rachel
