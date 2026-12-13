"""Rachel's Retreat R13. Scripted soother particles spawn, draw, fade, and clear.

Hire worker+assistant on Bamboo L1 (D3 path). Soother build runs particles/client_soothers.lua
in an isolated particle host: spawn log, live active count in the window dump, texture draw
(screenshots differ across spawn/active/fade/expired), and clear on retry + map return.
Bamboo L1 unassisted score path stays 420/3 (M4).
"""
import argparse
import hashlib
import os
import re
import shutil
from pathlib import Path
import subprocess


def _timeout(seconds):
    return float(seconds) * float(os.environ.get("RACHEL_CHECK_TIMEOUT_SCALE", "1"))


parser = argparse.ArgumentParser()
parser.add_argument("--openconche", type=Path, required=True)
parser.add_argument("--assets", type=Path, required=True)
parser.add_argument("--workdir", type=Path, required=True)
args = parser.parse_args()
out = args.workdir.resolve()
if out.exists():
    shutil.rmtree(out)
out.mkdir(parents=True)
assets = args.assets.resolve()

BAMBOO = (90, 453)
START = (400, 470)
WORKER = (176, 106)
C0, C1, C2 = (382, 230), (410, 244), (437, 260)
R4, R2 = (508, 247), (28, 127)
GONG = (86, 130)
FINISH = (761, 60)


def click(pt):
    return "click %d %d" % pt


def boot_new():
    return [
        "wait 7200",
        "expect-window nameedit 100", "type Avery", "expect-window enterok 100",
        "click 277 361", "wait 200",
        "click 672 186", "wait 17",
        "wait 1500", "click 738 575", "wait 400",
    ]


def run(user, log, steps, wipe=True):
    if wipe and user.exists():
        shutil.rmtree(user)
    user.mkdir(parents=True, exist_ok=True)
    script = log.with_suffix(".script")
    script.write_text("\n".join(steps) + "\n", encoding="utf-8")
    cmd = [str(args.openconche.resolve()), "--assets", str(assets), "--userdir", str(user),
           "--headless", "--script", str(script), "--log", str(log), "--log-input"]
    proc = subprocess.run(cmd, timeout=_timeout(420), cwd=user, stdout=subprocess.DEVNULL)
    for image in user.glob("*.png"):
        image.replace(out / image.name)
    text = log.read_text(encoding="utf-8", errors="replace") if log.is_file() else ""
    if proc.returncode != 0:
        raise SystemExit("openconche exited %s\n%s" % (proc.returncode, "\n".join(text.splitlines()[-60:])))
    return text


def require(ok, message, log):
    if not ok:
        raise SystemExit(message + " (see %s)" % log)


def forbid(text, log):
    for bad in ("[lua-error]", "[native-error]", "[engine-error]", "Main died", "[unimplemented",
                "is made late", "is not in the assets", "#####",
                "[rachel] particles prelude", "[rachel] particles script:",
                "[rachel] particles Update:", "[rachel] particles spawn failed",
                "[rachel] particles texture missing"):
        require(bad not in text, bad, log)


def digest(name):
    return hashlib.sha256((out / name).read_bytes()).hexdigest()


def particle_counts(text):
    # Window dump: "particles=N". Live log: "[rachel] particles active=N".
    dump = [int(m) for m in re.findall(r"\bparticles=(\d+)\b", text)]
    active = [int(m) for m in re.findall(r"\[rachel\] particles active=(\d+)", text)]
    return dump + active


# chunk0.lst prelude globals the host must expose (ParticleRuntime::expectedPreludeGlobals)
EXPECTED = [
    "kBlendNormal", "kBlendOpaque", "kBlendAdditiveAlpha", "kBlendSubtractive",
    "kBlendMultiplicative", "kBlendMode", "ValueMT", "CreateValue", "ParticleMemberMT",
    "fGreater", "fGreaterEqual", "Init", "Anim", "CompileParameters", "Spawn", "Value",
    "Vec2", "Vec3", "Color", "SetBlendMode", "NewParticleGenerator", "NewTimeout",
    "SetTexture", "RequireVelocity", "SetUpGravity", "Update", "GUI_Slider", "GUI_Texture",
    "GUI_Select", "GUI_PickTexture", "GUI_ColorPick", "GUI_Graph",
]
# engine/tests/check_rachel_r13.py → repo root is parents[2]
chunk0 = (Path(__file__).resolve().parents[2] / "work" / "exe_chunks" / "chunk0.lst").resolve()
require(chunk0.is_file(), "chunk0.lst missing at %s" % chunk0, out / "missing.log")
chunk_text = chunk0.read_text(encoding="utf-8", errors="replace")
for name in EXPECTED:
    require(('"%s"' % name) in chunk_text, "chunk0.lst missing prelude global " + name, chunk0)

