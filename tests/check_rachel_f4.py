"""Rachel's Retreat F4. Bamboo Island levels past level 1 load and can be won, winning opens
the next dot, and winning level 10 (level09) opens the next retreat.

Three launches. The first plays level00, level01 and level02 for real (no prefs cheat) and wins
each. The second seeds levels 0-8 already won and only checks that level03-level08 start.
The third uses the same seed and plays level09, because a full ten-level day is longer than
this check should sit through. M4's 420/3 score is still the level00 win here.
"""
import argparse
import os
from pathlib import Path
import re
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

# Map dots are location00 at (164, 375) plus each level's own offset. Tokyo's first dot is the
# same offset from location01 at (407, 251). Stations are the scene platforms.
BAMBOO_L1 = (90, 453)
BAMBOO_L2 = (61, 405)   # location00level01
BAMBOO_L3 = (61, 349)   # location00level02
BAMBOO_L10 = (242, 454)  # location00level09
TOKYO_L1 = (333, 329)   # location01level00
START = (400, 470)
WIN_OK = (380, 437)
# Waiting spots from configs/zone00.zxm, client i on point i (later clients share the last).
WAIT = [(382, 230), (410, 244), (437, 260), (332, 243), (310, 256),
        (328, 366), (360, 373), (394, 371), (427, 368), (499, 328)]
R1, R2, R4 = (268, 127), (28, 127), (508, 247)
# Extra platforms level09 asks for: R5 on cell 2, E3 on cell 3, R3 on cell 4.
R5, E3, R3 = (508, 127), (28, 247), (268, 247)
PLAY = (672, 186)


def click(pt):
    return "click %d %d" % pt


def boot_new():
    return [
        "wait 7200",
        "expect-window nameedit 100", "type Avery", "expect-window enterok 100",
        "click 277 361", "wait 200",
        click(PLAY), "wait 17",
        "wait 1500", "click 738 575", "wait 400",
    ]


def boot_returning():
    return ["wait 7200", click(PLAY), "wait 800"]


def seat(delay_ms, client, station):
    # Clients past the last waiting spot share it. A click there selects the highest waiting index.
    return ["wait %d" % delay_ms, click(WAIT[min(client, len(WAIT) - 1)]), click(station)]


def serve_and_win(seats, after_ms, shot):
    steps = []
    for delay, client, station in seats:
        steps += seat(delay, client, station)
    steps += ["wait %d" % after_ms, "expect-window result_level 8000", "dump", "screenshot " + shot,
              click(WIN_OK), "wait 800"]
    return steps


# Level 1, then level 2 (level01), then level 3 (level02). Delays are milliseconds from the
# previous click and land while that client is still waiting and the station is free.
EARLY = boot_new() + [
    click(BAMBOO_L1), "expect-window prelevel 3000",
    click(START),
] + serve_and_win([
    (4000, 0, R4),
    (12000, 1, R2),
    (8000, 2, R4),
], 14000, "l1-win.png") + [
    "dump", "screenshot map-l2.png",
    click(BAMBOO_L2), "expect-window prelevel 3000",
    click(START),
] + serve_and_win([
    (4000, 0, R1),
    (12000, 1, R2),
    (10000, 2, R4),
    (15000, 3, R2),
    (6000, 4, R1),
], 24000, "l2-win.png") + [
    "dump", "screenshot map-l3.png",
    click(BAMBOO_L3), "expect-window prelevel 3000",
    click(START),
] + serve_and_win([
    (4000, 0, R2),
    (6000, 1, R4),
    (6000, 2, R2),
    (6000, 3, R4),
    (30000, 4, R2),
    (6000, 5, R4),
    (20000, 6, R2),
], 14000, "l3-win.png") + [
    "dump", "screenshot map-after-l3.png",
]

# Levels 4-9 (level03-level08) only have to start. Levels 0-8 are seeded won, so every Bamboo
# dot is open. Each one hands off, then the menu button returns to the map for the next.
LOAD_DOTS = [
    (3, (89, 302), 130, 11),
    (4, (137, 272), 155, 12),
    (5, (193, 272), 150, 13),
    (6, (241, 302), 155, 14),
    (7, (269, 349), 185, 15),
    (8, (269, 406), 160, 15),
]
LOADS = boot_returning()
for index, dot, _day, _clients in LOAD_DOTS:
    LOADS += [
        click(dot), "expect-window prelevel 3000",
        click(START), "wait 700", "dump",
        "lua OnMainButtonDown()", "wait 400",
        click(PLAY), "wait 700",
    ]

