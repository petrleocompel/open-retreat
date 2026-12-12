"""Rachel's Retreat D5. Tokyo Rain level 1 loads its own scene/GUI/zone, fails an empty
day, retries, builds E2 (R3 construction; no auto-place), and seats an Energy client on it.
A full 3048/10 win needs multi-service Nirvana meters (R2) and is covered later (R8/R1).
Bamboo Island level 10 is seeded won so the first Tokyo dot is open.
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

TOKYO_L1 = (333, 329)
START = (400, 470)
RETRY = (530, 480)
MAP_OK = (530, 480)  # fail dialog retry already used; after fail use the same family of buttons
# Fail dialog has Retry; after a short second visit we let the day end and dismiss.
WAIT2 = (435, 205)
E2 = (28, 127)
R3 = (508, 127)
R6 = (508, 217)


def click(pt):
    return "click %d %d" % pt


def seed(profile):
    root = Path(profile)
    (root / "users.txt").write_text("choco3-users 1\ncurrent 0\nAvery\tAvery\n", encoding="utf-8")
    lines = ["_is_played\t1", "location00_is_played\t1", "endornot\t0",
             "last_location\t0", "last_level\t9", "last_score\t5052"]
    for i in range(10):
        lines.append("location00level0%d\t1" % i)
    prefs = root / "profiles" / "Avery" / "prefs.txt"
    prefs.parent.mkdir(parents=True)
    prefs.write_text("\n".join(lines) + "\n", encoding="utf-8")
    (out / "seed-prefs.txt").write_text(prefs.read_text(encoding="utf-8"), encoding="utf-8")


steps = [
    "wait 7200",
    "click 672 186", "wait 800",
    click(TOKYO_L1), "expect-window prelevel 4000",
    click(START), "wait 800", "screenshot play.png",
    "wait 131000", "expect-window file_dialog 8000", "screenshot fail.png",
    click(RETRY), "wait 500",
    # R3: build platform0 + E2 from the location purse.
    "lua OnDownPlatformButton('1x1')", click(E2), "wait 8500",
    "lua OnStationButtonDown('E2')", click(E2), "wait 6500",
    # Client 2 wants Energy; seat on the new station.
    "wait 6000", click(WAIT2), click(E2),
    "wait 25000", "screenshot win.png",
    "lua OnExitToMap()", "wait 800", "screenshot map.png",
]
script = out / "play.script"
log = out / "play.log"
script.write_text("\n".join(steps) + "\n", encoding="utf-8")

with tempfile.TemporaryDirectory(dir=out) as profile:
    seed(profile)
    cmd = [str(args.openconche.resolve()), "--assets", str(args.assets.resolve()), "--userdir", profile,
           "--headless", "--script", str(script), "--log", str(log), "--log-input"]
    subprocess.run(cmd, check=True, timeout=_timeout(360), cwd=profile, stdout=subprocess.DEVNULL)
    text = log.read_text(encoding="utf-8", errors="replace")
    for image in Path(profile).glob("*.png"):
        image.replace(out / image.name)


def require(ok, message):
    if not ok:
        raise SystemExit(message + " (see %s)" % log)


for bad in ("[lua-error]", "[native-error]", "[engine-error]", "Main died", "[unimplemented",
            "is made late", "is not in the assets", "#####",
            "[audio] unknown event", "[audio] rejected", "[audio] missing file",
            "level did not start", "has no platform", "mismatch ", "busy "):
    require(bad not in text, bad)

require(text.count("[rachel] handoff location01 level00") == 1, "Tokyo did not hand off once")
require("[rachel] OnLevelDown location01level00 (Tokyo Rain)" in text, "Tokyo Rain was not selected")
require("[rachel] prelevel Level 11 | Send 9 clients to Nirvana | Earn 3000 Karma" in text,
        "the pre-level goals were not Tokyo level 1")
PLAY = ("[rachel] play location01 level00 day=130 clients=12 stations=R3@2,R6@5 "
        "scene=scenes/locations/location01/location01.sxm "
        "gui=scenes/locations/location01/location01gui.sxm "
        "zones=configs/zone01.zxm")
require(PLAY in text, "Tokyo level 1 did not load its scene, GUI, zone and start stations")
require("location00.sxm" not in text and "location00gui.sxm" not in text and "zone00.zxm" not in text,
        "Bamboo scene or zone was loaded")
require("[rachel] station R3 at 508,127" in text, "R3 was not on platform 2")
require("[rachel] station R6 at 508,247" in text, "R6 was not on platform 5")
require("[rachel] client 0 at 379,177" in text, "client 0 was not on the Tokyo waiting spot")
require(text.count("[rachel] clock started") == 2, "the clock should start on play and on retry")
require(text.count("[rachel] fail clients nirvana=0/9 karma=-10/3000") == 1, "the empty day did not fail once")
require(text.count("[rachel] retry") == 1, "retry did not reset")
require("[rachel] build platform cell=0 cost=500" in text, "platform was not built")
require("[rachel] build station E2 cell=0 cost=2900 purse=600" in text, "E2 cost accounting wrong")
require("[rachel] build complete station E2 cell=0" in text, "E2 did not finish building")
require("[rachel] assign client 2 -> E2 service=22s" in text, "Energy client was not seated on built E2")
require("[rachel] music tokyo_environment" in text, "the Tokyo bed was not started")
require("[audio] music file cadi/audio/TokyoRain.ogg loop fade 0/0" in text, "TokyoRain.ogg was not the bed")
require("bamboo_environment" not in text and "BambooIsland.ogg" not in text, "Bamboo music played in Tokyo")
require("[rachel] music_range percent=0 band=0 tokyo_mode_1" in text, "tokyo_mode_1 was not posted")
require("[rachel] nirvana_room file=configs/nirvana_rooms/location01level00.xml seats=15" in text,
        "Tokyo's nirvana room was not loaded")
require("screen CanlMapScreen" in text, "did not return to the map")
for name in ("play.png", "fail.png", "win.png", "map.png"):
    require((out / name).is_file() and (out / name).stat().st_size > 1000, "missing screenshot " + name)
# Full campaign win under R2 meters is out of this smoke (see ROADMAP R8 / R1 Tokyo blockers).
require("[rachel] win karma=3048" not in text, "unexpected pre-R2 style win without multi-service meters")
print("d5 ok", log)
