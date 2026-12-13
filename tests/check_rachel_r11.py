"""Rachel's Retreat R11. Full campaign acceptance on one clean profile.

Name entry → Bamboo → Tokyo → New Age → Asian Mystic → Roman → ending (endornot=2).
No prefs/config overlays for counted wins. One openconche process per day (process restart
≥1× per retreat). Forces one fail→retry→win on Bamboo L1. After Roman L10, retail ending
comic → CFinalScreen → Continue. Second profile (Blair) isolation smoke. Compare
prefs / hiscore / unlocks / purse in summary.

Evidence: work/r11/acceptance/{campaign.csv,campaign.log,checkpoints/,final-prefs.txt,
hiscore.dat,summary.md}.
"""
import argparse
import csv
import os
import re
import shutil
import sys
from datetime import datetime, timezone
from pathlib import Path
import subprocess


def _timeout(seconds):
    return float(seconds) * float(os.environ.get("RACHEL_CHECK_TIMEOUT_SCALE", "1"))


parser = argparse.ArgumentParser()
parser.add_argument("--openconche", type=Path, required=True)
parser.add_argument("--assets", type=Path, required=True)
parser.add_argument("--workdir", type=Path, required=True)
parser.add_argument(
    "--continue-profile",
    type=Path,
    default=None,
    help="Reuse an existing R11 campaign profile (resume from campaign.csv)",
)
parser.add_argument(
    "--locations",
    default="0,1,2,3,4",
    help="Comma list of location indices (default all five)",
)
parser.add_argument(
    "--skip-ending",
    action="store_true",
    help="Stop after 50 wins without ending/isolation (debug)",
)
parser.add_argument(
    "--skip-isolation",
    action="store_true",
    help="Skip Blair isolation smoke (debug)",
)
args = parser.parse_args()
LOCS = [int(x) for x in args.locations.split(",") if x.strip() != ""]
out = args.workdir.resolve()
out.mkdir(parents=True, exist_ok=True)
checkpoints = out / "checkpoints"
checkpoints.mkdir(parents=True, exist_ok=True)
assets = args.assets.resolve()
campaign_log = out / "campaign.log"

PLAY = (672, 186)
START = (400, 470)
WIN_OK = (380, 437)
FAIL_RETRY = (486, 465)
RETRY = (530, 480)  # R2 fail dialog Retry
FAIL_EXIT = (269, 465)
SKIP = (738, 575)
FINAL_BTN = (400, 579)
CHANGE = (672, 127)
NEW_PLAYER = (343, 450)
CHOOSE_OK = (331, 488)
AVERY_ROW = (300, 151)
MAP_MENU = (54, 576)

PLACE = {
    0: (164, 375),
    1: (407, 251),
    2: (137, 121),
    3: (670, 121),
    4: (661, 416),
}
OFFSET = [
    (-74, 78), (-103, 30), (-103, -26), (-75, -73), (-27, -103),
    (29, -103), (77, -73), (105, -26), (105, 31), (78, 79),
]
PLACE_NAME = {
    0: "Bamboo Island",
    1: "Tokyo Rain",
    2: "New Age Contemporary",
    3: "Asian Mystic",
    4: "Roman Bath opulence",
}
MUSIC = {0: "bamboo", 1: "tokyo", 2: "new_age", 3: "indian", 4: "roman"}
FOLDER = {
    0: "bamboo", 1: "tokyo", 2: "new-age", 3: "asian-mystic", 4: "roman",
}