# Level 10. Levels 0-8 are already won in prefs. Multi-wish meters need seats + staff + rush
# (OnRushSeat) and Nirvana Effect / rachal_speed; day-end flushes the last service.
FINALE = boot_returning() + [
    "dump", "screenshot map-before-l10.png",
    click(BAMBOO_L10), "expect-window prelevel 3000", "dump", "screenshot l10-pre.png",
    click(START), "wait 1000", "dump", "screenshot l10-play.png",
    click(R1), "wait 40", "lua OnPlaceButtonDown('place0')", "wait 40", "lua OnPlaceButtonDown('place1')", "wait 40",
    click(R3), "wait 40", "lua OnPlaceButtonDown('place0')", "wait 40", "lua OnPlaceButtonDown('place1')", "wait 40",
    "lua OnClickHireTab()",
    "lua OnHireWorkmanDown()", "lua OnHireWorkmanDown()", "lua OnHireWorkmanDown()",
]
for _i in range(180):
    FINALE += ["lua OnRushSeat()", "wait 1200"]
    if _i % 8 == 7:
        FINALE.append("lua OnGongDown()")
FINALE += [
    "wait 3000", "lua OnGongDown()", "wait 400", "lua DownClosedTimer()", "wait 500",
    "expect-window result_level 12000", "dump", "screenshot l10-win.png",
    click(WIN_OK), "wait 800",
    "dump", "screenshot map-next.png",
    click(TOKYO_L1), "expect-window prelevel 4000", "dump", "screenshot tokyo.png",
]


def run(profile, steps, name, timeout):
    script = out / (name + ".script")
    log = out / (name + ".log")
    script.write_text("\n".join(steps) + "\n", encoding="utf-8")
    cmd = [str(args.openconche.resolve()), "--assets", str(args.assets.resolve()), "--userdir", profile,
           "--headless", "--script", str(script), "--log", str(log), "--log-input"]
    subprocess.run(cmd, check=True, timeout=_timeout(timeout), cwd=profile, stdout=subprocess.DEVNULL)
    text = log.read_text(encoding="utf-8", errors="replace")
    for image in Path(profile).glob("*.png"):
        image.replace(out / image.name)
    return text, log


def require(ok, message, log):
    if not ok:
        raise SystemExit(message + " (see %s)" % log)


def no_errors(text, log):
    for bad in ("[lua-error]", "[native-error]", "[engine-error]", "Main died", "[unimplemented",
                "is made late", "is not in the assets", "#####", "level did not start", "has no platform",
                "has no free platform"):
        require(bad not in text, bad, log)


def win_after(text, marker, goal_clients, goal_karma):
    at = text.find(marker)
    if at < 0:
        return None
    found = re.search(r"\[rachel\] win karma=(\d+)/(\d+) nirvana=(\d+)/(\d+)", text[at:])
    if not found:
        return None
    karma, need_k, nirvana, need_c = (int(g) for g in found.groups())
    if need_c != goal_clients or need_k != goal_karma:
        return None
    if nirvana < goal_clients or karma < goal_karma:
        return None
    return found.group(0)


def levels_open_after(text, marker):
    at = text.find(marker)
    if at < 0:
        return ""
    found = re.search(r"\[rachel\] levels open ([^\n]+)", text[at:])
    return found.group(1) if found else ""


START_STATIONS = "stations=R2@0,R4@5,R1@1"
# R8: family auto-pick prefers karma/second (E3 @10s) over raw award (E2 @22s).
L10_STATIONS = START_STATIONS + ",R5@2,E3@3,R3@4"

with tempfile.TemporaryDirectory(dir=out) as profile:
    text, log = run(profile, EARLY, "early", 420)
    no_errors(text, log)
    require(text.count("[rachel] handoff location00 level00") == 1, "level 1 did not hand off once", log)
    require(text.count("[rachel] handoff location00 level01") == 1, "level 2 did not hand off once", log)
    require(text.count("[rachel] handoff location00 level02") == 1, "level 3 did not hand off once", log)
    require("[rachel] play location00 level00 day=55 clients=4 " + START_STATIONS in text,
            "level 1 was not the Bamboo start", log)
    require("zones=configs/zone00.zxm" in text, "Bamboo zone was not loaded", log)
    require("[rachel] depart client 2 station R4 karma +120 = 420 nirvana 3/3" in text,
            "level 1 did not stay at 420/3", log)
    require(win_after(text, "play location00 level00", 3, 350), "level 1 did not win 420-style", log)
    require("[rachel] play location00 level01 day=80 clients=8 " + START_STATIONS in text,
            "level 2 did not load its own day and clients", log)
    require("[rachel] play location00 level02 day=110 clients=9 " + START_STATIONS in text,
            "level 3 did not load its own day and clients", log)
    require(win_after(text, "play location00 level01", 5, 700), "level 2 did not win", log)
    require(win_after(text, "play location00 level02", 7, 600), "level 3 did not win", log)
    after_l1 = levels_open_after(text, "saved location00level00")
    require("location00level01" in after_l1.split(), "winning level 1 did not open level 2", log)
    require("location00level02" not in after_l1.split(), "level 3 opened before level 2 was won", log)
    after_l2 = levels_open_after(text, "saved location00level01")
    require("location00level02" in after_l2.split(), "winning level 2 did not open level 3", log)
    after_l3 = levels_open_after(text, "saved location00level02")
    require("location00level03" in after_l3.split(), "winning level 3 did not open level 4", log)
    require("location01level00" not in after_l3.split(), "Tokyo opened before Bamboo level 10", log)
    map_after = text[text.rfind("[rachel] saved location00level02"):]
    require("locked location01" in map_after, "Tokyo was not locked after three Bamboo wins", log)
    prefs = (Path(profile) / "profiles" / "Avery" / "prefs.txt").read_text(encoding="utf-8")
    (out / "early-prefs.txt").write_text(prefs, encoding="utf-8")
    for flag in ("location00level00\t1", "location00level01\t1", "location00level02\t1"):
        require(flag in prefs.splitlines(), "prefs missing " + flag, log)
    require("location00level03\t1" not in prefs.splitlines(), "level 4 was saved without a win", log)
    for name in ("l1-win.png", "l2-win.png", "l3-win.png", "map-after-l3.png"):
        require((out / name).is_file() and (out / name).stat().st_size > 1000, "missing screenshot " + name, log)

