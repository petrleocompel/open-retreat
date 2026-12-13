"""Rachel's Retreat R23. Mouse-only windowed acceptance.

Drive representative paths with pointer clicks / hotspots only — no OnRushSeat and no
direct Lua gameplay natives that bypass visible controls. Scripts are scanned for banned
`lua …` calls; logs must not contain RushSeat.

Evidence: work/r23/acceptance/
"""
from __future__ import annotations

import argparse
import os
import re
import shutil
import subprocess
from pathlib import Path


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
    help="R20 acceptance/campaign profile for map/trophy probe (optional)",
)
args = parser.parse_args()
out = args.workdir.resolve()
if out.exists():
    shutil.rmtree(out)
out.mkdir(parents=True)
assets = args.assets.resolve()
blockers: list[str] = []
covered: list[str] = []
skipped: list[str] = []

# --- UI coords (logical 800x600) -----------------------------------------------------------
PLAY = (672, 186)
START = (400, 470)
WIN_OK = (380, 437)
CONTINUE = (713, 570)
COMIC_SKIP = (738, 575)
CLOSE = (738, 575)
TROPHIES_MAP = (154, 576)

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
BAMBOO_L1 = (90, 453)
TOKYO_L1 = (PLACE[1][0] + OFFSET[0][0], PLACE[1][1] + OFFSET[0][1])  # (333, 329)
TOKYO_L2 = (PLACE[1][0] + OFFSET[1][0], PLACE[1][1] + OFFSET[1][1])  # (304, 281)

C0, C1, C2 = (382, 230), (410, 244), (437, 260)
R4, R2 = (508, 247), (28, 127)
GONG_BAMBOO = (86, 130)
FINISH = (761, 60)
# NirvanaRoom at p=(146,59) with siyanie_nirvana pivot (71,61) → glow covers ~75..217 x -2..118.
NIRVANA_BAMBOO = (120, 40)
SKIP_NIRVANA = (680, 520)

WAIT1 = (408, 189)
WAIT2 = (435, 205)
CELL0 = (28, 127)
# water_device at p=(306,280); table_water hotspot is above-left of the pivot.
WATER_DEVICE_TOKYO = (290, 260)

# Bottom tabs (collapsed strip). Hover+press needed so setStateIfState(... open ... highlighted) sticks.
TAB_HIRE = (250, 561)
TAB_HIRE_RAISED = (250, 467)  # tabs strip lifted (y -= 94)
TAB_BUILD = (398, 561)
TAB_BUILD_RAISED = (398, 467)
TAB_IMPROVE = (546, 561)
TAB_IMPROVE_RAISED = (546, 467)
# Empirically verified after HUD-tab body isolation + default button state fix:
PLATFORM_1X1 = (105, 495)
# Energy/Beauty/Relax share one origin; Energy label/icon sits lower-left (~text -40,+40).
ENERGY_TAB = (240, 545)
STATION_E2 = (426, 533)
# Upgrade/Soothers/Extension share one origin; Soothers label sits mid (~text -35,+15).
SOOTHERS_TAB = (140, 535)
WATER_BUY = (740, 531)
HIRE_WORKMAN = (179, 521)
HIRE_ASSISTANT = (477, 521)

BANNED_LUA = re.compile(
    r"(?i)^\s*lua\s+("
    r"OnRushSeat|OnGongDown|DownClosedTimer|OnClickBildTab|OnClickImproveTab|OnClickHireTab|"
    r"OnDownPlatformButton|OnStationButtonDown|OnDrinkDown|OnClickWaterDevice|OnClickJuiceDevice|"
    r"OnClickTeaDevice|OnHireWorkmanDown|OnHireAssistantDown|OnToNirvanaRoom|OnCushionClick|"
    r"SkipRoom|OnSkipNirvana|OnExitFromNirvana|OnFixButtonDown|OnCleanButtonDown|"
    r"OnPlaceButtonDown|OnFurnitureChair|OnFurnitureTable|OnUpgrade\b|OnBuyStationSoothers|"
    r"OnMainButtonDown|OnTrophiesButtonDown|OnTrophyRoomClose|OnBuildButtonDown|"
    r"OnCrystalClick|OnExitToMap"
    r")\b"
)