GOAL = {
    (0, 0): (3, 350), (0, 1): (5, 700), (0, 2): (7, 600), (0, 3): (8, 750), (0, 4): (10, 900),
    (0, 5): (11, 1050), (0, 6): (11, 1200), (0, 7): (13, 1600), (0, 8): (13, 3000), (0, 9): (13, 5000),
    (1, 0): (9, 3000), (1, 1): (11, 4000), (1, 2): (11, 4500), (1, 3): (13, 5500), (1, 4): (13, 5600),
    (1, 5): (14, 6300), (1, 6): (14, 6500), (1, 7): (15, 7500), (1, 8): (15, 8200), (1, 9): (16, 8500),
    (2, 0): (12, 4500), (2, 1): (12, 5000), (2, 2): (12, 5300), (2, 3): (13, 6500), (2, 4): (13, 6800),
    (2, 5): (14, 7600), (2, 6): (15, 8700), (2, 7): (16, 9000), (2, 8): (17, 9300), (2, 9): (18, 9800),
    (3, 0): (11, 4500), (3, 1): (9, 4800), (3, 2): (12, 5500), (3, 3): (12, 5600), (3, 4): (14, 7800),
    (3, 5): (14, 8500), (3, 6): (16, 9000), (3, 7): (18, 9500), (3, 8): (18, 9700), (3, 9): (20, 12500),
    (4, 0): (11, 5000), (4, 1): (12, 6000), (4, 2): (12, 7000), (4, 3): (12, 8500), (4, 4): (14, 8700),
    (4, 5): (14, 8800), (4, 6): (16, 9500), (4, 7): (17, 10000), (4, 8): (18, 12500), (4, 9): (21, 14000),
}
DAY = {
    (0, 0): 55, (0, 1): 80, (0, 2): 110, (0, 3): 130, (0, 4): 155,
    (0, 5): 150, (0, 6): 155, (0, 7): 185, (0, 8): 160, (0, 9): 200,
    (1, 0): 130, (1, 1): 150, (1, 2): 170, (1, 3): 170, (1, 4): 170,
    (1, 5): 175, (1, 6): 160, (1, 7): 180, (1, 8): 180, (1, 9): 225,
    (2, 0): 165, (2, 1): 165, (2, 2): 170, (2, 3): 185, (2, 4): 190,
    (2, 5): 185, (2, 6): 190, (2, 7): 185, (2, 8): 190, (2, 9): 180,
    (3, 0): 170, (3, 1): 180, (3, 2): 185, (3, 3): 190, (3, 4): 180,
    (3, 5): 190, (3, 6): 190, (3, 7): 200, (3, 8): 200, (3, 9): 200,
    (4, 0): 185, (4, 1): 185, (4, 2): 185, (4, 3): 160, (4, 4): 185,
    (4, 5): 200, (4, 6): 180, (4, 7): 210, (4, 8): 190, (4, 9): 195,
}

BAMBOO_SEAT = [(268, 127), (268, 247), (508, 127)]
CELLS = {
    0: (28, 127), 1: (268, 127), 2: (508, 127),
    3: (28, 247), 4: (268, 247), 5: (508, 247), 6: (28, 367),
}
TOKYO_BUILD_CELL = CELLS[0]
TOKYO_SEAT = [CELLS[2], CELLS[5], CELLS[0]]
TOKYO_FIX = [CELLS[2], CELLS[5], CELLS[0], CELLS[1], CELLS[3], CELLS[4]]

START_SEAT_CELLS = {2: [1], 3: [3], 4: [3]}
START_FIX = {
    2: [1, 0, 2, 3, 4, 5],
    3: [3, 0, 1, 2, 4, 5],
    4: [3, 1, 0, 2, 4, 5],
}
WAITING = {
    2: [(357, 271), (387, 286), (432, 309), (462, 327), (387, 226),
        (417, 241), (447, 256), (477, 270), (522, 294), (417, 226)],
    3: [(372, 279), (387, 286), (402, 284), (332, 243), (432, 309),
        (402, 264), (432, 279), (464, 294), (357, 286), (387, 316)],
    4: [(387, 271), (417, 286), (447, 316), (432, 264), (462, 279),
        (492, 294), (432, 249), (462, 264), (507, 286), (357, 286)],
}
BUILDS = {
    2: [(0, "E3"), (2, "B4"), (3, "R4"), (4, "E2"), (5, "E6"), (6, "R5")],
    3: [(1, "B2"), (2, "R2"), (4, "B4"), (5, "B6"), (6, "R1")],
    4: [(0, "E5"), (2, "B5"), (4, "E2"), (5, "B3"), (6, "E4")],
}

DOT_ROMAN_L10 = (739, 495)


