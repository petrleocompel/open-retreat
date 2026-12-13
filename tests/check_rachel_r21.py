"""Rachel's Retreat R21. Crown upgrades on replay and golden-crown ending.

Retail rules (prefs stand in for EXE trophy slots FUN_0040d030):
- Replay may upgrade ordinary→Silver/Gold and Silver→Gold; same-or-worse does not re-grant.
- First clear logs the offline hiscore; upgrades persist crowns without a hiscore re-count.
- CFinalScreen with_crown needs 50 GOLD crowns; Silver does not count (ending copy).

Evidence: work/r21/acceptance/ (ordinary→gold, silver→gold, no-dupe, without/with crown).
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
    "--from-r20",
    type=Path,
    default=None,
    help="R20 acceptance dir (or campaign profile); default work/r20/acceptance",
)
args = parser.parse_args()
out = args.workdir.resolve()
out.mkdir(parents=True, exist_ok=True)
assets = args.assets.resolve()

BAMBOO = (90, 453)
START = (400, 470)
WIN_OK = (380, 437)
SKIP = (738, 575)
FINAL_BTN = (400, 579)
PLAY = (672, 186)
C0, C1, C2, C3 = (382, 230), (410, 244), (437, 260), (332, 243)
R4, R2 = (508, 247), (28, 127)
GONG = (86, 130)
FINISH = (761, 60)
DOT_L10 = (739, 495)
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
DAY_S = 195
GOAL_C, GOAL_K = 21, 14000


def click(pt):
    return "click %d %d" % pt


def require(ok, message, log):
    if not ok:
        raise SystemExit(message + " (see %s)" % log)


def forbid(text, log):
    for bad in ("[lua-error]", "[native-error]", "[engine-error]", "Main died", "[unimplemented",
                "is made late", "is not in the assets", "#####"):
        require(bad not in text, bad, log)


def ensure_profile(path):
    if path.exists():
        shutil.rmtree(path)
    path.mkdir(parents=True)


def write_users(profile, name="Avery"):
    (Path(profile) / "users.txt").write_text(
        "choco3-users 1\ncurrent 0\n%s\t%s\n" % (name, name), encoding="utf-8")


def read_prefs(profile, name="Avery"):
    return (Path(profile) / "profiles" / name / "prefs.txt").read_text(encoding="utf-8")


def write_prefs(profile, text, name="Avery"):
    path = Path(profile) / "profiles" / name / "prefs.txt"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8")


def pref_value(text, key, default=""):
    for line in text.splitlines():
        if line.startswith(key + "\t"):
            return line.split("\t", 1)[1]
    return default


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


def drop_pref(text, key):
    lines = [line for line in text.splitlines() if not line.startswith(key + "\t")]
    return "\n".join(lines) + ("\n" if lines else "")


def count_guru(text, needle=None):
    n = 0
    for line in text.splitlines():
        if not line.startswith("guru_location") or "\t" not in line:
            continue
        _, val = line.split("\t", 1)
        if needle is None or needle in val:
            n += 1
    return n


def guru_awards_entries(text):
    raw = pref_value(text, "guru_awards")
    if not raw.strip():
        return []
    return [p.strip() for p in raw.split("; ") if p.strip()]


def find_r20_profile():
    if args.from_r20:
        p = args.from_r20.resolve()
        if (p / "profiles" / "Avery" / "prefs.txt").is_file():
            return p
        if (p / "campaign" / "profiles" / "Avery" / "prefs.txt").is_file():
            return p / "campaign"
        raise SystemExit("--from-r20 does not contain profiles/Avery/prefs.txt: %s" % p)
    for candidate in (
        Path("work/r20/acceptance/campaign").resolve(),
        Path("work/r20/acceptance").resolve(),
    ):
        if (candidate / "profiles" / "Avery" / "prefs.txt").is_file():
            return candidate
    raise SystemExit("R20 campaign prefs missing; pass --from-r20 or run check_rachel_r20 first")


def copy_profile(src_profile, dst_profile):
    ensure_profile(dst_profile)
    src = Path(src_profile) / "profiles" / "Avery"
    dst = Path(dst_profile) / "profiles" / "Avery"
    dst.mkdir(parents=True, exist_ok=True)
    shutil.copy2(src / "prefs.txt", dst / "prefs.txt")
    write_users(dst_profile)
    for path in src.glob("retreat_*.txt"):
        shutil.copy2(path, dst / path.name)
    his = Path(src_profile) / "hiscore.dat"
    if his.is_file():
        shutil.copy2(his, Path(dst_profile) / "hiscore.dat")


def fill_all_gold(text):
    """Mark every day key GOLD (earned-shaped prefs for the completionist ending)."""
    for loc in range(5):
        for lvl in range(10):
            key = "guru_location0%dlevel0%d" % (loc, lvl)
            text = set_pref(text, key, "GOLD! +75")
    awards = "; ".join(
        "location0%dlevel0%d GOLD! +75" % (loc, lvl) for loc in range(5) for lvl in range(10))
    return set_pref(text, "guru_awards", awards)


def fill_all_silver(text):
    for loc in range(5):
        for lvl in range(10):
            key = "guru_location0%dlevel0%d" % (loc, lvl)
            text = set_pref(text, key, "SILVER! +50")
    awards = "; ".join(
        "location0%dlevel0%d SILVER! +50" % (loc, lvl) for loc in range(5) for lvl in range(10))
    return set_pref(text, "guru_awards", awards)


def bamboo_seed_prefs(crown=None):
    """Minimal Bamboo L1 cleared profile. crown is None, 'SILVER! +50', or 'GOLD! +75'."""
    lines = [
        "endornot\t0",
        "last_location\t0",
        "last_level\t0",
        "last_score\t420",
        "location00_is_played\t1",
        "location00level00\t1",
        "_is_played\t1",
        "ambientlevel\t750",
    ]
    if crown:
        lines.append("guru_location00level00\t%s" % crown)
        lines.append("guru_awards\tlocation00level00 %s" % crown)
    return "\n".join(lines) + "\n"


def boot_returning():
    return ["wait 7200", click(PLAY), "wait 800"]


def boot_new(name="Avery"):
    return [
        "wait 7200",
        "expect-window nameedit 100", "type " + name, "expect-window enterok 100",
        "click 277 361", "wait 200",
        "click 672 186", "wait 17",
        "wait 1500", "click 738 575", "wait 400",
    ]


def gold_day_steps():
    return [
        "wait 3000", click(C0), click(R4),
        "wait 11000", click(GONG),
        "wait 3000", click(C1), click(R2),
        "wait 6000", click(C2), click(R2), click(R4),
        "wait 5000", click(GONG),
        "wait 8000", click(GONG),
        "wait 8000", click(C3), click(R4),
        "wait 12000", click(GONG),
        "wait 500", click(FINISH),
        "wait 500", "expect-window result_level 12000",
        "wait 300", "dump",
        "expect-label guru_award_name GOLD!",
        "expect-label guru_award_count +75",
        click(WIN_OK), "wait 800",
    ]


def open_bamboo_l1():
    return [click(BAMBOO), "expect-window prelevel 4000", click(START), "wait 500"]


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


def roman_l10_to_final(close_choice, tag):
    steps = boot_returning()
    steps += [
        "dump", "screenshot map-before-%s.png" % tag,
        click(DOT_L10), "expect-window prelevel 4000",
        click(START), "wait 900",
    ]
    steps += setup_roman_l10()
    steps += rush_loop()
    steps += [
        "expect-window result_level 12000", "dump", "screenshot result-%s.png" % tag,
        click(WIN_OK), "wait 1500",
        "dump", "screenshot ending-comic-%s.png" % tag,
        click(SKIP), "wait 1000",
        "dump", "screenshot final-%s.png" % tag,
        # without_crown Continue and with_crown Main Menu share the bottom control hit target.
        click(FINAL_BTN), "wait 1200",
        "dump", "screenshot after-%s.png" % tag,
    ]
    return steps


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


def require_ordered(text, needles, log):
    at = 0
    for needle in needles:
        found = text.find(needle, at)
        require(found >= 0, "missing %r" % needle, log)
        at = found + len(needle)


# --- 1) ordinary → GOLD on replay ---------------------------------------------------------
ord_user = out / "ordinary-to-gold"
ensure_profile(ord_user)
write_users(ord_user)
write_prefs(ord_user, bamboo_seed_prefs(None))
# First clear already stored; no guru pref. Replay for GOLD.
ord_steps = boot_returning() + open_bamboo_l1() + gold_day_steps() + [
    "screenshot ordinary-to-gold.png",
]
ord_text, ord_log, ord_rc = run(ord_user, ord_steps, "ordinary-to-gold", 240)
require(ord_rc == 0, "ordinary→gold exited %s" % ord_rc, ord_log)
forbid(ord_text, ord_log)
require("crown upgrade location00level00 → GOLD! +75" in ord_text or
        "guru award location00level00 GOLD! +75" in ord_text,
        "ordinary→gold did not persist GOLD", ord_log)
require("hiscore offline" not in ord_text, "ordinary→gold re-logged hiscore", ord_log)
ord_prefs = read_prefs(ord_user)
require(pref_value(ord_prefs, "guru_location00level00") == "GOLD! +75",
        "ordinary→gold prefs missing GOLD", ord_log)
require(sum(1 for e in guru_awards_entries(ord_prefs) if e.startswith("location00level00 ")) == 1,
        "ordinary→gold duplicated guru_awards entry", ord_log)
shutil.copy(Path(ord_user) / "profiles" / "Avery" / "prefs.txt", out / "ordinary-to-gold-prefs.txt")

# --- 2) SILVER → GOLD on replay -----------------------------------------------------------
sil_user = out / "silver-to-gold"
ensure_profile(sil_user)
write_users(sil_user)
write_prefs(sil_user, bamboo_seed_prefs("SILVER! +50"))
sil_steps = boot_returning() + open_bamboo_l1() + gold_day_steps() + [
    "screenshot silver-to-gold.png",
]
sil_text, sil_log, sil_rc = run(sil_user, sil_steps, "silver-to-gold", 240)
require(sil_rc == 0, "silver→gold exited %s" % sil_rc, sil_log)
forbid(sil_text, sil_log)
require("crown upgrade location00level00 → GOLD! +75" in sil_text,
        "silver→gold missing upgrade log", sil_log)
require("hiscore offline" not in sil_text, "silver→gold re-logged hiscore", sil_log)
sil_prefs = read_prefs(sil_user)
require(pref_value(sil_prefs, "guru_location00level00") == "GOLD! +75",
        "silver→gold prefs not GOLD", sil_log)
require("location00level00 GOLD! +75" in pref_value(sil_prefs, "guru_awards"),
        "silver→gold guru_awards not upgraded", sil_log)
require("location00level00 SILVER!" not in pref_value(sil_prefs, "guru_awards"),
        "silver→gold left SILVER in guru_awards", sil_log)
require(sum(1 for e in guru_awards_entries(sil_prefs) if e.startswith("location00level00 ")) == 1,
        "silver→gold duplicated guru_awards", sil_log)
shutil.copy(Path(sil_user) / "profiles" / "Avery" / "prefs.txt", out / "silver-to-gold-prefs.txt")

# --- 3) GOLD → GOLD: no duplicate payout --------------------------------------------------
dup_user = out / "no-dupe"
ensure_profile(dup_user)
write_users(dup_user)
write_prefs(dup_user, bamboo_seed_prefs("GOLD! +75"))
# Seed a hiscore row so a re-count would be visible.
(Path(dup_user) / "hiscore.dat").write_text(
    "choco3-hiscores 1\n0\t540\tAvery\tlocation00level00\tGOLD! +75\n", encoding="utf-8")
dup_steps = boot_returning() + open_bamboo_l1() + gold_day_steps() + [
    "screenshot no-dupe.png",
]
dup_text, dup_log, dup_rc = run(dup_user, dup_steps, "no-dupe", 240)
require(dup_rc == 0, "no-dupe exited %s" % dup_rc, dup_log)
forbid(dup_text, dup_log)
require("replay win location00level00 (no award re-count)" in dup_text,
        "GOLD replay did not skip re-award", dup_log)
require("crown upgrade" not in dup_text, "GOLD replay upgraded unexpectedly", dup_log)
require("hiscore offline" not in dup_text, "GOLD replay re-logged hiscore", dup_log)
dup_prefs = read_prefs(dup_user)
require(pref_value(dup_prefs, "guru_location00level00") == "GOLD! +75",
        "no-dupe cleared GOLD", dup_log)
require(sum(1 for e in guru_awards_entries(dup_prefs) if e.startswith("location00level00 ")) == 1,
        "no-dupe duplicated guru_awards", dup_log)
dup_his = (Path(dup_user) / "hiscore.dat").read_text(encoding="utf-8")
require(dup_his.count("GOLD! +75") == 1, "no-dupe duplicated hiscore crown", dup_log)
shutil.copy(Path(dup_user) / "profiles" / "Avery" / "prefs.txt", out / "no-dupe-prefs.txt")

# --- 4) Ending without_crown: earned R20 mix (26 GOLD / 3 SILVER) --------------------------
r20 = find_r20_profile()
without = out / "ending-without"
copy_profile(r20, without)
prefs_w = set_pref(read_prefs(without), "endornot", "0")
# Ensure we are not artificially at 50 GOLD.
require(count_guru(prefs_w, "GOLD") < 50, "R20 seed already has 50 GOLD", out)
require(count_guru(prefs_w, "SILVER") >= 1, "R20 seed has no SILVER to prove exclusion", out)
write_prefs(without, prefs_w)
# 50 SILVER alone must still be without_crown — exercised on a separate seed below after this win.
w_text, w_log, w_rc = run(without, roman_l10_to_final(0, "without"), "ending-without", 900)
require(w_rc == 0, "ending-without exited %s" % w_rc, w_log)
forbid(w_text, w_log)
require(re.search(r"\[rachel\] win karma=(\d+)/(\d+) nirvana=(\d+)/(\d+)", w_text), "no roman win", w_log)
win = re.search(r"\[rachel\] win karma=(\d+)/(\d+) nirvana=(\d+)/(\d+)", w_text)
karma, need_k, nir, need_c = (int(g) for g in win.groups())
require(need_k == GOAL_K and need_c == GOAL_C, "goals %s/%s" % (need_k, need_c), w_log)
require(karma >= GOAL_K and nir >= GOAL_C, "under goal %s" % win.group(0), w_log)
require_ordered(w_text, [
    "campaign complete endornot=2",
    "CFinalScreen without_crown",
    "OnCloseFinalScreen 0",
], w_log)
require("with_crown" not in w_text.split("CFinalScreen")[1].splitlines()[0],
        "without path showed with_crown", w_log)
m = re.search(r"CFinalScreen without_crown gold=(\d+) crowns=(\d+)", w_text)
require(m and int(m.group(1)) < 50, "without_crown gold count missing/wrong", w_log)
(out / "ending-without-prefs.txt").write_text(read_prefs(without), encoding="utf-8")

# --- 5) Ending with_crown: 50 earned-shaped GOLD keys -------------------------------------
with_p = out / "ending-with"
copy_profile(r20, with_p)
prefs_g = fill_all_gold(set_pref(read_prefs(with_p), "endornot", "0"))
require(count_guru(prefs_g, "GOLD") == 50, "failed to seed 50 GOLD", out)
write_prefs(with_p, prefs_g)
g_text, g_log, g_rc = run(with_p, roman_l10_to_final(1, "with"), "ending-with", 900)
require(g_rc == 0, "ending-with exited %s" % g_rc, g_log)
forbid(g_text, g_log)
require_ordered(g_text, [
    "campaign complete endornot=2",
    "CFinalScreen with_crown",
    "OnCloseFinalScreen 1",
], g_log)
m2 = re.search(r"CFinalScreen with_crown gold=(\d+) crowns=(\d+)", g_text)
require(m2 and int(m2.group(1)) >= 50, "with_crown gold count missing/wrong", g_log)
(out / "ending-with-prefs.txt").write_text(read_prefs(with_p), encoding="utf-8")

# --- 6) 50 SILVER is still without_crown (GOLD-only rule) ---------------------------------
sil50 = out / "ending-silver50"
copy_profile(r20, sil50)
prefs_s = fill_all_silver(set_pref(read_prefs(sil50), "endornot", "0"))
require(count_guru(prefs_s, "SILVER") == 50, "failed to seed 50 SILVER", out)
write_prefs(sil50, prefs_s)
s_text, s_log, s_rc = run(sil50, roman_l10_to_final(0, "silver50"), "ending-silver50", 900)
require(s_rc == 0, "ending-silver50 exited %s" % s_rc, s_log)
forbid(s_text, s_log)
require("CFinalScreen without_crown" in s_text, "50 SILVER incorrectly took with_crown", s_log)
m3 = re.search(r"CFinalScreen without_crown gold=(\d+) crowns=(\d+)", s_text)
require(m3 and int(m3.group(1)) == 0 and int(m3.group(2)) == 50,
        "silver50 gold/crowns counts wrong", s_log)
(out / "ending-silver50-prefs.txt").write_text(read_prefs(sil50), encoding="utf-8")

print("R21 OK ordinary→gold silver→gold no-dupe without/with/silver50 endings")
print("evidence %s" % out)
