"""Rachel's Retreat R9. Continue from an R8-earned profile (Bamboo+Tokyo done, New Age open)
and win location02–04 × level00–09 naturally against retail goals. No prefs/config overlay.

Evidence: work/r9/acceptance/{new-age,asian-mystic,roman}/ plus wins.csv.
Music families: new_age / indian / roman. Map names: New Age Contemporary / Asian Mystic /
Roman Bath opulence.
"""
import argparse
import csv
import os
import re
import shutil
from pathlib import Path
import subprocess


def _timeout(seconds):
    return float(seconds) * float(os.environ.get("RACHEL_CHECK_TIMEOUT_SCALE", "1"))


parser = argparse.ArgumentParser()
parser.add_argument("--openconche", type=Path, required=True)
parser.add_argument("--assets", type=Path, required=True)
parser.add_argument("--workdir", type=Path, required=True)
parser.add_argument(
    "--from-r8",
    type=Path,
    default=None,
    help="R8 acceptance dir (or campaign profile) with earned prefs; default work/r8/acceptance",
)
parser.add_argument(
    "--locations",
    default="2,3,4",
    help="Comma list of location indices to clear (default 2,3,4)",
)
parser.add_argument(
    "--continue-profile",
    type=Path,
    default=None,
    help="Reuse an existing R9 campaign profile instead of copying from R8",
)
args = parser.parse_args()
LOCS = [int(x) for x in args.locations.split(",") if x.strip() != ""]
out = args.workdir.resolve()
out.mkdir(parents=True, exist_ok=True)
assets = args.assets.resolve()

PLAY = (672, 186)
START = (400, 470)
WIN_OK = (380, 437)
FAIL_RETRY = (486, 465)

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
    2: "New Age Contemporary",
    3: "Asian Mystic",
    4: "Roman Bath opulence",
}
MUSIC = {2: "new_age", 3: "indian", 4: "roman"}
FOLDER = {2: "new-age", 3: "asian-mystic", 4: "roman"}

# Goals: (nirvana, karma) from configs/config.xml. Day length seconds.
GOAL = {
    (2, 0): (12, 4500), (2, 1): (12, 5000), (2, 2): (12, 5300), (2, 3): (13, 6500), (2, 4): (13, 6800),
    (2, 5): (14, 7600), (2, 6): (15, 8700), (2, 7): (16, 9000), (2, 8): (17, 9300), (2, 9): (18, 9800),
    (3, 0): (11, 4500), (3, 1): (9, 4800), (3, 2): (12, 5500), (3, 3): (12, 5600), (3, 4): (14, 7800),
    (3, 5): (14, 8500), (3, 6): (16, 9000), (3, 7): (18, 9500), (3, 8): (18, 9700), (3, 9): (20, 12500),
    (4, 0): (11, 5000), (4, 1): (12, 6000), (4, 2): (12, 7000), (4, 3): (12, 8500), (4, 4): (14, 8700),
    (4, 5): (14, 8800), (4, 6): (16, 9500), (4, 7): (17, 10000), (4, 8): (18, 12500), (4, 9): (21, 14000),
}
DAY = {
    (2, 0): 165, (2, 1): 165, (2, 2): 170, (2, 3): 185, (2, 4): 190,
    (2, 5): 185, (2, 6): 190, (2, 7): 185, (2, 8): 190, (2, 9): 180,
    (3, 0): 170, (3, 1): 180, (3, 2): 185, (3, 3): 190, (3, 4): 180,
    (3, 5): 190, (3, 6): 190, (3, 7): 200, (3, 8): 200, (3, 9): 200,
    (4, 0): 185, (4, 1): 185, (4, 2): 185, (4, 3): 160, (4, 4): 185,
    (4, 5): 200, (4, 6): 180, (4, 7): 210, (4, 8): 190, (4, 9): 195,
}

# Same isometric grid as Tokyo / later retreats (platform0–6).
CELLS = {
    0: (28, 127),
    1: (268, 127),
    2: (508, 127),
    3: (28, 247),
    4: (268, 247),
    5: (508, 247),
    6: (28, 367),
}

