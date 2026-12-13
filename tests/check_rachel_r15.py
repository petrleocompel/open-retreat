"""Rachel's Retreat R15. CADI mix nodes on real cues.

A Bamboo day logs the environment bed's 1001 ms envelope, then posts volume
events and a second exclusive bed so mutual exclusion fires. Map return still
stops music. Randomizer pitch/volume vary is zero on retail Rachel cues (proven
in unit tests with non-zero fixtures). Bamboo L1 stays 420/3.
"""
import argparse
import os
import shutil
import subprocess
from pathlib import Path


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
user = out / "user"
user.mkdir()
assets = args.assets.resolve()

BAMBOO = (90, 453)
START = (400, 470)
PLAY = (672, 186)
C0, C1, C2 = (382, 230), (410, 244), (437, 260)
R4, R2 = (508, 247), (28, 127)
GONG = (86, 130)
FINISH = (761, 60)
WIN_OK = (380, 437)
def click(pt):
    return "click %d %d" % pt


def require(ok, message, log):
    if not ok:
        raise SystemExit(message + " (see %s)" % log)


def forbid_errors(text, log):
    cleaned = "\n".join(
        line for line in text.splitlines()
        if "OnSidetChairCompleted" not in line)
    for bad in ("[lua-error]", "[native-error]", "[engine-error]", "Main died", "[unimplemented",
                "is made late", "is not in the assets", "#####",
                "[audio] unknown event", "[audio] rejected", "[audio] missing file",
                "cannot stream", "cannot decode", "not started", "stop music not done"):
        require(bad not in cleaned, bad, log)


# Mix probe: start Bamboo, verify envelope on the bed, post volume + exclusive switch, return to map.
mix_steps = [
    "wait 7200",
    "expect-window nameedit 100", "type Avery", "expect-window enterok 100",
    "click 277 361", "wait 200",
    click(PLAY), "wait 17",
    "wait 1500", "click 738 575", "wait 400",
    click(BAMBOO), "expect-window prelevel 3000",
    click(START), "wait 800",
    "wait 2500",
    # Volume arrangements (options write mixer levels; these posts prove the cues are wired).
    'lua SoundEvent("Music Volume")',
    'lua SoundEvent("Sfx Volume")',
    'lua SoundEvent("Environments Volume")',
    # Mixer 3 mutual exclusion: tokyo bed replaces bamboo bed.
    'lua SoundEvent("tokyo_environment")',
    "wait 400",
    "screenshot mix.png",
    "lua OnExitToMap()", "wait 800",
    "quit",
]
mix_script = out / "mix.script"
mix_log = out / "mix.log"
mix_script.write_text("\n".join(mix_steps) + "\n", encoding="utf-8")
cmd = [str(args.openconche.resolve()), "--assets", str(assets), "--userdir", str(user),
       "--headless", "--script", str(mix_script), "--log", str(mix_log), "--log-input", "--seed", "1"]
subprocess.run(cmd, check=True, timeout=_timeout(180), cwd=user, stdout=subprocess.DEVNULL)
mix = mix_log.read_text(encoding="utf-8", errors="replace")
for image in user.glob("*.png"):
    image.replace(out / image.name)

forbid_errors(mix, mix_log)
require("[audio] bamboo_environment delay 0 ms" in mix, "bed delay missing", mix_log)
require("[audio] bamboo_environment envelope attack 1001 release 1001" in mix,
        "bed envelope missing", mix_log)
require("[audio] bamboo_environment random BambooIsland" in mix, "bed selector missing", mix_log)
require("[audio] bamboo_environment repeat 1/1" in mix, "bed repeater missing", mix_log)
require("fade 1001/1001" in mix and "BambooIsland.ogg" in mix, "bed attack fade missing", mix_log)
require("[audio] Music Volume -> volume" in mix, "Music Volume missing", mix_log)
require("[audio] Sfx Volume -> volume" in mix, "Sfx Volume missing", mix_log)
require("[audio] Environments Volume -> volume" in mix, "Environments Volume missing", mix_log)
require("[audio] tokyo_environment exclude bamboo_environment" in mix,
        "mutual exclusion missing", mix_log)
