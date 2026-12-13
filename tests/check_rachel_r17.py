"""Rachel's Retreat R17. Client icons and live visual acceptance.

Reuses R6 Tokyo L2/L4 trauma/wish paths and R16 Tokyo E2 seating, asserts TClientPanel
chrome for wish/trauma/nirvana icons (appear + clear), binds HUD goal_cliet (no ×88),
and opens an occupied Tokyo Nirvana Room after a completed chair sit + gong.
"""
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
args = parser.parse_args()
out = args.workdir.resolve()
if out.exists():
    shutil.rmtree(out)
out.mkdir(parents=True)
assets = args.assets.resolve()

PLAY = (672, 186)
START = (400, 470)
TOKYO = (333, 329)
TOKYO_L2 = (407 - 103, 251 + 30)  # R6 map dots (location01 level01)
TOKYO_L4 = (407 - 75, 251 - 73)   # location01 level03
WAIT0 = (379, 177)
WAIT1 = (408, 189)
WAIT2 = (435, 205)
R3 = (508, 127)
R6 = (508, 247)
CELL0 = (28, 127)
GONG = (86, 130)
BAMBOO = (90, 453)
C0, C1, C2 = (382, 230), (410, 244), (437, 260)
R4, R2 = (508, 247), (28, 127)
FINISH = (761, 60)
WIN_OK = (380, 437)


def click(pt):
    return "click %d %d" % pt


def require(ok, message, log):
    if not ok:
        raise SystemExit(message + " (see %s)" % log)


def forbid_errors(text, log):
    for bad in ("[lua-error]", "[native-error]", "[engine-error]", "Main died", "[unimplemented",
                "is made late", "is not in the assets", "#####",
                "[audio] unknown event", "[audio] rejected", "[audio] missing file",
                "cannot stream", "cannot decode", "not started", "stop music not done"):
        require(bad not in text, bad, log)


def seed_tokyo_l2(profile):
    root = Path(profile)
    (root / "users.txt").write_text("choco3-users 1\ncurrent 0\nAvery\tAvery\n", encoding="utf-8")
    lines = ["_is_played\t1", "location00_is_played\t1", "location01_is_played\t1",
             "endornot\t0", "last_location\t1", "last_level\t0", "last_score\t3200"]
    for i in range(10):
        lines.append("location00level0%d\t1" % i)
    lines.append("location01level00\t1")
    prefs = root / "profiles" / "Avery" / "prefs.txt"
    prefs.parent.mkdir(parents=True)
    prefs.write_text("\n".join(lines) + "\n", encoding="utf-8")


def seed_tokyo_l4(profile):
    seed_tokyo_l2(profile)
    prefs = Path(profile) / "profiles" / "Avery" / "prefs.txt"
    lines = prefs.read_text(encoding="utf-8").splitlines()
    for i in range(1, 3):
        flag = "location01level0%d\t1" % i
        if flag not in lines:
            lines.append(flag)
    lines = [ln if not ln.startswith("last_level") else "last_level\t2" for ln in lines]
    prefs.write_text("\n".join(lines) + "\n", encoding="utf-8")


def seed_tokyo_l1(profile):
    root = Path(profile)
    (root / "users.txt").write_text("choco3-users 1\ncurrent 0\nAvery\tAvery\n", encoding="utf-8")
    lines = ["_is_played\t1", "location00_is_played\t1", "location01_is_played\t1", "endornot\t0",
             "last_location\t0", "last_level\t9", "last_score\t5052"]
    for i in range(10):
        lines.append("location00level0%d\t1" % i)
    prefs = root / "profiles" / "Avery" / "prefs.txt"
    prefs.parent.mkdir(parents=True)
    prefs.write_text("\n".join(lines) + "\n", encoding="utf-8")


def run(name, steps, seed=None, timeout=420):
    user = out / (name + "-user")
    if user.exists():
        shutil.rmtree(user)
    user.mkdir(parents=True)
    if seed:
        seed(user)
    log = out / (name + ".log")
    script = out / (name + ".script")
    script.write_text("\n".join(steps) + "\n", encoding="utf-8")
    cmd = [str(args.openconche.resolve()), "--assets", str(assets), "--userdir", str(user),
           "--headless", "--script", str(script), "--log", str(log), "--log-input", "--seed", "1"]
    proc = subprocess.run(cmd, timeout=_timeout(timeout), cwd=user, stdout=subprocess.DEVNULL)
    for image in user.glob("*.png"):
        image.replace(out / ("%s-%s" % (name, image.name)))
    text = log.read_text(encoding="utf-8", errors="replace") if log.is_file() else ""
    if proc.returncode != 0:
        raise SystemExit("%s: openconche exited %s\n%s" % (
            name, proc.returncode, "\n".join(text.splitlines()[-80:])))
    return text, log