# Start stations (cell) and preferred extra builds per location (cell, type).
# L0 money is tight: seats+staff first; named stations after banked wins.
START_SEAT_CELLS = {
    2: [1],          # R1@1 multiseat
    3: [3],          # R3@3 multiseat; E4@0 is single
    4: [3],          # R3@3; B6@1 single
}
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
# Builds tried each day (platform cell, station). Order matters for early-day funds.
BUILDS = {
    2: [
        (0, "E3"), (2, "B4"), (3, "R4"), (4, "E2"), (5, "E6"), (6, "R5"),
    ],
    3: [
        (1, "B2"), (2, "R2"), (4, "B4"), (5, "B6"), (6, "R1"),
    ],
    4: [
        (0, "E5"), (2, "B5"), (4, "E2"), (5, "B3"), (6, "E4"),
    ],
}


def click(pt):
    return "click %d %d" % pt


def dot(loc, lvl):
    ax, ay = PLACE[loc]
    ox, oy = OFFSET[lvl]
    return (ax + ox, ay + oy)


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
    """Queue platform/station builds without burning day time (R8-style short waits)."""
    steps = ["lua OnClickBildTab()"]
    if wait_platform:
        steps += [
            "lua OnDownPlatformButton()",
            click(CELLS[cell]), "wait 250",
        ]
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
    # Fix worn carry-over stations first so seats are accepted.
    steps += fix_stations([CELLS[c] for c in START_FIX[loc][:4]])
    allow_asst = not (lvl == 0 and loc in (3, 4))

    # L0 purse is location start manna only (karma banks after a win). All L0 client lists still
    # accept a start multiseat (R1 / R3), so seats+staff wins without spending on B2/E5 first.
    if lvl == 0 and loc in (2, 3, 4):
        # Seats + staff; mid-day intake tips fund B6/R3 fixes (Roman L0 life_fix is harsh).
        steps += buy_seats([CELLS[c] for c in START_SEAT_CELLS[loc]])
        steps += hire_staff(assistants=allow_asst)
    else:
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
            steps += build_station(cell, station, wait_platform=True)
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
    loops = max(60, int(day_s / 1.0) + 45)
    fix = [CELLS[c] for c in START_FIX[loc][:4]]
    fix_every = 12 if loc == 4 else 28
    for i in range(loops):
        if i > 0 and i % fix_every == 0:
            steps += fix_stations(fix)
        steps += ["lua OnRushSeat()", "wait 1000"]
        if i % 7 == 6:
            steps.append("lua OnGongDown()")
        # Click waiting spots so Rachel answers trauma when assistants are locked (Roman L0).
        if i % 5 == 4:
            steps += trauma_clicks(loc)
        # Mid-day hire pulses once banked days may still have residual purse.
        if i in (35, 80, 120) and not (loc == 4 and i < 100):
            steps += hire_staff(assistants=True)
            steps += buy_seats(fix)
    steps += ["wait 2000", "lua OnGongDown()", "wait 300", "lua DownClosedTimer()", "wait 800"]
    return steps


def level_script(loc, lvl, attempt):
    need_c, need_k = GOAL[(loc, lvl)]
    day_s = DAY[(loc, lvl)]
    steps = boot_returning()
    tag = "l%d-%d-a%d" % (loc, lvl, attempt)
    steps += [
        "dump", "screenshot map-before-%s.png" % tag,
        click(dot(loc, lvl)), "expect-window prelevel 4000",
        click(START), "wait 900",
    ]
    steps += setup_floor(loc, lvl)
    steps += rush_loop(day_s, loc)
    steps += [
        "wait 4000", "dump", "screenshot result-%s.png" % tag,
        click(WIN_OK), "wait 600",
        click(FAIL_RETRY), "wait 400",
        click((269, 465)), "wait 400",
        click(WIN_OK), "wait 800",
        "dump", "screenshot map-after-%s.png" % tag,
    ]
    return steps, need_c, need_k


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


def find_r8_profile():
    if args.from_r8:
        p = args.from_r8.resolve()
        if (p / "profiles" / "Avery" / "prefs.txt").is_file():
            return p
        if (p / "campaign" / "profiles" / "Avery" / "prefs.txt").is_file():
            return p / "campaign"
        raise SystemExit("--from-r8 does not contain profiles/Avery/prefs.txt: %s" % p)
    default = (Path("work/r8/acceptance/campaign")).resolve()
    if (default / "profiles" / "Avery" / "prefs.txt").is_file():
        return default
    raise SystemExit("R8 campaign prefs missing; pass --from-r8 or run check_rachel_r8.py first")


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


def prefs_flag(profile, key):
    path = Path(profile) / "profiles" / "Avery" / "prefs.txt"
    return key + "\t1" in path.read_text(encoding="utf-8").splitlines()


