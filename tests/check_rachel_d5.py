"""Rachel's Retreat D5. Tokyo Rain level 1 is a full spa day: its own scene, GUI and zone,
a fail, a retry, and a win against that level's goals. Bamboo Island level 10 is seeded won
so the first Tokyo dot is open. The unassisted Bamboo level 1 score is not this check.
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

# Map: location01 is at (407, 251); location01level00 is the Bamboo level-1 offset from there.
TOKYO_L1 = (333, 329)
START = (400, 470)
RETRY = (530, 480)
WIN_OK = (380, 437)
# Waiting spots from configs/zone01.zxm. Client i uses point i.
WAIT = {
    0: (379, 177), 1: (408, 189), 2: (435, 205), 3: (490, 240),
    4: (518, 256), 5: (543, 272), 6: (350, 304), 7: (376, 295),
    8: (401, 277), 9: (423, 297),
}
# Platform centers from location01.sxm. R6's center (508, 247) is inside client 4's waiting
# spot (518, 256): a click there selects the client again. 30px above the platform is still
# inside the station radius and outside every waiting spot.
R3 = (508, 127)
R6 = (508, 217)
E2 = (28, 127)
STATION = {"R3": R3, "R6": R6, "E2": E2}
# Delays are milliseconds from the previous click, from the retry (the clock is 0 again).
# Ten seats finish at 3048 karma / 10 nirvana. The 9-client goal is met on the last seat,
# whose award also clears 3000. The day is 130s, so the last service ends at 127s.
SEATS = [
    (4000, 0, "R3"),
    (2000, 1, "R6"),
    (15000, 2, "E2"),
    (10000, 3, "R3"),
    (5000, 4, "R6"),
    (8000, 5, "E2"),
    (47000, 6, "R3"),
    (5000, 7, "E2"),
    (2000, 8, "R6"),
    (15000, 9, "R6"),
]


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
    # Nobody is seated. The 130s day ends short of 9 clients.
    "wait 131000", "expect-window file_dialog 8000", "screenshot fail.png",
    click(RETRY),
]
for delay, client, station in SEATS:
    steps += ["wait %d" % delay, click(WAIT[client]), click(STATION[station])]
steps += [
    "wait 17000", "expect-window result_level 8000", "screenshot win.png",
    click(WIN_OK), "wait 800", "screenshot map.png",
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
    saved = Path(profile) / "profiles" / "Avery" / "prefs.txt"
    if saved.is_file():
        (out / "win-prefs.txt").write_text(saved.read_text(encoding="utf-8"), encoding="utf-8")


def require(ok, message):
    if not ok:
        raise SystemExit(message + " (see %s)" % log)


for bad in ("[lua-error]", "[native-error]", "[engine-error]", "Main died", "[unimplemented",
            "is made late", "is not in the assets", "#####",
            "[audio] unknown event", "[audio] rejected", "[audio] missing file",
            "level did not start", "has no platform", "needs a client", "mismatch ", "busy "):
    require(bad not in text, bad)

require(text.count("[rachel] handoff location01 level00") == 1, "Tokyo did not hand off once")
require("[rachel] OnLevelDown location01level00 (Tokyo Rain)" in text, "Tokyo Rain was not selected")
require("[rachel] prelevel Level 11 | Send 9 clients to Nirvana | Earn 3000 Karma" in text,
        "the pre-level goals were not Tokyo level 1")
PLAY = ("[rachel] play location01 level00 day=130 clients=12 stations=R3@2,R6@5,E2@0 "
        "scene=scenes/locations/location01/location01.sxm "
        "gui=scenes/locations/location01/location01gui.sxm "
        "zones=configs/zone01.zxm")
require(PLAY in text, "Tokyo level 1 did not load its scene, GUI, zone and stations")
require("location00.sxm" not in text and "location00gui.sxm" not in text and "zone00.zxm" not in text,
        "Bamboo scene or zone was loaded")
require("[rachel] station R3 at 508,127" in text, "R3 was not on platform 2")
require("[rachel] station R6 at 508,247" in text, "R6 was not on platform 5")
require("[rachel] station E2 at 28,127" in text, "E2 was not on platform 0")
require("[rachel] client 0 at 379,177" in text, "client 0 was not on the Tokyo waiting spot")
require("[rachel] client 4 at 518,256" in text, "client 4 was not on the spot that overlaps R6")
require(text.count("[rachel] clock started") == 2, "the clock should start on play and on retry")
require(text.count("[rachel] fail clients nirvana=0/9 karma=-10/3000") == 1, "the empty day did not fail once")
require(text.count("[rachel] result scripts/fail_level_dialog.lua") == 1, "the fail dialog was not opened")
require(text.count("[rachel] retry") == 1, "retry did not reset")
require("[rachel] music tokyo_environment" in text, "the Tokyo bed was not started")
require("[audio] music file cadi/audio/TokyoRain.ogg loop fade 0/0" in text, "TokyoRain.ogg was not the bed")
require("bamboo_environment" not in text and "BambooIsland.ogg" not in text, "Bamboo music played in Tokyo")
require("[rachel] music_range percent=0 band=0 tokyo_mode_1" in text, "tokyo_mode_1 was not posted")
require("[rachel] music_range percent=33 band=1 tokyo_mode_2" in text, "tokyo_mode_2 was not posted")
require("[rachel] music_range percent=55 band=2 tokyo_mode_3" in text, "tokyo_mode_3 was not posted")
require("[audio] tokyo_mode_3 alias tokyo_mode_2 (missing from CAD)" in text,
        "the missing Tokyo mode 3 was not aliased")
require("[rachel] nirvana_room file=configs/nirvana_rooms/location01level00.xml seats=15" in text,
        "Tokyo's nirvana room was not loaded")
require("[rachel] nirvana_room step=4/7 seats=2/15 vector=1,4,7" in text, "the room did not step to 4")
require("[audio] nirvana_mode_4 -> music nirvana_mode_4" in text, "the room did not play mode 4")
require("[audio] nirvana_mode_7 -> music nirvana_mode_7" in text, "the room did not play mode 7")

# Awards are intake_manna * client_time: R3 22*24, R6 14*12, E2 22*12. Finish order, not seat order.
for line in (
    "[rachel] assign client 0 -> R3 service=22s",
    "[rachel] assign client 1 -> R6 service=14s",
    "[rachel] assign client 2 -> E2 service=22s",
    "[rachel] assign client 4 -> R6 service=14s",
    "[rachel] assign client 6 -> R3 service=22s",
    "[rachel] assign client 9 -> R6 service=14s",
    "[rachel] depart client 1 station R6 karma +168 = 168 nirvana 1/9",
    "[rachel] depart client 0 station R3 karma +528 = 696 nirvana 2/9",
    "[rachel] depart client 2 station E2 karma +264 = 960 nirvana 3/9",
    "[rachel] depart client 9 station R6 karma +168 = 3048 nirvana 10/9",
):
    require(line in text, "missing " + line)

win_at = text.find("[rachel] win karma=3048/3000 nirvana=10/9")
require(win_at > 0, "Tokyo did not win 3048/3000 and 10/9")
require(text.find("[rachel] fail clients") < win_at, "the fail was not before the win")
require(text.count("[rachel] win karma=") == 1, "the day won more than once")
require(text.count("[rachel] result scripts/result_level_dialog.lua") == 1, "the win dialog was not opened")
require("[rachel] hiscore offline 3048 location01level00" in text, "the hiscore row was not Tokyo")
require("guru award location01level00" not in text, "10 clients and 3048 karma drew a crown")
require("[rachel] saved location01level00" in text, "the win was not saved")
require("location01level00\t1" in (out / "win-prefs.txt").read_text(encoding="utf-8").splitlines(),
        "prefs did not record the Tokyo win")

stopped = text.rfind("[rachel] level stopped")
require(stopped > win_at, "returning to the map did not stop the level")
after_win = text[win_at:stopped]
require("[audio] stop_music -> stop music" in after_win, "map return did not stop music")
tail = text[stopped:]
require("arrive client" not in tail and "[rachel] hud " not in tail and "clock started" not in tail,
        "the level kept updating after the map")
require("screen CanlMapScreen" in tail, "the win did not return to the map")
require("location01level01" in tail, "winning Tokyo level 1 did not open level 2")
require("locked location02" in tail, "the next retreat opened")
require("location02level00" not in tail, "New Age opened after one Tokyo win")
for name in ("play.png", "fail.png", "win.png", "map.png"):
    require((out / name).is_file() and (out / name).stat().st_size > 1000, "missing screenshot " + name)
print("d5 ok", log)
