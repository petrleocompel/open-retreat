"""Rachel's Retreat F5. Bamboo Island level 1 still plays its environment bed, then the nirvana-count
mode. One finished client crosses music_range_1 (25% of the 3-client goal is 33%) and the bed switches
to nirvana_mode_2. Winning returns to the map, which still stops music.

Headless runs log the play and stop lines. Music streams are not decoded there.
"""
import argparse
import os
import re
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
C0, C1, C2 = (382, 230), (410, 244), (437, 260)
R4, R2 = (508, 247), (28, 127)
GONG = (86, 130)
FINISH = (761, 60)
WIN_OK = (380, 437)


def click(pt):
    return "click %d %d" % pt


def run(name, steps, timeout):
    script = out / (name + ".script")
    log = out / (name + ".log")
    script.write_text("\n".join(steps) + "\n", encoding="utf-8")
    cmd = [str(args.openconche.resolve()), "--assets", str(assets), "--userdir", str(user),
           "--headless", "--script", str(script), "--log", str(log), "--log-input"]
    subprocess.run(cmd, check=True, timeout=_timeout(timeout), cwd=user, stdout=subprocess.DEVNULL)
    text = log.read_text(encoding="utf-8", errors="replace")
    for image in user.glob("*.png"):
        image.replace(out / image.name)
    return text


def require(ok, message, log):
    if not ok:
        raise SystemExit(message + " (see %s)" % log)


play = [
    "wait 7200",
    "expect-window nameedit 100", "type Avery", "expect-window enterok 100",
    "click 277 361", "wait 200",
    "click 672 186", "wait 17",
    "wait 1500", "click 738 575", "wait 400",
    click(BAMBOO), "expect-window prelevel 3000",
    click(START), "wait 800",
    # Three services + solo gongs (same seats as M6/D2). Ready clients must be sent for music_range.
    "wait 3000", click(C0), click(R4),
    "wait 11000", click(GONG),
    "wait 3000", click(C1), click(R2),
    "wait 6000", click(C2), click(R2), click(R4),
    "wait 5000", click(GONG),
    "wait 8000", click(GONG),
    "wait 500", click(FINISH),
    "wait 500", "expect-window result_level 8000", "dump", "screenshot win.png",
    click(WIN_OK), "wait 800", "dump", "screenshot map.png",
]
play_log = out / "play.log"
text = run("play", play, 180)
for bad in ("[lua-error]", "[native-error]", "[engine-error]", "Main died", "[unimplemented",
            "is made late", "is not in the assets", "#####",
            "[audio] unknown event", "[audio] rejected", "[audio] missing file",
            "cannot stream", "cannot decode", "not started", "stop music not done"):
    require(bad not in text, bad, play_log)

require(text.count("[rachel] music bamboo_environment") == 1, "the level bed started more than once", play_log)
require("[audio] music file cadi/audio/BambooIsland.ogg loop" in text, "the level bed did not play", play_log)
require("[audio] button_click -> oneshot button_click.ogg" in text, "no UI click", play_log)
require("[audio] client_finish -> oneshot client_finish.ogg" in text, "no service cue", play_log)
require("[rachel] music_range percent=0 band=0 nirvana_mode_1" in text, "the day did not open on mode 1", play_log)
require("[audio] nirvana_mode_1 -> music nirvana_mode_1" in text, "nirvana_mode_1 did not play", play_log)
switched = text.find("[rachel] depart client 0 ")
require(switched > 0, "no client finished", play_log)
after = text[switched:]
require("[rachel] music_range " in after and "band=1 nirvana_mode_2" in after,
        "nirvana did not cross music_range_1", play_log)
require("[audio] nirvana_mode_2 -> music nirvana_mode_2" in after, "the bed did not switch to nirvana_mode_2", play_log)
require("nirvana2.ogg" in text or "nirvana_mode_2" in text, "mode 2 did not name its stem", play_log)

stopped = text.rfind("[rachel] level stopped")
require(stopped > 0, "the map return did not stop the level", play_log)
before = text[max(0, stopped - 900):stopped]
require("[audio] stop_music -> stop music" in before, "map return did not stop music", play_log)
mapped = text[stopped:]
require("audio music none" in mapped, "level music was still playing on the map", play_log)
require("[rachel] win karma=420/350 nirvana=3/3" in text, "the level was not won", play_log)
print("f5 ok", play_log)