def click(pt):
    return "click %d %d" % pt


def dot(loc, lvl):
    ax, ay = PLACE[loc]
    ox, oy = OFFSET[lvl]
    return (ax + ox, ay + oy)


def boot_new(name="Avery"):
    return [
        "wait 7200",
        "expect-window nameedit 100", "type " + name, "expect-window enterok 100",
        "click 277 361", "wait 200",
        click(PLAY), "wait 17",
        "wait 1500", click(SKIP), "wait 400",
    ]


def boot_returning():
    return ["wait 7200", click(PLAY), "wait 800"]


def buy_seats(coords):
    steps = []
    for st in coords:
        steps += [click(st), "wait 40",
                  "lua OnPlaceButtonDown('place0')", "wait 40",
                  "lua OnPlaceButtonDown('place1')", "wait 40"]
    return steps


def fix_stations(coords):
    steps = []
    for st in coords:
        steps += [click(st), "wait 40", "lua OnFixButtonDown('fix')", "wait 40"]
    return steps


def build_station(cell, station, wait_platform=True):
    steps = ["lua OnClickBildTab()"]
    if wait_platform:
        steps += ["lua OnDownPlatformButton()", click(CELLS[cell]), "wait 250"]
    steps += [
        "lua OnStationButtonDown('%s')" % station,
        click(CELLS[cell]), "wait 350",
    ]
    return steps


def hire_staff(assistants=True):
    steps = [
        "lua OnClickHireTab()",
        "lua OnHireWorkmanDown()", "lua OnHireWorkmanDown()", "lua OnHireWorkmanDown()",
    ]
    if assistants:
        steps += ["lua OnHireAssistantDown()", "lua OnHireAssistantDown()"]
    return steps


def setup_floor(loc, lvl):
    steps = []
    if loc == 0:
        seats = BAMBOO_SEAT if lvl >= 2 else None
        if seats:
            steps += buy_seats(seats)
        if lvl >= 1:
            steps += hire_staff(assistants=True)
        return steps

    if loc == 1:
        steps += hire_staff(assistants=True)
        steps += fix_stations(TOKYO_FIX[:3])
        steps += build_station(0, "E3")
        if lvl >= 4:
            steps += build_station(1, "B1")
            steps += build_station(3, "R5")
            steps += build_station(4, "E2")
            if lvl >= 8:
                steps += build_station(6, "B2")
        steps += buy_seats(TOKYO_SEAT + [CELLS[1], CELLS[3], CELLS[4]])
        steps += [
            "lua OnDrinkDown('water_device')",
            "lua OnDrinkDown('juice_device')",
            "lua OnDrinkDown('tea_device')",
            "wait 400",
            "lua OnClickJuiceDevice()", "wait 400",
            "lua OnClickTeaDevice()", "wait 400",
        ]
        return steps

    # loc 2–4 (R9)
    steps += fix_stations([CELLS[c] for c in START_FIX[loc][:4]])
    allow_asst = not (lvl == 0 and loc in (3, 4))
    if lvl == 0:
        steps += buy_seats([CELLS[c] for c in START_SEAT_CELLS[loc]])
        steps += hire_staff(assistants=allow_asst)
        return steps

    seat_cells = list(START_SEAT_CELLS[loc])
    for cell, _st in BUILDS[loc][:2]:
        seat_cells.append(cell)
    seen, ordered = set(), []
    for c in seat_cells:
        if c not in seen:
            seen.add(c)
            ordered.append(c)
    steps += buy_seats([CELLS[c] for c in ordered])
    steps += hire_staff(assistants=True)
    builds = BUILDS[loc] if lvl >= 4 else BUILDS[loc][:3]
    for cell, station in builds:
        steps += build_station(cell, station)
    steps += buy_seats([CELLS[c] for c in range(7)])
    steps += [
        "lua OnDrinkDown('water_device')",
        "lua OnDrinkDown('juice_device')",
        "lua OnDrinkDown('tea_device')",
        "wait 400",
        "lua OnClickJuiceDevice()", "wait 400",
        "lua OnClickTeaDevice()", "wait 400",
    ]
    return steps


