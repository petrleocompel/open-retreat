"""Rachel's Retreat M4. One Bamboo Island level: load the scene, serve three clients, win once,
fail once, retry, and return to the map. A busy station rejects the client already in service.

R2: karma and nirvana land when Ready clients are gonged (or auto-sent / day-end flushed). Meeting
3/350 no longer ends the day early — the day clock (or Finish) resolves the win, so this script
waits out the 55s day after seating."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

def _timeout(seconds):
    return float(seconds) * float(os.environ.get("RACHEL_CHECK_TIMEOUT_SCALE", "1"))


parser = argparse.ArgumentParser()
parser.add_argument("--openconche", type=Path, required=True)
parser.add_argument("--assets", type=Path, required=True)
parser.add_argument("--workdir", type=Path, required=True)
args = parser.parse_args()
out = args.workdir.resolve()
out.mkdir(parents=True, exist_ok=True)

# Same route as M3 up to Start. Waiting points and station platforms are the zone and scene positions
# (client 0 at 382,230 wants R4 at platform 5; client 1 at 410,244 wants R2 at platform 0).
BAMBOO = (90, 453)
START = (400, 470)
C0, C1, C2 = (382, 230), (410, 244), (437, 260)
R4, R2 = (508, 247), (28, 127)
GONG = (86, 130)
FINISH = (761, 60)
# Fail / win dialog buttons. The lost-screen buttons are literal x,y with a 95x34 image; the win
# button is centred (kCenter-20, kCenter+137) on the 800x600 result screen.
RETRY = (530, 480)
WIN_OK = (380, 437)


def click(pt):
    return "click %d %d" % pt


steps = [
    "wait 7200",
    "expect-window nameedit 100", "type Avery", "expect-window enterok 100",
    "click 277 361", "wait 200",
    "click 672 186", "wait 17",
    "wait 1500", "click 738 575", "wait 400",
    click(BAMBOO), "expect-window prelevel 3000",
    click(START), "wait 800", "dump", "screenshot play.png",
    # Nobody is seated. The day (55s) runs out and the client goal fails once.
    "wait 56000", "expect-window file_dialog 8000", "dump", "screenshot fail.png",
    click(RETRY), "wait 400", "dump",
    # Retry: seat the three housewives. Gong each Ready client alone so the pair bonus does not
    # change the long-standing 420 karma total. Client 2 is offered to R2 while client 1 is still there.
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
script = out / "play.script"
log = out / "play.log"
script.write_text("\n".join(steps) + "\n", encoding="utf-8")

with tempfile.TemporaryDirectory(dir=out) as profile:
    cmd = [str(args.openconche.resolve()), "--assets", str(args.assets.resolve()), "--userdir", profile,
           "--headless", "--script", str(script), "--log", str(log), "--log-input"]
    subprocess.run(cmd, check=True, timeout=_timeout(240), cwd=profile, stdout=subprocess.DEVNULL)
    text = log.read_text(encoding="utf-8", errors="replace")
    for image in Path(profile).glob("*.png"):
        image.replace(out / image.name)

def require(ok, message):
    if not ok:
        raise SystemExit(message + " (see %s)" % log)

for bad in ("[lua-error]", "[native-error]", "[engine-error]", "Main died", "[unimplemented",
            "is made late", "is not in the assets", "#####"):
    require(bad not in text, bad)

require(text.count("[rachel] handoff location00 level00") == 1, "Start did not hand off once")
require("[rachel] play location00 level00 day=55 clients=4 stations=R2@0,R4@5,R1@1" in text, "level was not loaded")
require("scene=scenes/locations/location00/location00.sxm" in text, "location scene was not named")
require("gui=scenes/locations/location00/location00gui.sxm" in text, "location gui was not named")
require("zones=configs/zone00.zxm" in text, "zone file was not named")
require(text.count("[rachel] clock started") == 2, "clock should start on play and on retry")
require("[rachel] station R4 at 508,247" in text, "R4 was not placed on platform 5")
require("[rachel] station R2 at 28,127" in text, "R2 was not placed on platform 0")
require("[rachel] client 0 at 382,230" in text, "client 0 was not at the first waiting point")
require(text.count("[rachel] fail clients") == 1, "failure did not resolve once")
require(text.count("[rachel] result scripts/fail_level_dialog.lua") == 1, "failure dialog was not opened")
require(text.count("[rachel] retry") == 1, "retry did not reset")
require("[rachel] busy R2 rejected client 2" in text, "a busy station accepted a second client")
require("[rachel] assign client 0 -> R4 service=10s" in text, "client 0 was not assigned to R4")
require("[rachel] assign client 1 -> R2 service=10s" in text, "client 1 was not assigned to R2")
require("[rachel] assign client 2 -> R4 service=10s" in text, "client 2 was not assigned after R2 was busy")
require("[rachel] depart client 0 station R4 karma +120 = 120 nirvana 1/3" in text, "R4 karma was not 120")
require("[rachel] depart client 1 station R2 karma +180 = 300 nirvana 2/3" in text, "R2 karma was not 180")
require("[rachel] depart client 2 station R4 karma +120 = 420 nirvana 3/3" in text, "the third service did not free the score")
require("[rachel] hud karma=420/350 nirvana=3/3" in text, "hud did not show the win totals")
require(text.count("[rachel] win karma=420/350 nirvana=3/3") == 1, "win did not resolve once")
require(text.count("[rachel] result scripts/result_level_dialog.lua") == 1, "win dialog was not opened")
stopped = text.rfind("[rachel] level stopped")
require(stopped > 0, "returning to the map did not stop the level")
tail = text[stopped:]
require("arrive client" not in tail and "[rachel] hud " not in tail and "clock started" not in tail,
        "the level kept updating after the map")
require("screen CanlMapScreen" in tail, "Win did not return to the map")
for name in ("play.png", "fail.png", "win.png", "map.png"):
    require((out / name).is_file() and (out / name).stat().st_size > 1000, "missing screenshot " + name)
print("m4 ok", log)