def click(pt):
    return "click %d %d" % pt


def hover_press(pt, hover_ms=200, hold_ms=100):
    """move → wait → down → wait → up so setStateIfState hover gates can fire across frames."""
    return [
        "move %d %d" % pt,
        "wait %d" % hover_ms,
        "down %d %d" % pt,
        "wait %d" % hold_ms,
        "up %d %d" % pt,
    ]


def map_dot(loc, lvl=0):
    return (PLACE[loc][0] + OFFSET[lvl][0], PLACE[loc][1] + OFFSET[lvl][1])


def require(ok, message, log):
    if not ok:
        raise SystemExit(message + " (see %s)" % log)


def forbid_errors(text, log):
    for bad in (
        "[lua-error]",
        "[native-error]",
        "[engine-error]",
        "Main died",
        "[unimplemented",
        "is made late",
        "is not in the assets",
        "#####",
        "[audio] unknown event",
        "[audio] rejected",
        "[audio] missing file",
        "cannot stream",
        "cannot decode",
        "[audio] no audio device",
        "OnRushSeat",
        "rushSeat",
    ):
        require(bad not in text, bad, log)


def assert_mouse_only_script(steps, name):
    for i, line in enumerate(steps, 1):
        if BANNED_LUA.match(line.strip()):
            raise SystemExit("R23 forbids gameplay lua in %s:%d: %s" % (name, i, line))


def ensure_profile(path):
    if path.exists():
        shutil.rmtree(path)
    path.mkdir(parents=True)


def write_users(profile, name="Avery"):
    (Path(profile) / "users.txt").write_text(
        "choco3-users 1\ncurrent 0\n%s\t%s\n" % (name, name), encoding="utf-8"
    )


def write_prefs(profile, lines, name="Avery"):
    path = Path(profile) / "profiles" / name / "prefs.txt"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")


def seed_fresh(profile, name="Avery"):
    ensure_profile(profile)
    write_users(profile, name)


def seed_tokyo_ready(profile, level=0):
    ensure_profile(profile)
    write_users(profile)
    lines = [
        "_is_played\t1",
        "location00_is_played\t1",
        "location01_is_played\t1",
        "endornot\t0",
        "last_location\t1",
        "last_level\t%d" % max(0, level - 1),
        "last_score\t3200",
    ]
    for i in range(10):
        lines.append("location00level0%d\t1" % i)
    for i in range(level + 1):
        lines.append("location01level0%d\t1" % i)
    write_prefs(profile, lines)


def seed_frontier(profile, loc, lvl):
    ensure_profile(profile)
    write_users(profile)
    lines = [
        "_is_played\t1",
        "endornot\t0",
        "last_location\t%d" % loc,
        "last_level\t%d" % max(0, lvl - 1),
        "last_score\t1000",
    ]
    for L in range(loc + 1):
        lines.append("location0%d_is_played\t1" % L)
        end = 10 if L < loc else lvl
        for i in range(end):
            lines.append("location0%dlevel0%d\t1" % (L, i))
    write_prefs(profile, lines)


def find_r20_profile():
    if args.from_r20:
        p = args.from_r20.resolve()
        if (p / "profiles" / "Avery" / "prefs.txt").is_file():
            return p
        if (p / "campaign" / "profiles" / "Avery" / "prefs.txt").is_file():
            return p / "campaign"
        return None
    for candidate in (
        Path("work/r20/acceptance/campaign").resolve(),
        Path("work/r20/acceptance").resolve(),
    ):
        if (candidate / "profiles" / "Avery" / "prefs.txt").is_file():
            return candidate
    return None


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