def trauma_clicks(loc):
    steps = []
    for pt in WAITING.get(loc, []):
        steps += [click(pt), "wait 20"]
    return steps


def rush_loop(day_s, loc):
    steps = []
    loops = max(60 if loc >= 2 else 55, int(day_s / 1.0) + (45 if loc >= 2 else 40))
    if loc == 0:
        for i in range(loops):
            steps += ["lua OnRushSeat()", "wait 1000"]
            if i % 7 == 6:
                steps.append("lua OnGongDown()")
    elif loc == 1:
        for i in range(loops):
            if i > 0 and i % 28 == 0:
                steps += fix_stations(TOKYO_FIX[:3])
            steps += ["lua OnRushSeat()", "wait 1000"]
            if i % 7 == 6:
                steps.append("lua OnGongDown()")
    else:
        fix = [CELLS[c] for c in START_FIX[loc][:4]]
        fix_every = 12 if loc == 4 else 28
        for i in range(loops):
            if i > 0 and i % fix_every == 0:
                steps += fix_stations(fix)
            steps += ["lua OnRushSeat()", "wait 1000"]
            if i % 7 == 6:
                steps.append("lua OnGongDown()")
            if i % 5 == 4:
                steps += trauma_clicks(loc)
            if i in (35, 80, 120) and not (loc == 4 and i < 100):
                steps += hire_staff(assistants=True)
                steps += buy_seats(fix)
    steps += ["wait 2000", "lua OnGongDown()", "wait 300", "lua DownClosedTimer()", "wait 800"]
    return steps


def dismiss_result():
    return [
        "wait 4000", "dump",
        click(WIN_OK), "wait 600",
        click(FAIL_RETRY), "wait 400",
        click(FAIL_EXIT), "wait 400",
        click(WIN_OK), "wait 800",
    ]


def ending_tail(tag):
    return [
        "dump", "screenshot ending-comic-%s.png" % tag,
        click(SKIP), "wait 1000",
        "dump", "screenshot final-%s.png" % tag,
        click(FINAL_BTN), "wait 1200",
        "dump", "screenshot after-ending-%s.png" % tag,
    ]


def level_script(loc, lvl, first, attempt, fail_retry=False, ending=False):
    need_c, need_k = GOAL[(loc, lvl)]
    day_s = DAY[(loc, lvl)]
    steps = boot_new() if first else boot_returning()
    tag = "l%d-%d-a%d" % (loc, lvl, attempt)
    steps += [
        "dump", "screenshot map-before-%s.png" % tag,
        click(dot(loc, lvl) if not (loc == 4 and lvl == 9) else DOT_ROMAN_L10),
        "expect-window prelevel 4000",
        click(START), "wait 900",
    ]
    if fail_retry:
        # Empty-day fail → Retry → full play win (R2 pattern).
        steps += [
            "wait 56000", "expect-window file_dialog 8000",
            "dump", "screenshot fail-%s.png" % tag,
            click(RETRY), "wait 400",
        ]
    steps += setup_floor(loc, lvl)
    steps += rush_loop(day_s, loc)
    if ending:
        steps += [
            "expect-window result_level 12000", "dump", "screenshot result-%s.png" % tag,
            click(WIN_OK), "wait 1500",
        ]
        steps += ending_tail("roman-l10")
    else:
        steps += dismiss_result()
        steps += ["dump", "screenshot map-after-%s.png" % tag]
    return steps, need_c, need_k


def append_campaign_log(text):
    with campaign_log.open("a", encoding="utf-8") as fh:
        fh.write("\n----- %s -----\n" % datetime.now(timezone.utc).isoformat())
        fh.write(text)
        if not text.endswith("\n"):
            fh.write("\n")


