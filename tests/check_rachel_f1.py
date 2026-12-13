"""Rachel's Retreat F1. On Bamboo Island level 1 a client walks from the door to a waiting spot,
then to a station, then toward the exit. R12 draws the housewife via TClient/TBody states_table
packs (g_* frames). M4's fail/retry/win numbers stay in check_rachel_m4.py."""
import argparse
import hashlib
import os
import re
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

# Same route as M4 up to Start. Client 0 arrives at 2s (door 750,50) and walks to 382,230,
# then to R4 on platform 5.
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
    click(START),
    # Clock is running. At ~2.5s client 0 has just left the door.
    "wait 2500", "dump", "screenshot arrive.png",
    # The door-to-waiting walk is about 2.6s, so by ~5.5s they are standing on the spot.
    "wait 3000", "dump", "screenshot waiting.png",
    click(C0), click(R4),
    "wait 400", "dump", "screenshot tostation.png",
    "wait 1200", "dump", "screenshot station.png",
    # Service is 10s from the assign; gong the Ready client so depart awards 120.
    "wait 10000", "click 86 130", "wait 2500", "dump", "screenshot depart.png",
]
script = out / "play.script"
log = out / "play.log"
script.write_text("\n".join(steps) + "\n", encoding="utf-8")

with tempfile.TemporaryDirectory(dir=out) as profile:
    cmd = [str(args.openconche.resolve()), "--assets", str(args.assets.resolve()), "--userdir", profile,
           "--headless", "--script", str(script), "--log", str(log), "--log-input"]
    subprocess.run(cmd, check=True, timeout=_timeout(120), cwd=profile, stdout=subprocess.DEVNULL)
    text = log.read_text(encoding="utf-8", errors="replace")
    for image in Path(profile).glob("*.png"):
        image.replace(out / image.name)

def require(ok, message):
    if not ok:
        raise SystemExit(message + " (see %s)" % log)

for bad in ("[lua-error]", "[native-error]", "[engine-error]", "Main died", "[unimplemented",
            "is made late", "is not in the assets", "#####"):
    require(bad not in text, bad)

require("[rachel] play location00 level00 day=55 clients=4 stations=R2@0,R4@5,R1@1" in text, "level was not loaded")
require("[rachel] tclient client 0 archetype=housewife" in text, "the housewife TClient pack was not used")
require("[rachel] tclient body client 0 pack=housewife" in text, "TBody states_table pack was not applied")
require("[rachel] walk client 0 from 750,50 to 382,230" in text, "client 0 did not leave the door for the waiting spot")
require("[rachel] assign client 0 -> R4 service=10s" in text, "client 0 was not assigned to R4")
require("[rachel] depart client 0 station R4 karma +120 = 120 nirvana 1/3" in text, "R4 karma was not 120")

station = re.search(r"\[rachel\] station R4 at (\d+),(\d+)", text)
require(station is not None, "R4 was not placed")
at = "%s,%s" % (station.group(1), station.group(2))
require(("[rachel] walk client 0 from 382,230 to " + at) in text, "client 0 did not walk to R4")
# Ready clients return to the waiting spot for the gong, then exit from there (not from the station).
require("[rachel] walk client 0 from 382,230 to 795,0" in text, "client 0 did not leave toward the exit")

points = {(int(x), int(y)) for x, y in re.findall(r"\[rachel\] walk client 0 at (\d+),(\d+)", text)}
require(len(points) >= 3, "client 0 did not report enough positions")
require((382, 230) in points, "client 0 did not reach the waiting spot")
xs = [p[0] for p in points]
require(max(xs) - min(xs) >= 40, "client 0's logged x did not change")

for name in ("arrive.png", "waiting.png", "tostation.png", "station.png", "depart.png"):
    path = out / name
    require(path.is_file() and path.stat().st_size > 1000, "missing screenshot " + name)

def digest(name):
    return hashlib.sha256((out / name).read_bytes()).hexdigest()

require(digest("arrive.png") != digest("waiting.png"), "arrive and waiting screenshots match")
require(digest("waiting.png") != digest("station.png"), "waiting and station screenshots match")
require(digest("station.png") != digest("depart.png"), "station and depart screenshots match")
print("f1 ok", log)