def run(profile, steps, name, timeout, keep_profile=False, seed_fresh_name=None):
    assert_mouse_only_script(steps, name)
    if not keep_profile:
        if seed_fresh_name:
            seed_fresh(profile, seed_fresh_name)
        elif not Path(profile).exists():
            ensure_profile(profile)
    user = Path(profile)
    script = out / (name + ".script")
    log = out / (name + ".log")
    stdout = out / (name + ".stdout")
    script.write_text("\n".join(steps) + "\n", encoding="utf-8")
    cmd = [
        str(args.openconche.resolve()),
        "--game",
        "rachel",
        "--assets",
        str(assets),
        "--userdir",
        str(user),
        "--scale",
        "1",
        "--seed",
        "1",
        "--script",
        str(script),
        "--log",
        str(log),
        "--log-input",
    ]
    with stdout.open("w", encoding="utf-8") as out_f:
        proc = subprocess.run(
            cmd,
            timeout=_timeout(timeout),
            cwd=user,
            stdout=out_f,
            stderr=subprocess.STDOUT,
        )
    # Screenshots may land in cwd=user or the process CWD; gather both.
    for image in list(user.glob("*.png")) + list(Path.cwd().glob("%s*.png" % name)):
        if not image.is_file():
            continue
        dest = out / image.name
        if dest.exists() and dest.resolve() != image.resolve():
            dest = out / ("%s-%s" % (name, image.name))
        if image.resolve() != dest.resolve():
            image.replace(dest)
    text = log.read_text(encoding="utf-8", errors="replace") if log.is_file() else ""
    return text, log, proc.returncode


def boot_new_name(name="Avery"):
    return [
        "focus gained",
        "wait 7200",
        "expect-window nameedit 100",
        "type %s" % name,
        "expect-window enterok 100",
        "click 277 361",
        "wait 200",
    ]


def boot_returning():
    return ["focus gained", "wait 7200"]


# --- 1) Bamboo L1: Nirvana open/skip mid-day, then gong/Finish win --------------------------
bamboo_user = out / "user-bamboo"
bamboo_steps = (
    boot_new_name("Avery")
    + [
        "screenshot bamboo-menu.png",
        click(PLAY),
        "wait 17",
        "wait 1500",
        click(COMIC_SKIP),
        "wait 400",
        "screenshot bamboo-map.png",
        click(BAMBOO_L1),
        "expect-window prelevel 3000",
        "screenshot bamboo-prelevel.png",
        click(START),
        "wait 800",
        "screenshot bamboo-play.png",
        "wait 2500",
        click(C0),
        click(R4),
        "wait 2000",
        # Open Nirvana Room during first play (glow hotspot), then Skip via b_skip (needs hover for watch t=1).
        "screenshot bamboo-before-nirvana.png",
    ]
    + hover_press(NIRVANA_BAMBOO, hover_ms=250, hold_ms=120)
    + [
        "wait 600",
        "screenshot bamboo-nirvana.png",
    ]
    + hover_press(SKIP_NIRVANA, hover_ms=250, hold_ms=120)
    + [
        "wait 500",
        "screenshot bamboo-nirvana-skip.png",
        "wait 8000",
        click(GONG_BAMBOO),
        "wait 3000",
        click(C1),
        click(R2),
        "wait 6000",
        click(C2),
        click(R2),
        click(R4),
        "wait 5000",
        click(GONG_BAMBOO),
        "wait 8000",
        click(GONG_BAMBOO),
        "wait 500",
        click(FINISH),
        "wait 500",
        "expect-window result_level 8000",
        "screenshot bamboo-win.png",
        click(WIN_OK),
        "wait 800",
        "screenshot bamboo-map-after.png",
        "quit",
    ]
)
bamboo_text, bamboo_log, bamboo_rc = run(bamboo_user, bamboo_steps, "bamboo", 240)
require(bamboo_rc == 0, "bamboo exited %s" % bamboo_rc, bamboo_log)
forbid_errors(bamboo_text, bamboo_log)
require("[display] windowed, scale 1, logical 800x600" in bamboo_text, "not windowed", bamboo_log)
require("[input] mouse-down" in bamboo_text, "no pointer input", bamboo_log)
require("[rachel] win karma=" in bamboo_text and "nirvana=3/3" in bamboo_text, "bamboo L1 not won", bamboo_log)
require("[rachel] OnGongDown" in bamboo_text or "[audio] gong ->" in bamboo_text, "gong not via UI", bamboo_log)
require("[rachel] OnToNirvanaRoom" in bamboo_text, "nirvana room not opened via UI", bamboo_log)
require(
    "[rachel] OnSkipNirvana" in bamboo_text or "nirvana_room skip" in bamboo_text,
    "nirvana skip missing",
    bamboo_log,
)
covered.append("Bamboo L1 mouse win (gong/Finish) + Nirvana open/skip")