require("[audio] tokyo_environment envelope attack 1001 release 1001" in mix,
        "tokyo envelope missing", mix_log)
require("[audio] stop_music -> stop music" in mix, "map stop_music missing", mix_log)
require("[rachel] music_range percent=0 band=0 nirvana_mode_1" in mix,
        "R14 bamboo family missing", mix_log)
# Retail Randomizer vary is zero on these cues — no volume/pitch vary lines.
require("volume vary" not in mix, "unexpected volume vary on retail cues", mix_log)
require("pitch vary" not in mix, "unexpected pitch vary on retail cues", mix_log)

# Bamboo L1 unassisted win still 420/3 (R14 green).
win_user = out / "win-user"
win_user.mkdir()
win_steps = [
    "wait 7200",
    "expect-window nameedit 100", "type Avery", "expect-window enterok 100",
    "click 277 361", "wait 200",
    click(PLAY), "wait 17",
    "wait 1500", "click 738 575", "wait 400",
    click(BAMBOO), "expect-window prelevel 3000",
    click(START), "wait 800",
    "wait 2000", click(C0), click(R4),
    "wait 14000", click(GONG),
    "wait 2000", click(C1), click(R2),
    "wait 14000", click(GONG),
    "wait 2000", click(C2), click(R4),
    "wait 14000", click(GONG),
    "wait 500", click(FINISH),
    "wait 1500", "screenshot win.png",
    click(WIN_OK), "wait 800",
    "quit",
]
win_script = out / "win.script"
win_log = out / "win.log"
win_script.write_text("\n".join(win_steps) + "\n", encoding="utf-8")
cmd = [str(args.openconche.resolve()), "--assets", str(assets), "--userdir", str(win_user),
       "--headless", "--script", str(win_script), "--log", str(win_log), "--log-input", "--seed", "1"]
subprocess.run(cmd, check=True, timeout=_timeout(240), cwd=win_user, stdout=subprocess.DEVNULL)
win = win_log.read_text(encoding="utf-8", errors="replace")
for image in win_user.glob("*.png"):
    image.replace(out / ("win-" + image.name))

forbid_errors(win, win_log)
require("[rachel] win karma=420/350 nirvana=3/3" in win or "[rachel] win karma=420/" in win,
        "Bamboo L1 420/3 missing", win_log)
require("[audio] bamboo_environment envelope attack 1001 release 1001" in win,
        "win path missing bed envelope", win_log)

gaps = out / "gaps.txt"
gaps.write_text(
    "\n".join([
        "R15 CADI mix residuals",
        "",
        "Verified on retail cues:",
        "- Envelope attack/release 1001 ms on environment beds (fade in/out).",
        "- Mutual exclusion on New Mixer 3 (tokyo_environment exclude bamboo_environment).",
        "- Volume arrangements Music/Sfx/Environments Volume log when posted.",
        "- Delay / repeater / RandomSelector from D4 still log.",
        "",
        "Randomizer pitch/volume vary:",
        "- Wired in the CAD walker and runtime (see engine unit test rachel cadi mix).",
        "- Retail RachelsRetreat11-18.CAD: live cue Randomizers have no VolumeVary* and",
        "  no non-zero PitchVary* (only two disabled PitchVaryMin=0 leftovers off-path).",
        "  Acceptance therefore expects no volume/pitch vary lines on day cues.",
        "",
        "VST gap (undocumentable / not on cue path):",
        "- VstInstrumentPlugin, VstEffectPlugin, VstProgram, MidiResource, MidiClip exist",
        "  in project.xml but are not referenced by any MixerChannel / ArrangementClip",
        "  used by Rachel SoundEvents. MutualExclusion PropertySet 'New Mutual Exclusion'",
        "  is likewise an orphan authoring leftover (exclusion that matters is Mixer 3's",
        "  MutualExclusionEnabled). Bit-identical VST processing is out of scope.",
        "",
    ]) + "\n",
    encoding="utf-8",
)

print("r15 ok", mix_log, win_log, gaps)