def check_music_and_place(text, loc, log):
    place = PLACE_NAME[loc]
    family = MUSIC[loc]
    require(place in text or ("location%02d" % loc) in text,
            "place name / location id missing for loc %d" % loc, log)
    # Beds: newage_environment / asian_environment / roman_environment; modes: new_age_mode / indian_mode / roman_mode.
    if family == "new_age":
        ok = ("new_age_mode" in text) or ("newage_environment" in text) or ("music new_age" in text)
    elif family == "indian":
        ok = ("indian_mode" in text) or ("asian_environment" in text) or ("music indian" in text)
    else:
        ok = (("%s_mode" % family) in text) or (("music %s" % family) in text) or (
            ("%s_environment" % family) in text)
    require(ok, "music family %s not logged for loc %d" % (family, loc), log)


def win_one(profile, loc, lvl, log_dir, max_attempts=4):
    need_c, need_k = GOAL[(loc, lvl)]
    name = "loc%d-lvl%d" % (loc, lvl)
    last_log = log_dir / (name + ".log")
    for attempt in range(max_attempts):
        steps, _, _ = level_script(loc, lvl, attempt=attempt)
        text, log, code = run(profile, steps, "%s-a%d" % (name, attempt), 480, log_dir)
        last_log = log
        no_errors(text, log)
        if attempt == 0:
            check_music_and_place(text, loc, log)
        won = win_line(text, loc, lvl, need_c, need_k)
        if won:
            return won, text, log
        print("retry loc=%d lvl=%d attempt=%d code=%s" % (loc, lvl, attempt, code))
    raise SystemExit("loc %d level %d did not win after %d attempts (see %s)" % (
        loc, lvl, max_attempts, last_log))


rows = [("location", "level", "result", "detail", "place", "music")]
wins_path = out / "wins.csv"


def flush():
    with wins_path.open("w", encoding="utf-8", newline="") as fh:
        csv.writer(fh).writerows(rows)


profile = out / "campaign"
if args.continue_profile:
    src = args.continue_profile.resolve()
    if src != profile:
        copy_prefs(src, profile)
elif not (profile / "profiles" / "Avery" / "prefs.txt").is_file():
    copy_prefs(find_r8_profile(), profile)

prefs = (profile / "profiles" / "Avery" / "prefs.txt").read_text(encoding="utf-8")
require("location01level09\t1" in prefs.splitlines(), "prefs missing Tokyo L10 (need R8)", profile)

# Resume: load prior wins.csv if present so sliced runs accumulate.
if wins_path.is_file():
    with wins_path.open(encoding="utf-8", newline="") as fh:
        prior = list(csv.reader(fh))
    if prior and prior[0][0] == "location":
        rows = prior

for loc in LOCS:
    folder = out / FOLDER[loc]
    folder.mkdir(parents=True, exist_ok=True)
    for lvl in range(10):
        key = ("location%02d" % loc, "level%02d" % lvl)
        if any(r[0] == key[0] and r[1] == key[1] and r[2] == "WIN" for r in rows[1:]):
            print("skip", FOLDER[loc], lvl + 1, "already WIN")
            continue
        won, text, log = win_one(profile, loc, lvl, folder)
        flag = "location%02dlevel0%d" % (loc, lvl)
        require(prefs_flag(profile, flag), "prefs missing %s" % flag, log)
        rows.append(("location%02d" % loc, "level%02d" % lvl, "WIN", won,
                     PLACE_NAME[loc], MUSIC[loc]))
        flush()
        print(FOLDER[loc], lvl + 1, won)

prefs_final = (profile / "profiles" / "Avery" / "prefs.txt").read_text(encoding="utf-8")
(out / "final-prefs.txt").write_text(prefs_final, encoding="utf-8")
if set(LOCS) >= {2, 3, 4}:
    for loc in (2, 3, 4):
        for i in range(10):
            require("location%02dlevel0%d\t1" % (loc, i) in prefs_final.splitlines(),
                    "final prefs missing loc %d level %d" % (loc, i), out / "final-prefs.txt")

roman_l10 = [r for r in rows if r[0] == "location04" and r[1] == "level09" and r[2] == "WIN"]
if roman_l10:
    (out / "roman-l10.note").write_text(
        "Roman L10 retail goal is 21 clients / 14000 karma. Win line: %s\n" % roman_l10[0][3],
        encoding="utf-8")

flush()
print("r9 ok", out)
print("wins", sum(1 for r in rows[1:] if r[2] == "WIN"))
print("wins.csv", wins_path)