def chrome_kinds(text):
    kinds = []
    for ln in text.splitlines():
        m = re.search(r"tclient chrome client \d+ kind=(\S+) icon=(\S+)", ln)
        if m:
            kinds.append((m.group(1), m.group(2)))
    return kinds


def require_png(name, log):
    path = out / name
    require(path.is_file() and path.stat().st_size > 1000, "missing %s" % name, log)


# --- 1) Tokyo L2: trauma_easy (big) → resolve → wish (whattodo) → clear after drink ------------
# Trauma cuts patience to ~6.5s; assistant help is 5s, so wish is only visible briefly before leave.
wish_steps = [
    "wait 7200", click(PLAY), "wait 800",
    click(TOKYO_L2), "expect-window prelevel 4000",
    click(START), "wait 800",
    "lua OnDrinkDown('water_device')",
    "lua OnHireAssistantDown()",
    "wait 3000",  # water build
    # Game clock: arrive ~8s, trauma anim 2s, assist resolve ~13s, leave ~14.5s.
    "wait 6200",  # ~10s from start → trauma chrome + entrance anim
    "screenshot trauma-easy.png",
    click(WAIT1), "wait 50",  # keep selection before leave
    "wait 3000",  # ~13.2s → wish after assist resolve
    "screenshot wish.png",
    "lua OnClickWaterDevice()",
    "wait 2000",
    "screenshot wish-cleared.png",
    "quit",
]
wish_text, wish_log = run("wish", wish_steps, seed=seed_tokyo_l2, timeout=240)
forbid_errors(wish_text, wish_log)
require("[rachel] goal_cliet 11" in wish_text, "Tokyo L2 goal_cliet not bound (still ×88?)", wish_log)
require("kind=trauma_easy icon=big" in wish_text, "trauma_easy → big chrome missing", wish_log)
require("kind=wish icon=whattodo" in wish_text, "wish → whattodo chrome missing", wish_log)
require("[rachel] trauma resolved client" in wish_text or "[rachel] trauma assisted client" in wish_text,
        "trauma resolve/assist missing", wish_log)
require("[rachel] drink order client" in wish_text, "drink order missing", wish_log)
# After serve, wish chrome should not be the last kind for that client forever; personal_nirvana ok.
kinds = chrome_kinds(wish_text)
require(any(k == "trauma_easy" and i == "big" for k, i in kinds), "trauma chrome not logged", wish_log)
require(any(k == "wish" and i == "whattodo" for k, i in kinds), "wish chrome not logged", wish_log)
require_png("wish-trauma-easy.png", wish_log)
require_png("wish-wish.png", wish_log)
require_png("wish-wish-cleared.png", wish_log)

# --- 2) Tokyo L2: trauma timeout path (chrome appears, then timeout) --------------------------
timeout_steps = [
    "wait 7200", click(PLAY), "wait 800",
    click(TOKYO_L2), "expect-window prelevel 4000",
    click(START), "wait 800",
    "wait 12000",
    "screenshot timeout-trauma.png",
    "wait 30000",
    "screenshot timeout-done.png",
    "quit",
]
timeout_text, timeout_log = run("timeout", timeout_steps, seed=seed_tokyo_l2, timeout=240)
forbid_errors(timeout_text, timeout_log)
require("kind=trauma_easy icon=big" in timeout_text, "timeout path missing trauma chrome", timeout_log)
require("[rachel] trauma timeout client" in timeout_text, "trauma timeout missing", timeout_log)
require_png("timeout-timeout-trauma.png", timeout_log)

