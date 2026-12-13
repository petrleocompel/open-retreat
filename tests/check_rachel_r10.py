"""Rachel's Retreat R10. Campaign ending after Roman L10.

Seeds from R9 campaign prefs (all 50 days won, endornot still 0), re-wins Roman L10 so the
retail path fires: scene_08 → CFinalScreen → OnCloseFinalScreen → endornot=2. Proves map and
menu closes, relaunch stays complete, and replaying an older day does not clear completion or
double-count awards.

Evidence: work/r10/acceptance/{last-win,ending-comic,final,map,menu,relaunch}* plus final-prefs.txt.
"""
import argparse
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
    "--from-r9",
    type=Path,
    default=None,
    help="R9 acceptance dir (or campaign profile); default work/r9/acceptance",
)
args = parser.parse_args()
out = args.workdir.resolve()
out.mkdir(parents=True, exist_ok=True)
assets = args.assets.resolve()

PLAY = (672, 186)
START = (400, 470)
WIN_OK = (380, 437)
SKIP = (738, 575)
FINAL_BTN = (400, 579)
BAMBOO = (90, 453)

CELLS = {
    0: (28, 127),
    1: (268, 127),
    2: (508, 127),
    3: (28, 247),
    4: (268, 247),
    5: (508, 247),
    6: (28, 367),
}
WAITING = [
    (387, 271), (417, 286), (447, 316), (432, 264), (462, 279),
    (492, 294), (432, 249), (462, 264), (507, 286), (357, 286),
]
DOT_L10 = (739, 495)  # location04 level09 from R9 script
GOAL_C, GOAL_K = 21, 14000
DAY_S = 195


def click(pt):
    return "click %d %d" % pt


def find_r9_profile():
    if args.from_r9:
        p = args.from_r9.resolve()
        if (p / "profiles" / "Avery" / "prefs.txt").is_file():
            return p
        if (p / "campaign" / "profiles" / "Avery" / "prefs.txt").is_file():
            return p / "campaign"
        raise SystemExit("--from-r9 does not contain profiles/Avery/prefs.txt: %s" % p)
    default = Path("work/r9/acceptance/campaign").resolve()
    if (default / "profiles" / "Avery" / "prefs.txt").is_file():
        return default
    raise SystemExit("R9 campaign prefs missing; pass --from-r9 or run check_rachel_r9.py first")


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


def read_prefs(profile):
    return (Path(profile) / "profiles" / "Avery" / "prefs.txt").read_text(encoding="utf-8")


def write_prefs(profile, text):
    path = Path(profile) / "profiles" / "Avery" / "prefs.txt"
    path.write_text(text, encoding="utf-8")


def set_pref(text, key, value):
    lines, found = [], False
    for line in text.splitlines():
        if line.startswith(key + "\t"):
            lines.append("%s\t%s" % (key, value))
            found = True
        else:
            lines.append(line)
    if not found:
        lines.append("%s\t%s" % (key, value))
    return "\n".join(lines) + "\n"


def pref_value(text, key, default=""):
    for line in text.splitlines():
        if line.startswith(key + "\t"):
            return line.split("\t", 1)[1]
    return default


def pad_guru_crowns(text, want=50):
    """Final screen shows Main Menu when GOLD crown count >= 50 (EXE FUN_0040d030 / 0x32; R21).
    Fill missing real day keys with GOLD so the menu path still exercises with_crown.
    R21 validates earned / GOLD-only endings without this pad (`check_rachel_r21.py`)."""
    have = set()
    for line in text.splitlines():
        if line.startswith("guru_location0") and "level0" in line:
            have.add(line.split("\t", 1)[0])
    lines = text.rstrip("\n").splitlines()
    for loc in range(5):
        for lvl in range(10):
            if len(have) >= want:
                break
            key = "guru_location0%dlevel0%d" % (loc, lvl)
            if key not in have:
                lines.append("%s\tGOLD! +75" % key)
                have.add(key)
        if len(have) >= want:
            break
    return "\n".join(lines) + "\n"


def boot_returning():
    return ["wait 7200", click(PLAY), "wait 800"]


def fix_stations(coords):
    steps = []
    for st in coords:
        steps += [click(st), "wait 40", "lua OnFixButtonDown('fix')", "wait 40"]
    return steps


