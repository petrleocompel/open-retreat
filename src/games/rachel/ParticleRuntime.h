#pragma once

// Rachel R13: isolated particle host for soother scripts (particles/client_soothers.lua).
// Own lua_State — never the main Rachel Lua 5.0 game state. SDK spawn/process/draw matches
// docs/re/particles.md; prelude globals verified against work/exe_chunks/chunk0.lst.

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include "gfx/Renderer.h"
#include "gfx/Texture.h"
#include "gfx/Types.h"

struct lua_State;

namespace choco::script {
struct ScriptContext;
class Rng;
}  // namespace choco::script

namespace choco::games::rachel {

// CPU pool used by one loaded particle script (CreateParticles / ProcessParticles / Draw).
class ParticlePool {
 public:
  struct Particle {
    float x = 0, y = 0;
    float scale = 1;
    float spin = 0, spinSpeed = 0;
    float ageMs = 0;
    float radius = 15;
    gfx::ColorF color{1, 1, 1, 1};
  };

  explicit ParticlePool(script::Rng& rng);

  int create(float count);  // CreateParticles(x): fractional accumulator
  void process(int ms);     // anim + expire (soother: fade 800 ms, scale grow, spin)
  void draw(gfx::Renderer& r, const gfx::Texture* tex, gfx::PointF origin, float windowAlpha) const;
  void clear();

  int activeCount() const { return static_cast<int>(active_.size()); }
  bool empty() const { return active_.empty(); }
  float accumulator() const { return acc_; }

  void setNumParticles(int n) { poolSize_ = n > 0 ? n : 1; }
  int numParticles() const { return poolSize_; }
  void setBlend(gfx::Blend b) { blend_ = b; }
  gfx::Blend blend() const { return blend_; }
  void setLifeMs(float ms) { lifeMs_ = ms; }
  void setScaleStart(float s) { scaleStart_ = s; }
  void setScaleGrowPerSecond(float g) { scaleGrow_ = g; }
  void setRingRadius(float r) { ringRadius_ = r; }
  void setColorStart(gfx::ColorF c) { colorStart_ = c; }
  void setColorEnd(gfx::ColorF c) { colorEnd_ = c; }

 private:
  float sample(float lo, float hi) const;
  script::Rng* rng_;
  std::vector<Particle> active_;
  float acc_ = 0;
  int poolSize_ = 10;
  gfx::Blend blend_ = gfx::Blend::Additive;
  float lifeMs_ = 800;
  float scaleStart_ = 0.13f;
  float scaleGrow_ = 0.037f;
  float ringRadius_ = 15;
  gfx::ColorF colorStart_{1, 1, 1, 1};
  gfx::ColorF colorEnd_{1, 1, 1, 0};
};

// One live soother effect bound to a client (script Update + pool).
class ParticleEffect {
 public:
  ParticleEffect(script::ScriptContext& ctx, int clientIndex, float x, float y);
  ~ParticleEffect();

  ParticleEffect(const ParticleEffect&) = delete;
  ParticleEffect& operator=(const ParticleEffect&) = delete;

  bool ok() const { return ok_; }
  int clientIndex() const { return client_; }
  void setOrigin(float x, float y) {
    ox_ = x;
    oy_ = y;
  }
  void update(double dtSec);
  void draw(gfx::Renderer& r, gfx::PointF screenOrigin, float alpha) const;
  void clear() { pool_.clear(); }
  int activeCount() const { return pool_.activeCount(); }
  bool finished() const { return emitLeft_ <= 0 && pool_.empty(); }
  const std::string& textureName() const { return textureName_; }
  const std::string& scriptPath() const { return scriptPath_; }

 private:
  static int luaCreateParticles(lua_State* L);
  static int luaSetNumParticles(lua_State* L);
  static int luaSetTexture(lua_State* L);
  static int luaSetBlendMode(lua_State* L);
  static int luaAllocate(lua_State* L);
  static int luaGetParticleMemberParts(lua_State* L);
  static int luaCompileParameters(lua_State* L);
  static int luaAccumulateInit(lua_State* L);
  static int luaAccumulateAnim(lua_State* L);
  static int luaNop(lua_State* L);
  static ParticleEffect* self(lua_State* L);

  void bindNatives();
  bool loadPrelude();
  bool loadScript(const std::string& rel);
  void callUpdate(double seconds);

  script::ScriptContext& ctx_;
  lua_State* L_ = nullptr;
  ParticlePool pool_;
  int client_ = -1;
  float ox_ = 0, oy_ = 0;
  double emitLeft_ = 2.5;  // seconds of Update emission, then drain
  bool ok_ = false;
  std::string scriptPath_ = "particles/client_soothers.lua";
  std::string textureName_ = "particles/8small";
  std::string scriptDir_ = "particles/";
  int nextMemberBase_ = 10;  // after pPosition(2) pUp(2) pScale(1) pColor(4) pFrame(1)
  mutable std::shared_ptr<gfx::Texture> tex_;
  mutable bool texTried_ = false;
};

// LevelScreen-owned runtime: spawn on soother, tick/draw, clear on retry / map return.
class ParticleRuntime {
 public:
  explicit ParticleRuntime(script::ScriptContext& ctx) : ctx_(ctx) {}

  void spawnSoother(int clientIndex, float x, float y);
  void update(double dtSec);
  void draw(gfx::Renderer& r, gfx::PointF origin, float alpha) const;
  void clear();
  void followClient(int clientIndex, float x, float y);

  int activeCount() const;
  int effectCount() const { return static_cast<int>(effects_.size()); }
  bool empty() const { return effects_.empty(); }

  // Globals the EXE particles.lua prelude installs (chunk0.lst). Used by the R13 check.
  static std::vector<std::string> expectedPreludeGlobals();

 private:
  void noteActive();

  script::ScriptContext& ctx_;
  std::vector<std::unique_ptr<ParticleEffect>> effects_;
  std::vector<char> spawned_;  // per-client soother already spawned this day
  int lastLoggedActive_ = -1;
};

}  // namespace choco::games::rachel