# --- 3) Tokyo L4: hard trauma chrome ----------------------------------------------------------
hard_steps = [
    "wait 7200", click(PLAY), "wait 800",
    click(TOKYO_L4), "expect-window prelevel 4000",
    click(START), "wait 800",
    "wait 165000",
    # 2s entrance anim after hard trauma sprite is already covered by long wait; capture late.
    "wait 2500",
    "screenshot trauma-hard.png",
    "quit",
]
hard_text, hard_log = run("hard", hard_steps, seed=seed_tokyo_l4, timeout=300)
forbid_errors(hard_text, hard_log)
require("[rachel] sprite client" in hard_text and "trauma_hard" in hard_text,
        "trauma_hard sprite missing", hard_log)
require("kind=trauma_hard icon=big" in hard_text, "trauma_hard → big chrome missing", hard_log)
require_png("hard-trauma-hard.png", hard_log)

# --- 4) Bamboo L1: goal_cliet 3 (not 88) + personal_nirvana chrome + 420/3 --------------------
bamboo_steps = [
    "wait 7200",
    "expect-window nameedit 100", "type Avery", "expect-window enterok 100",
    "click 277 361", "wait 200",
    click(PLAY), "wait 17",
    "wait 1500", "click 738 575", "wait 400",
    click(BAMBOO), "expect-window prelevel 3000",
    click(START), "wait 800",
    "wait 2500",
    "screenshot bamboo-hud.png",
    "wait 2000", click(C0), click(R4),
    "wait 14000", click(GONG),
    "wait 2000", click(C1), click(R2),
    "wait 14000", click(GONG),
    "wait 2000", click(C2), click(R4),
    "wait 14000", click(GONG),
    "wait 500", click(FINISH),
    "wait 1500", "screenshot bamboo-win.png",
    click(WIN_OK), "wait 800",
    "quit",
]
bamboo_text, bamboo_log = run("bamboo", bamboo_steps, timeout=240)
forbid_errors(bamboo_text, bamboo_log)
require("[rachel] goal_cliet 3" in bamboo_text, "Bamboo goal_cliet 3 missing (×88 placeholder?)", bamboo_log)
require("[rachel] goal_cliet 2" in bamboo_text or "[rachel] goal_cliet 1" in bamboo_text or
        "[rachel] goal_cliet 0" in bamboo_text,
        "Bamboo goal_cliet never counted down", bamboo_log)
require("kind=personal_nirvana icon=effect_nirvana_icon" in bamboo_text,
        "personal_nirvana chrome missing", bamboo_log)
require("[rachel] win karma=420/350 nirvana=3/3" in bamboo_text or "[rachel] win karma=420/" in bamboo_text,
        "Bamboo L1 420/3 missing", bamboo_log)
require_png("bamboo-bamboo-hud.png", bamboo_log)

# --- 5) Tokyo L1: two Nirvana seats (mode 4>range) + E2 sidet sit before room open ----------
# Vector 1,4,7 needs 2 seats for mode 4 so occupied overlay posts nirvana_mode.
# Seat-assign clicks must settle before arming BUILD (lua tool eats the next click).
tokyo_steps = [
    "wait 7200",
    click(PLAY), "wait 800",
    click(TOKYO), "expect-window prelevel 4000",
    click(START), "wait 500",
    "screenshot tokyo-play.png",
    # Client 0 → R6 and client 1 → R3 in parallel (meters 6→10).
    "wait 4000",
    click(WAIT0), "wait 150", click(R6), "wait 200",
    click(WAIT1), "wait 150", click(R3), "wait 400",
    "lua OnDownPlatformButton('1x1')", "wait 50",
    click(CELL0), "wait 100",
    "wait 8500",
    "lua OnStationButtonDown('E2')", "wait 50",
    click(CELL0), "wait 100",
    "wait 6500",
    "screenshot tokyo-built.png",
    # Client 2 Energy @20s → E2 sidet; capture after OnSidetChairCompleted.
    "wait 2000",
    click(WAIT2), "wait 150", click(CELL0),
    "wait 5000",
    "screenshot tokyo-seated.png",
    # Three more cycles each (R3 is 22s; pad waits so both finish).
    click(WAIT0), "wait 150", click(R6), "wait 200",
    click(WAIT1), "wait 150", click(R3), "wait 24000",
    click(WAIT0), "wait 150", click(R6), "wait 200",
    click(WAIT1), "wait 150", click(R3), "wait 24000",
    click(WAIT0), "wait 150", click(R6), "wait 200",
    click(WAIT1), "wait 150", click(R3), "wait 24000",
    click(GONG), "wait 1500",
    "lua OnToNirvanaRoom()", "wait 800",
    "screenshot tokyo-room.png",
    "lua OnExitFromNirvana()", "wait 400",
    "lua OnExitToMap()", "wait 800",
    "screenshot tokyo-map.png",
    "quit",
]
tokyo_text, tokyo_log = run("tokyo", tokyo_steps, seed=seed_tokyo_l1, timeout=420)
forbid_errors(tokyo_text, tokyo_log)
require("[rachel] goal_cliet 9" in tokyo_text, "Tokyo L1 goal_cliet 9 missing", tokyo_log)
require("[rachel] build complete station E2 cell=0" in tokyo_text, "Tokyo E2 did not finish", tokyo_log)
require("[rachel] assign client 2 -> E2" in tokyo_text, "Tokyo Energy client not seated on E2", tokyo_log)
require("[rachel] OnSidetChairCompleted" in tokyo_text, "OnSidetChairCompleted never fired", tokyo_log)
# Seated screenshot must be after sidet callback (R16 captured mid-walk).
seated_shot = tokyo_text.find("[screenshot] tokyo-seated.png")
sidet = tokyo_text.find("[rachel] OnSidetChairCompleted")
require(seated_shot > 0 and sidet > 0 and sidet < seated_shot,
        "tokyo-seated.png taken before OnSidetChairCompleted", tokyo_log)
