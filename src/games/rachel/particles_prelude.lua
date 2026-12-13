-- Isolated particle prelude for Rachel R13.
-- Globals and blend constants match work/exe_chunks/chunk0.lst (pflib particles.lua).
-- Arithmetic metamethods are fixed-arity so they run on the engine's Lua 5.0.2 host;
-- the EXE chunk is Lua 5.1 (VARARG). Semantics for client_soothers.lua are unchanged.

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
  Create()
end

function Value(x) return CreateValue("value", {x}) end
function Vec2(a, b) return CreateValue("vec2", {a, b}) end
function Vec3(a, b, c) return CreateValue("vec3", {a, b, c}) end
function Color(a, b, c, d)
  if d == nil then return CreateValue("color", {a, b, c}) end
  return CreateValue("color", {a, b, c, d})
end

function SetBlendMode(m)
  _SetBlendMode(m)
end

function SetTexture(name)
  _SetTexture(name)
end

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

-- Prototype members (Allocate order matches T2dParticleRenderer).
pPosition = Allocate(2)
pUp = Allocate(2)
pScale = Allocate(1)
pColor = Allocate(4)
pFrame = Allocate(1)