def seed_through_level8(profile, copy_name):
    root = Path(profile)
    (root / "users.txt").write_text("choco3-users 1\ncurrent 0\nAvery\tAvery\n", encoding="utf-8")
    lines = ["_is_played\t1", "location00_is_played\t1", "endornot\t0",
             "last_location\t0", "last_level\t8", "last_score\t420"]
    for i in range(9):
        lines.append("location00level0%d\t1" % i)
    prefs_path = root / "profiles" / "Avery" / "prefs.txt"
    prefs_path.parent.mkdir(parents=True)
    prefs_path.write_text("\n".join(lines) + "\n", encoding="utf-8")
    if copy_name:
        (out / copy_name).write_text(prefs_path.read_text(encoding="utf-8"), encoding="utf-8")


with tempfile.TemporaryDirectory(dir=out) as profile:
    seed_through_level8(profile, None)
    text, log = run(profile, LOADS, "loads", 180)
    no_errors(text, log)
    require("locked location01" in text, "Tokyo was not locked while level 10 was still unwon", log)
    for index, _dot, day, clients in LOAD_DOTS:
        level = "level0%d" % index
        require(text.count("[rachel] handoff location00 " + level) == 1, level + " did not hand off once", log)
        require("[rachel] play location00 %s day=%d clients=%d " % (level, day, clients) in text,
                level + " did not load its day and clients", log)
        require("zones=configs/zone00.zxm" in text, level + " did not name the Bamboo zone", log)

with tempfile.TemporaryDirectory(dir=out) as profile:
    seed_through_level8(profile, "seed-prefs.txt")
    text, log = run(profile, FINALE, "finale", 360)
    no_errors(text, log)
    require("entername" not in text, "the seeded profile was asked for a name", log)
    require("fsm 9 -(5)-> 6" in text, "the seeded profile did not skip the intro", log)
    require(text.count("[rachel] handoff location00 level09") == 1, "level 10 did not hand off once", log)
    require("[rachel] play location00 level09 day=200 clients=15 " + L10_STATIONS in text,
            "level 10 did not load its clients and stations", log)
    require("scene=scenes/locations/location00/location00.sxm" in text, "level 10 scene was not named", log)
    require("zones=configs/zone00.zxm" in text, "level 10 zone was not named", log)
    require("[rachel] staff task seat" in text or "[rachel] assign client" in text,
            "workers did not seat clients", log)
    require("station E3" in text or "-> E3" in text, "Energy family auto-station was not E3", log)
    before = text.split("handoff location00 level09", 1)[0]
    open_before_match = re.search(r"\[rachel\] levels open ([^\n]+)", before)
    open_before = open_before_match.group(1) if open_before_match else ""
    require("location00level09" in open_before.split(), "level 10 was not open after levels 0-8", log)
    require("location01level00" not in open_before.split(), "Tokyo was open before level 10 was won", log)
    require("locked location01" in before, "Tokyo was not locked before level 10", log)
    won = win_after(text, "play location00 level09", 13, 5000)
    require(won, "level 10 did not win", log)
    require("fail karma" not in text and "fail clients" not in text, "level 10 failed", log)
    after = text[text.find("saved location00level09"):]
    open_after = levels_open_after(text, "saved location00level09")
    require("location01level00" in open_after.split(), "winning level 10 did not open Tokyo", log)
    require("locked location01" not in after, "Tokyo stayed locked after level 10", log)
    require("OnLevelDown location01level00 (Tokyo Rain)" in after, "Tokyo's first level did not open", log)
    require("[rachel] locked location01level00" not in after, "Tokyo's first level was rejected", log)
    saved = (Path(profile) / "profiles" / "Avery" / "prefs.txt").read_text(encoding="utf-8")
    (out / "finale-prefs.txt").write_text(saved, encoding="utf-8")
    require("location00level09\t1" in saved.splitlines(), "level 10 was not saved", log)
    for name in ("l10-play.png", "l10-win.png", "map-next.png", "tokyo.png"):
        require((out / name).is_file() and (out / name).stat().st_size > 1000, "missing screenshot " + name, log)

print("f4 ok", out)