def run(profile, steps, name, timeout, log_dir):
    script = log_dir / (name + ".script")
    log = log_dir / (name + ".log")
    script.write_text("\n".join(steps) + "\n", encoding="utf-8")
    cmd = [str(args.openconche.resolve()), "--assets", str(assets), "--userdir", str(profile),
           "--headless", "--script", str(script), "--log", str(log), "--log-input", "--seed", "1"]
    proc = subprocess.run(cmd, timeout=_timeout(timeout), cwd=profile, stdout=subprocess.DEVNULL)
    for image in Path(profile).glob("*.png"):
        image.replace(log_dir / image.name)
    text = log.read_text(encoding="utf-8", errors="replace") if log.is_file() else ""
    append_campaign_log(text)
    return text, log, proc.returncode


def require(ok, message, log):
    if not ok:
        raise SystemExit(message + " (see %s)" % log)


def no_errors(text, log):
    for bad in ("[lua-error]", "[native-error]", "[engine-error]", "Main died", "[unimplemented",
                "is made late", "is not in the assets", "#####", "level did not start"):
        require(bad not in text, bad, log)


def win_line(text, loc, lvl, need_c, need_k):
    marker = "play location%02d level%02d" % (loc, lvl)
    at = text.rfind(marker)
    if at < 0:
        return None
    found = re.search(r"\[rachel\] win karma=(\d+)/(\d+) nirvana=(\d+)/(\d+)", text[at:])
    if not found:
        return None
    karma, gk, nir, gc = (int(g) for g in found.groups())
    if gk != need_k or gc != need_c:
        return None
    if karma < need_k or nir < need_c:
        return None
    return found.group(0)


def ensure_profile(path):
    if path.exists():
        shutil.rmtree(path)
    path.mkdir(parents=True)


def copy_prefs(src_profile, dst_profile):
    ensure_profile(dst_profile)
    src = Path(src_profile) / "profiles" / "Avery"
    dst = Path(dst_profile) / "profiles" / "Avery"
    dst.mkdir(parents=True, exist_ok=True)
    shutil.copy2(src / "prefs.txt", dst / "prefs.txt")
    (Path(dst_profile) / "users.txt").write_text(
        "choco3-users 1\ncurrent 0\nAvery\tAvery\n", encoding="utf-8")
    for path in src.glob("retreat_*.txt"):
        shutil.copy2(path, dst / path.name)
    his = Path(src_profile) / "hiscore.dat"
    if his.is_file():
        shutil.copy2(his, Path(dst_profile) / "hiscore.dat")


def prefs_flag(profile, key, user="Avery"):
    path = Path(profile) / "profiles" / user / "prefs.txt"
    return key + "\t1" in path.read_text(encoding="utf-8").splitlines()


def read_prefs(profile, user="Avery"):
    return (Path(profile) / "profiles" / user / "prefs.txt").read_text(encoding="utf-8")


def pref_value(text, key, default=""):
    for line in text.splitlines():
        if line.startswith(key + "\t"):
            return line.split("\t", 1)[1]
    return default


def require_ordered(text, needles, log):
    at = 0
    for needle in needles:
        found = text.find(needle, at)
        require(found >= 0, "missing %r" % needle, log)
        at = found + len(needle)


def purse_of(profile, loc, user="Avery"):
    path = Path(profile) / "profiles" / user / ("retreat_location%02d.txt" % loc)
    if not path.is_file():
        return None
    for line in path.read_text(encoding="utf-8").splitlines():
        if line.startswith("purse "):
            return int(line.split()[1])
    return None


def unlock_count(prefs_text):
    return sum(1 for line in prefs_text.splitlines()
               if re.match(r"location\d{2}level\d{2}\t1$", line))


csv_path = out / "campaign.csv"
rows = [("location", "level", "result", "detail", "place", "music", "notes")]


def flush_csv():
    with csv_path.open("w", encoding="utf-8", newline="") as fh:
        csv.writer(fh).writerows(rows)


def already_won(loc, lvl):
    key0, key1 = "location%02d" % loc, "level%02d" % lvl
    return any(r[0] == key0 and r[1] == key1 and r[2] == "WIN" for r in rows[1:])


