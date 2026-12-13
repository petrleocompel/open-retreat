"""Rachel's Retreat R8. One clean profile wins Bamboo L1–L10 and Tokyo L1–L10 naturally
(no prefs cheat for counted wins, no config overlay, no F4 Tokyo auto-stations), then New Age
is accessible. Buy-retreat is unlock-only: cost_locations / OnBuyRetreat* are map sale UI;
levelOpen after location N-1 L10 is enough.

May split bamboo/ then tokyo/ processes sharing the earned prefs (R11 pattern). Fail/retry and
mid-campaign restart are OK. Evidence: work/r8/acceptance/; progress.csv.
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
args = parser.parse_args()
out = args.workdir.resolve()
out.mkdir(parents=True, exist_ok=True)
assets = args.assets.resolve()

PLAY = (672, 186)
START = (400, 470)
WIN_OK = (380, 437)
FAIL_RETRY = (486, 465)

PLACE = {0: (164, 375), 1: (407, 251), 2: (137, 121)}
OFFSET = [
    (-74, 78), (-103, 30), (-103, -26), (-75, -73), (-27, -103),
    (29, -103), (77, -73), (105, -26), (105, 31), (78, 79),
]
GOAL = {
    (0, 0): (3, 350), (0, 1): (5, 700), (0, 2): (7, 600), (0, 3): (8, 750), (0, 4): (10, 900),
    (0, 5): (11, 1050), (0, 6): (11, 1200), (0, 7): (13, 1600), (0, 8): (13, 3000), (0, 9): (13, 5000),
    (1, 0): (9, 3000), (1, 1): (11, 4000), (1, 2): (11, 4500), (1, 3): (13, 5500), (1, 4): (13, 5600),
    (1, 5): (14, 6300), (1, 6): (14, 6500), (1, 7): (15, 7500), (1, 8): (15, 8200), (1, 9): (16, 8500),
}
DAY = {
    (0, 0): 55, (0, 1): 80, (0, 2): 110, (0, 3): 130, (0, 4): 155,
    (0, 5): 150, (0, 6): 155, (0, 7): 185, (0, 8): 160, (0, 9): 200,
    (1, 0): 130, (1, 1): 150, (1, 2): 170, (1, 3): 170, (1, 4): 170,
    (1, 5): 175, (1, 6): 160, (1, 7): 180, (1, 8): 180, (1, 9): 225,
}

BAMBOO_SEAT = [(268, 127), (268, 247), (508, 127)]
TOKYO_CELLS = {
    0: (28, 127),
    1: (268, 127),
    2: (508, 127),
    3: (28, 247),
    4: (268, 247),
    5: (508, 247),
    6: (28, 367),
}
TOKYO_BUILD_CELL = TOKYO_CELLS[0]
TOKYO_SEAT = [TOKYO_CELLS[2], TOKYO_CELLS[5], TOKYO_CELLS[0]]
TOKYO_FIX = [TOKYO_CELLS[2], TOKYO_CELLS[5], TOKYO_CELLS[0], TOKYO_CELLS[1], TOKYO_CELLS[3], TOKYO_CELLS[4]]


def click(pt):
    return "click %d %d" % pt


def dot(loc, lvl):
    ax, ay = PLACE[loc]
    ox, oy = OFFSET[lvl]
    return (ax + ox, ay + oy)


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


def build_station(cell, station):
    return [
        "lua OnClickBildTab()",
        "lua OnDownPlatformButton()",
        click(cell), "wait 250",
        "lua OnStationButtonDown('%s')" % station,
        click(cell), "wait 350",
    ]


def setup_floor(loc, lvl):
    steps = []
    if loc == 1:
        # Staff first so platform/station jobs and soothers run at full concurrency.
        steps += [
            "lua OnClickHireTab()",
            "lua OnHireWorkmanDown()", "lua OnHireWorkmanDown()", "lua OnHireWorkmanDown()",
            "lua OnHireAssistantDown()", "lua OnHireAssistantDown()",
        ]
        # Campaign wear breaks R3 by Tokyo L10; broken stations reject every seat.
        steps += fix_stations(TOKYO_FIX[:3])
        # Early Tokyo: keep the E3 cell-0 path from R3/D5.
        steps += build_station(TOKYO_BUILD_CELL, "E3")
        if lvl >= 4:
            # L5+ housewife lists need B1/R5; extra Energy covers E3 wear-outs.
            steps += build_station(TOKYO_CELLS[1], "B1")
            steps += build_station(TOKYO_CELLS[3], "R5")
            steps += build_station(TOKYO_CELLS[4], "E2")
            if lvl >= 8:
                steps += build_station(TOKYO_CELLS[6], "B2")
        steps += buy_seats(TOKYO_SEAT + [TOKYO_CELLS[1], TOKYO_CELLS[3], TOKYO_CELLS[4]])
        steps += [
            "lua OnDrinkDown('water_device')",
            "lua OnDrinkDown('juice_device')",
            "lua OnDrinkDown('tea_device')",
            "wait 400",
            "lua OnClickJuiceDevice()", "wait 400",
            "lua OnClickTeaDevice()", "wait 400",
        ]
        return steps

    seats = None
    if loc == 0 and lvl >= 2:
        seats = BAMBOO_SEAT
    if seats:
        steps += buy_seats(seats)
    if lvl >= 1:
        steps += [
            "lua OnClickHireTab()",
            "lua OnHireWorkmanDown()", "lua OnHireWorkmanDown()", "lua OnHireWorkmanDown()",
            "lua OnHireAssistantDown()", "lua OnHireAssistantDown()",
        ]
    return steps


def rush_loop(day_s, loc=0):
    steps = []
    loops = max(55, int(day_s / 1.0) + 40)
    for i in range(loops):
        if loc == 1 and i > 0 and i % 28 == 0:
            steps += fix_stations(TOKYO_FIX[:3])
        steps += ["lua OnRushSeat()", "wait 1000"]
        if i % 7 == 6:
            steps.append("lua OnGongDown()")
    steps += ["wait 2000", "lua OnGongDown()", "wait 300", "lua DownClosedTimer()", "wait 800"]
    return steps


def level_script(loc, lvl, first, attempt):
    need_c, need_k = GOAL[(loc, lvl)]
    day_s = DAY[(loc, lvl)]
    steps = boot_new() if first else boot_returning()
    tag = "l%d-%d-a%d" % (loc, lvl, attempt)
    steps += [
        "dump", "screenshot map-before-%s.png" % tag,
        click(dot(loc, lvl)), "expect-window prelevel 4000",
        click(START), "wait 900",
    ]
    steps += setup_floor(loc, lvl)
    steps += rush_loop(day_s, loc=loc)
    steps += [
        # Win dialog is result_level; fail is file_dialog/fail_level. Wait for either via dump time,
        # then click OK (win) and Retry/Exit (fail) so the process can exit cleanly for Python retry.
        "wait 4000", "dump", "screenshot result-%s.png" % tag,
        click(WIN_OK), "wait 600",
        click(FAIL_RETRY), "wait 400",
        click((269, 465)), "wait 400",  # fail Exit
        click(WIN_OK), "wait 800",
        "dump", "screenshot map-after-%s.png" % tag,
    ]
    return steps, need_c, need_k


def run(profile, steps, name, timeout):
    script = out / (name + ".script")
    log = out / (name + ".log")
    script.write_text("\n".join(steps) + "\n", encoding="utf-8")
    cmd = [str(args.openconche.resolve()), "--assets", str(assets), "--userdir", str(profile),
           "--headless", "--script", str(script), "--log", str(log), "--log-input", "--seed", "1"]
    proc = subprocess.run(cmd, timeout=_timeout(timeout), cwd=profile, stdout=subprocess.DEVNULL)
    for image in Path(profile).glob("*.png"):
        image.replace(out / image.name)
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
    # Prefer the last play of this day in the log (retry).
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
    for name in ("retreat_location00.txt", "retreat_location01.txt"):
        s = src / name
        if s.is_file():
            shutil.copy2(s, dst / name)


def prefs_flag(profile, key):
    path = Path(profile) / "profiles" / "Avery" / "prefs.txt"
    return key + "\t1" in path.read_text(encoding="utf-8").splitlines()


def win_one(profile, loc, lvl, first, max_attempts=3):
    need_c, need_k = GOAL[(loc, lvl)]
    name = "loc%d-lvl%d" % (loc, lvl)
    last_text, last_log = "", out / (name + ".log")
    for attempt in range(max_attempts):
        steps, _, _ = level_script(loc, lvl, first=(first and attempt == 0), attempt=attempt)
        # After a fail, Continue from the same profile (retry may have been clicked; map return).
        text, log, code = run(profile, steps, "%s-a%d" % (name, attempt), 360)
        last_text, last_log = text, log
        no_errors(text, log)
        won = win_line(text, loc, lvl, need_c, need_k)
        if won:
            return won, text, log
        # Failed this attempt — stay on profile (prefs unchanged) and try again.
        print("retry loc=%d lvl=%d attempt=%d code=%s" % (loc, lvl, attempt, code))
    raise SystemExit("loc %d level %d did not win after %d attempts (see %s)" % (
        loc, lvl, max_attempts, last_log))


rows = [("location", "level", "result", "detail")]
progress = []
csv_path = out / "progress.csv"


def flush_progress():
    with csv_path.open("w", encoding="utf-8", newline="") as fh:
        writer = csv.writer(fh)
        writer.writerows(rows)


# Fresh profile → Bamboo L1–L10 (one level per process; prefs accumulate).
profile = out / "campaign"
ensure_profile(profile)
first = True
for lvl in range(10):
    won, text, log = win_one(profile, 0, lvl, first=first)
    first = False
    require(prefs_flag(profile, "location00level0%d" % lvl), "prefs missing bamboo L%d" % (lvl + 1), log)
    rows.append(("location00", "level%02d" % lvl, "WIN", won))
    progress.append(won)
    flush_progress()
    print("bamboo", lvl + 1, won)

# Prove Tokyo unlocked, then win Tokyo L1–L10 continuing the same earned prefs.
after = (Path(profile) / "profiles" / "Avery" / "prefs.txt").read_text(encoding="utf-8")
require("location00level09\t1" in after.splitlines(), "Bamboo L10 flag missing", log)

for lvl in range(10):
    won, text, log = win_one(profile, 1, lvl, first=False)
    require(prefs_flag(profile, "location01level0%d" % lvl), "prefs missing tokyo L%d" % (lvl + 1), log)
    rows.append(("location01", "level%02d" % lvl, "WIN", won))
    progress.append(won)
    flush_progress()
    print("tokyo", lvl + 1, won)

# New Age access: click first New Age dot after Tokyo L10.
steps = boot_returning() + [
    "dump", "screenshot map-new-age.png",
    click(dot(2, 0)), "expect-window prelevel 5000",
    "dump", "screenshot new-age-pre.png",
    "lua OnMainButtonDown()", "wait 400",
]
text, log, _code = run(profile, steps, "new-age", 120)
no_errors(text, log)
require("OnLevelDown location02level00" in text or "New Age" in text,
        "New Age pre-level was not opened", log)
require("locked location02" not in text.split("levels open")[-1] if "levels open" in text else True,
        "New Age still locked on map", log)

rows.append(("buy-retreat", "-", "UNLOCK_ONLY",
             "cost_locations map sale UI; levelOpen after prior L10"))
rows.append(("new_age", "level00", "OPEN", "location02level00 accessible"))

flush_progress()

prefs_final = (Path(profile) / "profiles" / "Avery" / "prefs.txt").read_text(encoding="utf-8")
(out / "final-prefs.txt").write_text(prefs_final, encoding="utf-8")
for i in range(10):
    require("location00level0%d\t1" % i in prefs_final.splitlines(), "final prefs missing bamboo %d" % i, log)
    require("location01level0%d\t1" % i in prefs_final.splitlines(), "final prefs missing tokyo %d" % i, log)

# Buy-retreat probe (optional log line if dialog opened — unlock-only is the contract).
(out / "buy-retreat.note").write_text(
    "OnBuyRetreatButtunClick is unlock-only; cost_locations (loc1=55000…) feed the map BUY dialog "
    "manna check only. Campaign access is levelOpen after location N-1 level09 prefs flag.\n",
    encoding="utf-8")

print("r8 ok", out)
print("wins", len(progress))
print("progress", csv_path)