def buy_seats(coords):
    steps = []
    for st in coords:
        steps += [click(st), "wait 40",
                  "lua OnPlaceButtonDown('place0')", "wait 40",
                  "lua OnPlaceButtonDown('place1')", "wait 40"]
    return steps


def hire_staff():
    return [
        "lua OnClickHireTab()",
        "lua OnHireWorkmanDown()", "lua OnHireWorkmanDown()", "lua OnHireWorkmanDown()",
        "lua OnHireAssistantDown()", "lua OnHireAssistantDown()",
    ]


def build_station(cell, station):
    return [
        "lua OnClickBildTab()",
        "lua OnDownPlatformButton()", click(CELLS[cell]), "wait 250",
        "lua OnStationButtonDown('%s')" % station, click(CELLS[cell]), "wait 350",
    ]


def setup_roman_l10():
    steps = fix_stations([CELLS[c] for c in (3, 1, 0, 2, 4, 5)])
    steps += buy_seats([CELLS[3], CELLS[1], CELLS[0], CELLS[2]])
    steps += hire_staff()
    for cell, station in ((0, "E5"), (2, "B5"), (4, "E2"), (5, "B3"), (6, "E4")):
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


def rush_loop():
    steps = []
    loops = max(60, int(DAY_S / 1.0) + 45)
    fix = [CELLS[c] for c in (3, 1, 0, 2)]
    for i in range(loops):
        if i > 0 and i % 12 == 0:
            steps += fix_stations(fix)
        steps += ["lua OnRushSeat()", "wait 1000"]
        if i % 7 == 6:
            steps.append("lua OnGongDown()")
        if i % 5 == 4:
            for pt in WAITING:
                steps += [click(pt), "wait 20"]
        if i in (35, 80, 120):
            steps += hire_staff()
            steps += buy_seats(fix)
    steps += ["wait 2000", "lua OnGongDown()", "wait 300", "lua DownClosedTimer()", "wait 800"]
    return steps


def roman_l10_to_result():
    steps = boot_returning()
    steps += [
        "dump", "screenshot map-before-l10.png",
        click(DOT_L10), "expect-window prelevel 4000",
        click(START), "wait 900",
    ]
    steps += setup_roman_l10()
    steps += rush_loop()
    steps += [
        "expect-window result_level 12000", "dump", "screenshot last-win.png",
        # One OK: Win() posts 0xc into scene_08. Extra result clicks would land on the comic.
        click(WIN_OK), "wait 1500",
    ]
    return steps


def ending_tail(close_choice, tag):
    """After Win OK: ending comic → skip → final → Continue(0) or Main Menu(1)."""
    return [
        "dump", "screenshot ending-comic-%s.png" % tag,
        click(SKIP), "wait 1000",
        "dump", "screenshot final-%s.png" % tag,
        click(FINAL_BTN), "wait 1200",
        "dump", "screenshot %s.png" % tag,
    ]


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


def require_ordered(text, needles, log):
    at = 0
    for needle in needles:
        found = text.find(needle, at)
        require(found >= 0, "missing %r" % needle, log)
        at = found + len(needle)


src = find_r9_profile()
campaign = out / "campaign"
copy_prefs(src, campaign)
prefs0 = read_prefs(campaign)
require(pref_value(prefs0, "location04level09") == "1", "R9 seed must have Roman L10 won", out)
require(pref_value(prefs0, "endornot", "0") != "2", "R9 seed must not already be ended", out)
guru_before = sum(1 for line in prefs0.splitlines() if line.startswith("guru_location04level09"))