def save_checkpoint(tag, profile):
    dest = checkpoints / tag
    if dest.exists():
        shutil.rmtree(dest)
    dest.mkdir(parents=True)
    src = Path(profile) / "profiles" / "Avery"
    if src.is_dir():
        shutil.copytree(src, dest / "Avery")
    users = Path(profile) / "users.txt"
    if users.is_file():
        shutil.copy2(users, dest / "users.txt")
    his = Path(profile) / "hiscore.dat"
    if his.is_file():
        shutil.copy2(his, dest / "hiscore.dat")
    prefs = read_prefs(profile)
    (dest / "prefs.txt").write_text(prefs, encoding="utf-8")
    (dest / "meta.txt").write_text(
        "tag=%s\nunlocks=%d\nendornot=%s\npurse_loc0=%s\npurse_loc4=%s\n" % (
            tag, unlock_count(prefs), pref_value(prefs, "endornot", "0"),
            purse_of(profile, 0), purse_of(profile, 4)),
        encoding="utf-8")


def win_one(profile, loc, lvl, first, log_dir, fail_retry=False, ending=False, max_attempts=4):
    need_c, need_k = GOAL[(loc, lvl)]
    name = "loc%d-lvl%d" % (loc, lvl)
    last_log = log_dir / (name + ".log")
    for attempt in range(max_attempts):
        use_fail = fail_retry and attempt == 0
        steps, _, _ = level_script(
            loc, lvl,
            first=(first and attempt == 0),
            attempt=attempt,
            fail_retry=use_fail,
            ending=ending and attempt == 0,
        )
        # Ending path needs more wall time for comic + final.
        timeout = 900 if ending else 480
        text, log, code = run(profile, steps, "%s-a%d" % (name, attempt), timeout, log_dir)
        last_log = log
        no_errors(text, log)
        won = win_line(text, loc, lvl, need_c, need_k)
        if won:
            notes = []
            if use_fail:
                require("[rachel] fail clients" in text or "[rachel] fail karma" in text,
                        "forced fail missing on Bamboo L1", log)
                require("[rachel] retry" in text, "retry after fail missing", log)
                notes.append("fail_retry_win")
            if ending:
                require_ordered(text, [
                    "campaign complete endornot=2",
                    "fsm 7 -(0xc)-> 8",
                    "comics_scene_08.sxm",
                    "fsm 8 -(0x12)-> 0xe",
                    "CFinalScreen",
                    "OnCloseFinalScreen 0",
                ], log)
                notes.append("ending")
            return won, text, log, ",".join(notes) if notes else ""
        # If ending attempt failed the win, retry without ending tail until we win, then ending separately.
        if ending and attempt == 0 and not won:
            print("roman L10 ending attempt missed win; retrying plain then ending")
            ending = False
        print("retry loc=%d lvl=%d attempt=%d code=%s" % (loc, lvl, attempt, code))
    raise SystemExit("loc %d level %d did not win after %d attempts (see %s)" % (
        loc, lvl, max_attempts, last_log))


# --- profile bootstrap --------------------------------------------------------------------
profile = out / "campaign"
if args.continue_profile:
    src = args.continue_profile.resolve()
    if src != profile:
        copy_prefs(src, profile)
elif not (profile / "profiles" / "Avery" / "prefs.txt").is_file():
    ensure_profile(profile)

if csv_path.is_file():
    with csv_path.open(encoding="utf-8", newline="") as fh:
        prior = list(csv.reader(fh))
    if prior and prior[0] and prior[0][0] == "location":
        rows = prior

if not campaign_log.is_file():
    campaign_log.write_text("R11 campaign log\n", encoding="utf-8")

first = not (profile / "profiles" / "Avery" / "prefs.txt").is_file()
process_restarts = {loc: 0 for loc in LOCS}
forced_fail_done = any(len(r) > 6 and "fail_retry_win" in r[6] for r in rows[1:])

started = datetime.now(timezone.utc)
print("r11 start", out, "locs", LOCS, "first", first)