# --- 1) Spawn / active / fade / expire on soother build ------------------------------------
fx_user = out / "user-fx"
fx_log = out / "fx.log"
fx_text = run(fx_user, fx_log, boot_new() + [
    click(BAMBOO), "expect-window prelevel 3000",
    click(START), "wait 800",
    "wait 3000", click(WORKER), click(WORKER),
    # Worker seats + builds soothers quickly; capture while the 800 ms fade is live.
    "wait 800", "dump", "screenshot spawn.png",
    "wait 200", "dump", "screenshot active.png",
    "wait 400", "dump", "screenshot fade.png",
    "wait 1500", "dump", "screenshot expired.png",
])
forbid(fx_text, fx_log)
require("[rachel] soother client 0 station R4" in fx_text and
        "particles=particles/client_soothers.lua" in fx_text,
        "soother build missing", fx_log)
require("[rachel] particles spawn client 0 script=particles/client_soothers.lua "
        "texture=particles/8small blend=additive" in fx_text,
        "particle spawn log missing", fx_log)
counts = particle_counts(fx_text)
require(any(c > 0 for c in counts), "never showed live particles", fx_log)
require(any(c == 0 for c in counts), "particles never reached zero", fx_log)
for name in ("spawn.png", "active.png", "fade.png", "expired.png"):
    path = out / name
    require(path.is_file() and path.stat().st_size > 1000, "missing screenshot " + name, fx_log)
require(digest("spawn.png") != digest("expired.png") or digest("active.png") != digest("expired.png"),
        "particle screenshots never differed", fx_log)
(out / "active_counts.txt").write_text(
    "counts=" + ",".join(str(c) for c in counts) + "\nmax=%d\n" % max(counts or [0]),
    encoding="utf-8")

# --- 2) Resolved-day retry clears particles (staffed day wins; OnRetry resets) -------------
retry_user = out / "user-retry"
retry_log = out / "retry.log"
retry_text = run(retry_user, retry_log, boot_new() + [
    click(BAMBOO), "expect-window prelevel 3000",
    click(START), "wait 800",
    "wait 3000", click(WORKER), click(WORKER),
    "wait 900", "dump", "screenshot before-retry.png",
    # Staff seats clients and the day wins; OnRetry is valid once end_ != None.
    "wait 56000", "expect-window result_level 8000",
    "lua OnRetry()", "wait 800", "dump", "screenshot after-retry.png",
], wipe=True)
forbid(retry_text, retry_log)
require("[rachel] particles spawn client 0" in retry_text, "retry path never spawned", retry_log)
require("[rachel] particles clear" in retry_text, "retry did not clear particles", retry_log)
after = retry_text.split("[rachel] particles clear")[-1]
require(re.search(r"\bparticles=0\b", after) is not None or "[rachel] particles active=0" in after,
        "live particles after retry", retry_log)

# --- 3) Map return clears -----------------------------------------------------------------
map_user = out / "user-map"
map_log = out / "map.log"
map_text = run(map_user, map_log, boot_new() + [
    click(BAMBOO), "expect-window prelevel 3000",
    click(START), "wait 800",
    "wait 3000", click(WORKER), click(WORKER),
    "wait 900", "dump",
    # OnExitToMap → fsm event 4 → toMap → LevelScreen::stop → clearParticles.
    "lua OnExitToMap()", "wait 800", "dump", "screenshot after-map.png",
])
forbid(map_text, map_log)
require("[rachel] particles spawn client 0" in map_text, "map path never spawned", map_log)
require("[rachel] OnExitToMap" in map_text, "OnExitToMap was not called", map_log)
require("[rachel] particles clear" in map_text, "map return did not clear particles", map_log)
require("[rachel] screen CanlMapScreen" in map_text, "did not return to map", map_log)

# --- 4) Unassisted Bamboo L1 still 420/3 ---------------------------------------------------
score_user = out / "user-score"
score_log = out / "score.log"
score_text = run(score_user, score_log, boot_new() + [
    click(BAMBOO), "expect-window prelevel 3000",
    click(START), "wait 800",
    "wait 3000", click(C0), click(R4),
    "wait 11000", click(GONG),
    "wait 3000", click(C1), click(R2),
    "wait 6000", click(C2), click(R2), click(R4),
    "wait 5000", click(GONG),
    "wait 8000", click(GONG),
    "wait 500", click(FINISH),
    "wait 500", "expect-window result_level 8000",
    "dump", "screenshot win.png",
])
forbid(score_text, score_log)
require("[rachel] win karma=420/350 nirvana=3/3" in score_text, "Bamboo L1 score drifted", score_log)
require("[rachel] particles spawn" not in score_text, "unassisted path spawned particles", score_log)

print("r13 ok", out)