# --- 2) Tokyo build + serve ---------------------------------------------------------------
tokyo_user = out / "user-tokyo"
seed_tokyo_ready(tokyo_user, level=0)
tokyo_steps = (
    boot_returning()
    + [
        click(PLAY),
        "wait 800",
        "screenshot tokyo-map.png",
        click(TOKYO_L1),
        "expect-window prelevel 4000",
        "screenshot tokyo-prelevel.png",
        click(START),
        "wait 800",
        "screenshot tokyo-play.png",
    ]
    + hover_press(TAB_BUILD)
    + ["wait 700", "screenshot tokyo-build-tab.png"]
    + hover_press(PLATFORM_1X1)
    + ["wait 150", click(CELL0), "wait 200", "screenshot tokyo-platform-start.png", "wait 9000",
       "screenshot tokyo-platform-done.png"]
    + hover_press(TAB_BUILD)
    + ["wait 700"]
    + hover_press(ENERGY_TAB)
    + ["wait 250"]
    + hover_press(STATION_E2)
    + ["wait 150", click(CELL0), "wait 200", "screenshot tokyo-station-start.png", "wait 7000",
       "screenshot tokyo-station-done.png", "wait 6000", click(WAIT2), click(CELL0), "wait 500",
       "screenshot tokyo-served.png", "quit"]
)
tokyo_text, tokyo_log, tokyo_rc = run(tokyo_user, tokyo_steps, "tokyo-build", 120, keep_profile=True)
require(tokyo_rc == 0, "tokyo-build exited %s" % tokyo_rc, tokyo_log)
forbid_errors(tokyo_text, tokyo_log)
require("[rachel] OnClickBildTab" in tokyo_text, "BUILD tab click missing", tokyo_log)
require("[rachel] build platform" in tokyo_text or "[rachel] OnDownPlatformButton" in tokyo_text,
        "platform build missing", tokyo_log)
require("[rachel] build station E2" in tokyo_text or "[rachel] OnStationButtonDown E2" in tokyo_text,
        "E2 station build missing", tokyo_log)
require("[rachel] assign client" in tokyo_text and "E2" in tokyo_text,
        "Tokyo serve on built E2 missing", tokyo_log)
covered.append("Tokyo L1 BUILD tab + platform/E2/serve via UI")

# --- 3) Tokyo trauma / drink --------------------------------------------------------------
drink_user = out / "user-drink"
seed_tokyo_ready(drink_user, level=1)
drink_steps = (
    boot_returning()
    + [
        click(PLAY),
        "wait 800",
        click(TOKYO_L2),
        "expect-window prelevel 4000",
        click(START),
        "wait 800",
        "screenshot drink-play.png",
        # Ensure Hire strip is raised, hire assistant, then IMPROVE for drinks.
    ]
    + hover_press(TAB_HIRE)
    + ["wait 700"]
    + hover_press(HIRE_ASSISTANT)
    + ["wait 300", "screenshot drink-hire.png"]
    # Hire already raised the strip — Improve header sits ~94px higher.
    + hover_press(TAB_IMPROVE_RAISED)
    + ["wait 700", "screenshot drink-improve.png"]
    + hover_press(SOOTHERS_TAB)
    + ["wait 300"]
    + hover_press(WATER_BUY)
    + [
        "wait 300",
        "screenshot drink-water-buy.png",
        "wait 3500",
    ]
    # Close IMPROVE chrome so the in-world water_device is hittable.
    + hover_press(TAB_HIRE_RAISED)
    + [
        "wait 700",
        click(WAIT1),
        "wait 300",
    ]
    + hover_press(WATER_DEVICE_TOKYO, hover_ms=200, hold_ms=100)
    + [
        "wait 500",
        "screenshot drink-served.png",
        "wait 6000",
        "screenshot drink-trauma.png",
        "quit",
    ]
)
drink_text, drink_log, drink_rc = run(drink_user, drink_steps, "tokyo-drink", 120, keep_profile=True)
require(drink_rc == 0, "tokyo-drink exited %s" % drink_rc, drink_log)
forbid_errors(drink_text, drink_log)
if "[rachel] OnClickImproveTab" not in drink_text:
    blockers.append("Tokyo L2 IMPROVE tab click did not register")