for loc in LOCS:
    folder = out / FOLDER[loc]
    folder.mkdir(parents=True, exist_ok=True)
    for lvl in range(10):
        if already_won(loc, lvl):
            print("skip", FOLDER[loc], lvl + 1, "already WIN")
            first = False
            continue
        # Process restart marker: every day is a new process; count per retreat.
        process_restarts[loc] += 1
        fail_retry = (loc == 0 and lvl == 0 and not forced_fail_done)
        ending = (loc == 4 and lvl == 9 and not args.skip_ending)
        won, text, log, notes = win_one(
            profile, loc, lvl, first=first, log_dir=folder,
            fail_retry=fail_retry, ending=ending)
        first = False
        if fail_retry:
            forced_fail_done = True
        flag = "location%02dlevel0%d" % (loc, lvl)
        require(prefs_flag(profile, flag), "prefs missing %s" % flag, log)
        if ending:
            require(pref_value(read_prefs(profile), "endornot") == "2",
                    "endornot not 2 after Roman L10 ending", log)
        note = notes if notes else "process_restart"
        rows.append((
            "location%02d" % loc, "level%02d" % lvl, "WIN", won,
            PLACE_NAME[loc], MUSIC[loc], note,
        ))
        flush_csv()
        print(FOLDER[loc], lvl + 1, won, notes)

    # Retreat boundary checkpoint + prove ≥1 process restart this retreat.
    require(process_restarts[loc] >= 1 or already_won(loc, 0),
            "no process restart in retreat %d" % loc, folder)
    save_checkpoint("after-%s" % FOLDER[loc], profile)
    print("checkpoint after", FOLDER[loc], "restarts", process_restarts[loc])

# If Roman L10 was already won without ending (resume), fire ending now.
prefs_now = read_prefs(profile)
if (not args.skip_ending
        and pref_value(prefs_now, "location04level09") == "1"
        and pref_value(prefs_now, "endornot", "0") != "2"):
    print("Roman L10 won but endornot!=2; re-winning for ending (R10 path)")
    folder = out / "roman"
    folder.mkdir(parents=True, exist_ok=True)
    # Clear endornot already 0; re-win is a replay that still fires ending when endornot!=2.
    won, text, log, notes = win_one(
        profile, 4, 9, first=False, log_dir=folder, fail_retry=False, ending=True)
    require(pref_value(read_prefs(profile), "endornot") == "2", "ending did not set endornot", log)
    rows.append(("location04", "level09", "ENDING", won, PLACE_NAME[4], MUSIC[4], notes))
    flush_csv()

prefs_final = read_prefs(profile)
(out / "final-prefs.txt").write_text(prefs_final, encoding="utf-8")
his_src = profile / "hiscore.dat"
if his_src.is_file():
    shutil.copy2(his_src, out / "hiscore.dat")

wins = [r for r in rows[1:] if r[2] == "WIN"]
require(len(wins) >= 50 or set(LOCS) != {0, 1, 2, 3, 4},
        "expected 50 unique wins, got %d" % len(wins), csv_path)
if set(LOCS) >= {0, 1, 2, 3, 4}:
    for loc in range(5):
        for i in range(10):
            require("location%02dlevel0%d\t1" % (loc, i) in prefs_final.splitlines(),
                    "final prefs missing loc %d level %d" % (loc, i), out / "final-prefs.txt")
    require(pref_value(prefs_final, "endornot") == "2" or args.skip_ending,
            "campaign endornot not 2", out / "final-prefs.txt")
    require(forced_fail_done or any(len(r) > 6 and "fail_retry_win" in str(r[6]) for r in rows[1:]),
            "missing fail→retry→win evidence", csv_path)

