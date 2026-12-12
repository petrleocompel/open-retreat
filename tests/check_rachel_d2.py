"""Rachel's Retreat D2. Bamboo Island level 1 loads its nirvana-room seat graph. Each finished
client takes a seat after a solo gong. Headless seed 1 picks low-band vector 2,5,7 so the second
and third services post nirvana_mode_5 and nirvana_mode_7 after music_range has already logged
modes 1-3. The win stays 420/3.
"""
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

BAMBOO = (90, 453)
START = (400, 470)
C0, C1, C2 = (382, 230), (410, 244), (437, 260)
R4, R2 = (508, 247), (28, 127)
GONG = (86, 130)
FINISH = (761, 60)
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
    click(START), "wait 800",
    # Gong each Ready client alone (same as M4) so pairs/time bonus does not change 420.
    "wait 3000", click(C0), click(R4),
    "wait 11000", click(GONG),
    "wait 3000", click(C1), click(R2),
    "wait 6000", click(C2), click(R2), click(R4),
    "wait 5000", click(GONG),
    "wait 8000", click(GONG),
    "wait 500", click(FINISH),
    "wait 500", "expect-window result_level 8000", "dump", "screenshot room.png",
    click(WIN_OK), "wait 400",
]
script = out / "room.script"
log = out / "room.log"
script.write_text("\n".join(steps) + "\n", encoding="utf-8")

with tempfile.TemporaryDirectory(dir=out) as profile:
    cmd = [str(args.openconche.resolve()), "--assets", str(args.assets.resolve()), "--userdir", profile,
           "--headless", "--script", str(script), "--log", str(log), "--log-input"]
    subprocess.run(cmd, check=True, timeout=_timeout(180), cwd=profile, stdout=subprocess.DEVNULL)
    text = log.read_text(encoding="utf-8", errors="replace")
    for image in Path(profile).glob("*.png"):
        image.replace(out / image.name)


def require(ok, message):
    if not ok:
        raise SystemExit(message + " (see %s)" % log)


for bad in ("[lua-error]", "[native-error]", "[engine-error]", "Main died", "[unimplemented",
            "is made late", "is not in the assets", "#####",
            "[audio] unknown event", "[audio] rejected", "[audio] missing file"):
    require(bad not in text, bad)

require("[rachel] nirvana_room file=configs/nirvana_rooms/location00level00.xml seats=10" in text,
        "the level room was not loaded")
# Headless seed 1 rolls low-band index 1 → 2,5,7 (R7 random band pick).
require("[rachel] nirvana_room vector_pick band=0 index=1 absolute=1 vector=2,5,7" in text,
        "seeded low-band vector pick missing")
require("[rachel] nirvana_room step=2/7 seats=1/10 vector=2,5,7" in text, "the first seat did not take step 2")
require("[rachel] nirvana_room step=5/7 seats=2/10 vector=2,5,7" in text, "the second seat did not take step 5")
require("[rachel] nirvana_room step=7/7 seats=3/10 vector=2,5,7" in text, "the third seat did not take step 7")
step2 = text.find("nirvana_room step=2/7")
step5 = text.find("nirvana_room step=5/7")
step7 = text.find("nirvana_room step=7/7")
require(0 < step2 < step5 < step7, "the room steps were not in order")
require("[rachel] music_range percent=0 band=0 nirvana_mode_1" in text, "music_range did not open on mode 1")
require("[rachel] music_range percent=33 band=1 nirvana_mode_2" in text, "music_range did not post mode 2")
require("[rachel] music_range percent=66 band=2 nirvana_mode_3" in text, "music_range did not post mode 3")
mode3 = text.find("[audio] nirvana_mode_3 -> music nirvana_mode_3")
mode5 = text.find("[audio] nirvana_mode_5 -> music nirvana_mode_5")
mode7 = text.find("[audio] nirvana_mode_7 -> music nirvana_mode_7")
require(mode3 > 0 and mode5 > mode3, "nirvana_mode_5 did not follow the range mode")
require(mode7 > mode5, "nirvana_mode_7 did not play")
require("loss_nirvana" not in text, "a correct seat applied loss_nirvana")
require("[rachel] depart client 0 station R4 karma +120 = 120 nirvana 1/3" in text, "the first award changed")
require("[rachel] depart client 2 station R4 karma +120 = 420 nirvana 3/3" in text, "the win total changed")
require("[rachel] win karma=420/350 nirvana=3/3" in text, "the level was not won")
require((out / "room.png").is_file() and (out / "room.png").stat().st_size > 1000, "missing screenshot room.png")
print("d2 ok", log)