else:
    covered.append("Tokyo L2 IMPROVE tab via UI")
if "[rachel] OnDrinkDown" not in drink_text and "[rachel] drink buy water" not in drink_text:
    blockers.append("Tokyo L2 water buy button unreachable / wrong coords")
else:
    covered.append("Tokyo L2 water buy via UI")
if "[rachel] drink order" not in drink_text and "[rachel] OnClickWaterDevice" not in drink_text:
    blockers.append("Tokyo L2 water device serve click did not register")
else:
    covered.append("Tokyo L2 water device serve via UI")
if "[rachel] assistant hire" not in drink_text and "[rachel] OnHireAssistant" not in drink_text:
    blockers.append("Tokyo L2 hire-assistant button unreachable / wrong coords")
else:
    covered.append("Tokyo L2 hire assistant via UI")
if "trauma" in drink_text:
    covered.append("Tokyo L2 trauma path observed under mouse play")
else:
    blockers.append("Tokyo L2 trauma marker not observed in mouse drink/hire run")

# --- 4) Map navigation + Trophy + Continue ------------------------------------------------
map_user = out / "user-map"
r20 = find_r20_profile()
if r20:
    copy_profile(r20, map_user)
    map_steps = boot_returning() + [
        click(PLAY),
        "wait 800",
        "screenshot map-nav.png",
        click(TROPHIES_MAP),
        "wait 600",
        "screenshot map-trophy.png",
        click(CLOSE),
        "wait 500",
        "screenshot map-after-trophy.png",
        click(map_dot(0, 0)),
        "wait 400",
        "screenshot map-probe-bamboo.png",
        click(CLOSE),
        "wait 300",
        click(map_dot(1, 0)),
        "wait 400",
        "screenshot map-probe-tokyo.png",
        click(CLOSE),
        "wait 300",
        click(map_dot(2, 0)),
        "wait 400",
        "screenshot map-probe-newage.png",
        click(CLOSE),
        "wait 300",
        click(map_dot(3, 0)),
        "wait 400",
        "screenshot map-probe-asian.png",
        click(CLOSE),
        "wait 300",
        click(map_dot(4, 0)),
        "wait 400",
        "screenshot map-probe-roman.png",
        click(CLOSE),
        "wait 300",
        click(CONTINUE),
        "wait 1500",
        "screenshot map-continue.png",
        "quit",
    ]
    map_text, map_log, map_rc = run(map_user, map_steps, "map-trophy", 90, keep_profile=True)
    require(map_rc == 0, "map-trophy exited %s" % map_rc, map_log)
    forbid_errors(map_text, map_log)
    require(
        "CanlTrophyRoomScreen" in map_text or "trophy room" in map_text.lower(),
        "Trophy Room not opened via map button",
        map_log,
    )
    covered.append("Map Trophy open/close via UI")
    if "OnLevelDown" in map_text or "pre_level" in map_text:
        covered.append("Map navigation clicked retreat dots (R20 save)")
    if "continue" in map_text.lower() or "OnBeginLevelFromPrefs" in map_text or "pre_level" in map_text:
        covered.append("Continue offered/used once from map")
else:
    skipped.append("Map/trophy/Continue probe skipped (no R20 campaign prefs; pass --from-r20)")