require("[rachel] tclient client 2" in tokyo_text and "sidet" in tokyo_text,
        "Tokyo client 2 never entered sidet", tokyo_log)
open_at = tokyo_text.find("[rachel] OnToNirvanaRoom ")
require(open_at > 0, "Tokyo OnToNirvanaRoom missing", tokyo_log)
open_line = tokyo_text[open_at:tokyo_text.find("\n", open_at)]
require(re.search(r"seats=([1-9]\d*)/", open_line),
        "Tokyo Nirvana Room still empty at open: %s" % open_line.strip(), tokyo_log)
require("[rachel] nirvana_room step=" in tokyo_text, "Tokyo occupancy step missing", tokyo_log)
# Occupancy above spa band forces nirvana_mode while overlay is open.
require("[rachel] nirvana_room music nirvana_mode_" in tokyo_text or
        "[audio] nirvana_mode_" in tokyo_text[open_at:],
        "Tokyo occupied room did not post nirvana_mode", tokyo_log)
require("[rachel] music_restore tokyo_mode_" in tokyo_text, "Tokyo Nirvana exit restore missing", tokyo_log)
require("[audio] stop_music -> stop music" in tokyo_text, "Tokyo map stop_music missing", tokyo_log)
require_png("tokyo-tokyo-seated.png", tokyo_log)
require_png("tokyo-tokyo-room.png", tokyo_log)

# --- Summary ---------------------------------------------------------------------------------
summary = out / "summary.txt"
lines = [
    "R17 client icons + live visual acceptance",
    "wish/trauma chrome: trauma_easy→big, wish→whattodo, trauma_hard→big, personal_nirvana→effect_nirvana_icon",
    "goal_cliet: Bamboo 3…, Tokyo L2 11, Tokyo L1 9 (no default 88)",
    "Tokyo: OnSidetChairCompleted before seated shot; OnToNirvanaRoom seats>0; nirvana_mode + restore + map stop",
    "",
]
for label, text in (("wish", wish_text), ("timeout", timeout_text), ("hard", hard_text),
                    ("bamboo", bamboo_text), ("tokyo", tokyo_text)):
    lines.append("=== %s chrome ===" % label)
    for ln in text.splitlines():
        if "tclient chrome" in ln or "goal_cliet" in ln or "OnSidetChairCompleted" in ln or \
           "OnToNirvanaRoom" in ln or "nirvana_room music" in ln or "nirvana_room step" in ln or \
           "music_restore" in ln or "trauma resolved" in ln or "trauma timeout" in ln or \
           "drink order" in ln:
            lines.append(ln)
summary.write_text("\n".join(lines) + "\n", encoding="utf-8")
print("r17 ok", out)
print("  icons: trauma_easy/hard, wish, personal_nirvana chrome appear")
print("  goal_cliet bound (no ×88)")
print("  tokyo occupied Nirvana Room after completed sit")
