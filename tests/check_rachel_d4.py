"""Rachel's Retreat D4. A spa start runs the CAD delay, repeater and random-selector
nodes on cues the day actually posts. Retail delays are Immediate, so the click and
the service cue log delay 0 and still play at once. The Bamboo bed's selector has one
child and logs that branch. Mode windows are not behind those nodes.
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
C0 = (382, 230)
R4 = (508, 247)


def click(pt):
    return "click %d %d" % pt


steps = [
    "wait 7200",
    "expect-window nameedit 100", "type Avery", "expect-window enterok 100",
    "click 277 361", "wait 200",
    "click 672 186", "wait 17",
    "wait 1500", "click 738 575", "wait 400",
    click(BAMBOO), "expect-window prelevel 3000",
    click(START), "wait 800",
    "wait 2500", click(C0), click(R4),
    "wait 14000", "screenshot play.png",
    "quit",
]
script = out / "play.script"
log = out / "play.log"
script.write_text("\n".join(steps) + "\n", encoding="utf-8")
cmd = [str(args.openconche.resolve()), "--assets", str(assets), "--userdir", str(user),
       "--headless", "--script", str(script), "--log", str(log), "--log-input"]
subprocess.run(cmd, check=True, timeout=_timeout(180), cwd=user, stdout=subprocess.DEVNULL)
text = log.read_text(encoding="utf-8", errors="replace")
for image in user.glob("*.png"):
    image.replace(out / image.name)


def require(ok, message):
    if not ok:
        raise SystemExit(message + " (see %s)" % log)


for bad in ("[lua-error]", "[native-error]", "[engine-error]", "Main died", "[unimplemented",
            "is made late", "is not in the assets", "#####",
            "[audio] unknown event", "[audio] rejected", "[audio] missing file",
            "cannot stream", "cannot decode", "not started", "stop music not done"):
    require(bad not in text, bad)

require("[audio] button_click delay 0 ms" in text, "the UI click did not log its delay")
require("[audio] button_click repeat 1/1" in text, "the UI click did not log its repeater")
require("[audio] button_click -> oneshot button_click.ogg" in text, "the UI click did not play")
require("[audio] bamboo_environment delay 0 ms" in text, "the bed did not log its delay")
require("[audio] bamboo_environment repeat 1/1" in text, "the bed did not log its repeater")
require("[audio] bamboo_environment random BambooIsland" in text, "the bed did not log its selector")
require("[audio] music file cadi/audio/BambooIsland.ogg loop" in text, "the bed did not play")
require("[audio] client_finish delay 0 ms" in text, "the service cue did not log its delay")
require("[audio] client_finish repeat 1/1" in text, "the service cue did not log its repeater")
require("[audio] client_finish -> oneshot client_finish.ogg" in text, "the service cue did not play")
require("[audio] nirvana_mode_1 -> music nirvana_mode_1" in text, "mode 1 was dropped")
require("[rachel] music_range percent=0 band=0 nirvana_mode_1" in text, "the day did not open on mode 1")
print("d4 ok", log)