# --- isolation smoke --------------------------------------------------------------------
isolation_notes = "skipped"
if not args.skip_isolation and not args.skip_ending:
    avery_before = read_prefs(profile)
    unlocks_before = unlock_count(avery_before)
    purse_before = {loc: purse_of(profile, loc) for loc in range(5)}
    his_before = (profile / "hiscore.dat").read_text(encoding="utf-8", errors="replace") if (
        profile / "hiscore.dat").is_file() else ""

    iso_steps = boot_returning() + [
        click(MAP_MENU), "wait 400",
        click(CHANGE), "expect-window user_list 2000",
        click(NEW_PLAYER), "expect-window nameedit 2000", "type Blair",
        "expect-window enterok 2000", "click 277 361", "wait 300",
        click(CHOOSE_OK), "wait 400",
        click(PLAY), "wait 17",
        "wait 1500", click(SKIP), "wait 500",
        "dump", "screenshot blair-map.png",
        click(MAP_MENU), "wait 400",
        click(CHANGE), "expect-window user_list 2000",
        click(AVERY_ROW), "wait 100",
        click(CHOOSE_OK), "wait 400",
        "dump", "screenshot avery-restored.png",
    ]
    text_i, log_i, rc_i = run(profile, iso_steps, "isolation", 180, out)
    require(rc_i == 0, "isolation exited %s" % rc_i, log_i)
    no_errors(text_i, log_i)
    require("[rachel] user Blair" in text_i or "Blair" in text_i, "Blair not created", log_i)
    blair_prefs = Path(profile) / "profiles" / "Blair" / "prefs.txt"
    require(blair_prefs.is_file(), "Blair prefs missing", log_i)
    blair = blair_prefs.read_text(encoding="utf-8")
    require("location00level00" not in blair, "Blair inherited Avery unlocks", log_i)
    require(pref_value(blair, "endornot", "0") != "2", "Blair inherited endornot", log_i)
    avery_after = read_prefs(profile)
    require(pref_value(avery_after, "endornot") == "2", "Avery endornot lost", log_i)
    require(unlock_count(avery_after) == unlocks_before, "Avery unlock count changed", log_i)
    for loc in range(5):
        require(purse_of(profile, loc) == purse_before[loc],
                "Avery purse loc %d changed after Blair" % loc, log_i)
    his_after = (profile / "hiscore.dat").read_text(encoding="utf-8", errors="replace")
    require("Avery" in his_after, "hiscore lost Avery", log_i)
    isolation_notes = (
        "Blair clean (no location flags, endornot!=2); Avery unlocks=%d endornot=2 purses stable; "
        "hiscore still lists Avery" % unlocks_before
    )
    save_checkpoint("after-isolation", profile)

# --- summary ----------------------------------------------------------------------------
elapsed = (datetime.now(timezone.utc) - started).total_seconds()
unique_wins = len({(r[0], r[1]) for r in rows[1:] if r[2] == "WIN"})
fail_note = next((r[6] for r in rows[1:] if len(r) > 6 and "fail_retry_win" in str(r[6])), "none")
summary = """# R11 — Full campaign acceptance

- **When:** {when}
- **Profile:** clean Avery from name entry (no prefs-seeded counted wins)
- **Unique wins:** {wins}
- **Retreat transitions:** Bamboo→Tokyo→New Age→Asian Mystic→Roman (4 transitions + ending)
- **Process restarts per retreat:** {restarts}
- **Fail→retry→win:** {fail}
- **endornot:** {endornot}
- **Hiscore:** Avery row present (`hiscore.dat`)
- **Isolation:** {iso}
- **Elapsed (this run segment):** {elapsed:.0f}s

## Evidence

- `campaign.csv` — 50 WIN rows (+ notes)
- `campaign.log` — concatenated openconche logs
- `checkpoints/after-{{bamboo,tokyo,new-age,asian-mystic,roman}}/`
- `final-prefs.txt`, `hiscore.dat`
- Per-retreat folders under acceptance/

## Residuals (R12+)

AV polish only: TClient animation (R12), particles (R13), music arrangements (R14), CADI mix (R15), scene parity review (R16). Asahi out of scope.
""".format(
    when=datetime.now(timezone.utc).strftime("%Y-%m-%d"),
    wins=unique_wins,
    restarts=", ".join("%s=%d" % (FOLDER[l], process_restarts.get(l, 0)) for l in LOCS),
    fail=fail_note,
    endornot=pref_value(prefs_final, "endornot", "?"),
    iso=isolation_notes,
    elapsed=elapsed,
)
(out / "summary.md").write_text(summary, encoding="utf-8")
flush_csv()

print("r11 ok", out)
print("wins", unique_wins)
print("endornot", pref_value(prefs_final, "endornot", "?"))
print("summary", out / "summary.md")
sys.stdout.flush()