# --- 5) Short New Age / Asian / Roman open probes ----------------------------------------
for loc, tag in ((2, "newage"), (3, "asian"), (4, "roman")):
    user = out / ("user-%s" % tag)
    seed_frontier(user, loc, 0)
    steps = boot_returning() + [
        click(PLAY),
        "wait 800",
        "screenshot %s-map.png" % tag,
        click(map_dot(loc, 0)),
        "expect-window prelevel 4000",
        "screenshot %s-prelevel.png" % tag,
        click(START),
        "wait 800",
        "screenshot %s-play.png" % tag,
        "wait 1500",
        "quit",
    ]
    text, log, rc = run(user, steps, "probe-%s" % tag, 60, keep_profile=True)
    require(rc == 0, "%s probe exited %s" % (tag, rc), log)
    forbid_errors(text, log)
    require("[rachel] play location0%d level00" % loc in text, "%s L1 did not start" % tag, log)
    covered.append("%s L1 open via map mouse (short probe)" % tag.capitalize())

# --- Report -------------------------------------------------------------------------------
engine_sha = ""
try:
    engine_sha = subprocess.check_output(
        ["git", "-C", str(args.openconche.resolve().parent.parent), "rev-parse", "--short", "HEAD"],
        text=True,
    ).strip()
except Exception:
    engine_sha = "(unknown)"

report = []
report.append("# R23 mouse-only acceptance")
report.append("")
report.append("- Engine binary: `%s`" % args.openconche)
report.append("- Engine SHA (repo of binary): `%s`" % engine_sha)
report.append("- Mode: windowed scale-1, pointer scripts only (banned gameplay `lua` scanned)")
report.append("")
report.append("## Covered")
for item in covered:
    report.append("- %s" % item)
report.append("")
report.append("## Not covered / skipped")
report.append(
    "- Full Codex matrix B (days 1/5/10 × five retreats) — deep Bamboo + Tokyo paths; other retreats are open-only probes."
)
report.append("- Human campaign C / 50-GOLD completionist.")
report.append("- Nirvana Room cushion solve — skip path covered; solve left for human B.")
report.append("- Menu Trophy button (map Trophy covered).")
for item in skipped:
    report.append("- %s" % item)
report.append("")
report.append("## Blockers")
if blockers:
    for item in blockers:
        report.append("- %s" % item)
else:
    report.append("- None observed in the automated mouse paths that completed.")
report.append("")
report.append("## Engine fixes landed with R23")
report.append(
    "- HUD tabs: only the open Hire/Build/Improvements body draws and receives hits (closed tabs kept leaking Upgrade lanterns over Build)."
)
report.append(
    "- Scene objects with declared states but no `st=` now default to `up`/`normal` so hire +/- hover chains work under ordinary mouse input."
)
report.append(
    "- Scene verbs `setStateIfTag` / `setStateIfnTag` (compare `SceneObject::t`) so NirvanaRoom mouse-out and drink/furniture scripts stop lua-erroring."
)
report.append(
    "- HUD tab hit-test: open Hire/Build/Improvements chrome no longer steals clicks on closed sibling tab headers."
)
report.append("")
report.append("## Residuals")
report.append("- Human matrix B playtest across sample days; then C / R24 regression.")
report.append("- Lifetime trophy counters still untracked (R22 AWARDS.md).")
report.append("- R19 anim polish still deferred unless a mouse path is blocked.")
(out / "SUMMARY.md").write_text("\n".join(report) + "\n", encoding="utf-8")
(out / "BLOCKERS.md").write_text(
    "# R23 blockers\n\n"
    + (("\n".join("- %s" % b for b in blockers) + "\n") if blockers else "- (none)\n"),
    encoding="utf-8",
)

if blockers:
    print("R23 DONE WITH BLOCKERS (%d)" % len(blockers))
    for b in blockers:
        print("  -", b)
else:
    print("R23 OK")
print("  evidence:", out)
print("  summary:", out / "SUMMARY.md")