# --- 1) Last win → ending comic → final → Continue (map) ---------------------------------
steps = roman_l10_to_result() + ending_tail(0, "map")
text, log, rc = run(campaign, steps, "last-win", 900)
require(rc == 0, "last-win exited %s" % rc, log)
no_errors(text, log)
require(re.search(r"\[rachel\] win karma=(\d+)/(\d+) nirvana=(\d+)/(\d+)", text), "no win line", log)
win = re.search(r"\[rachel\] win karma=(\d+)/(\d+) nirvana=(\d+)/(\d+)", text)
karma, need_k, nir, need_c = (int(g) for g in win.groups())
require(need_k == GOAL_K and need_c == GOAL_C, "goals %s/%s" % (need_k, need_c), log)
require(karma >= GOAL_K and nir >= GOAL_C, "under goal %s" % win.group(0), log)
require("replay win location04level09" in text, "expected replay (no double award)", log)
require_ordered(text, [
    "campaign complete endornot=2",
    "fsm 7 -(0xc)-> 8",
    "comics_scene_08.sxm",
    "fsm 8 -(0x12)-> 0xe",
    "CFinalScreen",
    "OnCloseFinalScreen 0",
    "fsm 0xe -(4)-> 6",
    "CanlMapScreen",
], log)
prefs1 = read_prefs(campaign)
require(pref_value(prefs1, "endornot") == "2", "endornot not 2 after Continue", log)
require(pref_value(prefs1, "location04level09") == "1", "L10 flag cleared", log)
guru_after = sum(1 for line in prefs1.splitlines() if line.startswith("guru_location04level09"))
require(guru_after == guru_before, "guru award double-counted", log)
(out / "final-prefs.txt").write_text(prefs1, encoding="utf-8")
for src_name, dst_name in (
    ("ending-comic-map.png", "ending-comic.png"),
    ("final-map.png", "final.png"),
):
    src_img, dst_img = out / src_name, out / dst_name
    if src_img.is_file() and src_img.resolve() != dst_img.resolve():
        shutil.copy2(src_img, dst_img)

# --- 2) Relaunch keeps campaign complete → map -------------------------------------------
relaunch_steps = boot_returning() + ["dump", "screenshot relaunch.png", "wait 400"]
text_r, log_r, rc_r = run(campaign, relaunch_steps, "relaunch", 120)
require(rc_r == 0, "relaunch exited %s" % rc_r, log_r)
no_errors(text_r, log_r)
require_ordered(text_r, ["fsm 1 -(2)-> 9", "fsm 9 -(5)-> 6", "CanlMapScreen"], log_r)
require("comics.sxm" not in text_r or "scene_01" not in text_r, "intro comic on ended profile", log_r)
require(pref_value(read_prefs(campaign), "endornot") == "2", "endornot lost on relaunch", log_r)

# --- 3) Menu close path (with_crown) ------------------------------------------------------
menu_profile = out / "menu-profile"
copy_prefs(src, menu_profile)
menu_prefs = pad_guru_crowns(set_pref(read_prefs(menu_profile), "endornot", "0"), 50)
write_prefs(menu_profile, menu_prefs)
steps_m = roman_l10_to_result() + ending_tail(1, "menu")
text_m, log_m, rc_m = run(menu_profile, steps_m, "menu", 900)
require(rc_m == 0, "menu exited %s" % rc_m, log_m)
no_errors(text_m, log_m)
require_ordered(text_m, [
    "campaign complete endornot=2",
    "fsm 7 -(0xc)-> 8",
    "CFinalScreen with_crown",
    "OnCloseFinalScreen 1",
    "fsm 0xe -(0xa)-> 1",
], log_m)
require("CanlMainMenuScreen" in text_m or "main_menu_screen" in text_m or "fsm=1" in text_m,
        "did not return to menu", log_m)
require(pref_value(read_prefs(menu_profile), "endornot") == "2", "menu path endornot", log_m)

# --- 4) Replay older level does not clear completion --------------------------------------
replay = out / "replay-profile"
copy_prefs(campaign, replay)
require(pref_value(read_prefs(replay), "endornot") == "2", "replay seed", out)
# Short Bamboo L1: boot, open L1, start, leave via menu without needing a full win.
replay_steps = boot_returning() + [
    "dump",
    click(BAMBOO), "expect-window prelevel 4000",
    click(START), "wait 900",
    "dump", "screenshot replay-level.png",
    "lua OnExitToMap()", "wait 800",
    "dump", "screenshot replay-map.png",
]
text_p, log_p, rc_p = run(replay, replay_steps, "replay", 180)
require(rc_p == 0, "replay exited %s" % rc_p, log_p)
no_errors(text_p, log_p)
require(pref_value(read_prefs(replay), "endornot") == "2", "replay cleared endornot", log_p)
require(pref_value(read_prefs(replay), "location04level09") == "1", "replay cleared L10", log_p)

print("R10 OK endornot=2 roman L10 %s map+menu+relaunch+replay" % win.group(0))
print("evidence %s" % out)
