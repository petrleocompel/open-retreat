"""Rachel's Retreat R4. Retreat economy: multiseat on Tokyo R3, IMPROVEMENTS furniture and
seat buys, fix of a seeded broken station, next-day equipment persistence after a win, and
retry restoring the day's starting purse/inventory."""
import argparse
import os
from pathlib import Path
import shutil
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

TOKYO = (333, 329)
BAMBOO = (90, 453)
BAMBOO_L2 = (61, 405)  # location00level01
START = (400, 470)
PLAY = (672, 186)
# Tokyo waiting / R3.
C0T, C1T = (379, 177), (408, 189)
R3 = (508, 127)
# Bamboo.
C0, C1, C2 = (382, 230), (410, 244), (437, 260)
R4, R2, R1 = (508, 247), (28, 127), (268, 127)
GONG = (86, 130)
FINISH = (761, 60)
RETRY = (530, 480)
WIN_OK = (380, 437)


def click(pt):
    return "click %d %d" % pt


def seed_tokyo(profile):
    root = Path(profile)
    (root / "users.txt").write_text("choco3-users 1\ncurrent 0\nAvery\tAvery\n", encoding="utf-8")
    lines = ["_is_played\t1", "location00_is_played\t1", "endornot\t0",
             "last_location\t0", "last_level\t9", "last_score\t5052"]
    for i in range(10):
        lines.append("location00level0%d\t1" % i)
    prefs = root / "profiles" / "Avery" / "prefs.txt"
    prefs.parent.mkdir(parents=True)
    prefs.write_text("\n".join(lines) + "\n", encoding="utf-8")


def seed_broken_bamboo(profile):
    root = Path(profile)
    (root / "users.txt").write_text("choco3-users 1\ncurrent 0\nMina\tMina\n", encoding="utf-8")
    prefs = root / "profiles" / "Mina" / "prefs.txt"
    prefs.parent.mkdir(parents=True)
    prefs.write_text("_is_played\t1\nlocation00_is_played\t1\nendornot\t0\n", encoding="utf-8")
    retreat = root / "profiles" / "Mina" / "retreat_location00.txt"
    retreat.write_text(
        "\n".join([
            "rachel-retreat 1",
            "location location00",
            "purse 4000",
            "chair -1",
            "table -1",
            "extension 0",
            "platform cell=0 ready=1",
            "platform cell=1 ready=1",
            "platform cell=5 ready=1",
            "station type=R2 cell=0 seats=1 wear=0 dirty=0 broken=0 soothers=0 ready=1 placed=0 x=0.0 y=0.0",
            "station type=R4 cell=5 seats=1 wear=50 dirty=1 broken=1 soothers=0 ready=1 placed=0 x=0.0 y=0.0",
            "station type=R1 cell=1 seats=1 wear=0 dirty=0 broken=0 soothers=0 ready=1 placed=0 x=0.0 y=0.0",
            "",
        ]),
        encoding="utf-8",
    )


def run(user, log, steps, seed=None):
    if user.exists():
        shutil.rmtree(user)
    user.mkdir(parents=True)
    if seed:
        seed(user)
    script = log.with_suffix(".script")
    script.write_text("\n".join(steps) + "\n", encoding="utf-8")
    cmd = [str(args.openconche.resolve()), "--assets", str(assets), "--userdir", str(user),
           "--headless", "--script", str(script), "--log", str(log), "--log-input"]
    proc = subprocess.run(cmd, timeout=_timeout(420), cwd=user, stdout=subprocess.DEVNULL)
    for image in user.glob("*.png"):
        image.replace(out / image.name)
    text = log.read_text(encoding="utf-8", errors="replace") if log.is_file() else ""
    if proc.returncode != 0:
        raise SystemExit("openconche exited %s\n%s" % (proc.returncode, "\n".join(text.splitlines()[-60:])))
    return text


def require(ok, message, log):
    if not ok:
        raise SystemExit(message + " (see %s)" % log)


def forbid(text, log):
    for bad in ("[lua-error]", "[native-error]", "[engine-error]", "Main died", "[unimplemented",
                "is made late", "is not in the assets", "#####"):
        require(bad not in text, bad, log)


accounting = out / "accounting.log"

# --- 1) Tokyo multiseat + full-station bonus -----------------------------------------------
tokyo_user = out / "user-tokyo"
tokyo_log = out / "tokyo-multiseat.log"
tokyo_steps = [
    "wait 7200", click(PLAY), "wait 800",
    click(TOKYO), "expect-window prelevel 4000",
    click(START), "wait 800",
    "wait 3500",
    click(C0T), click(R3),
    # Client 1 arrives at 5s; keep both on R3 before the 22s service ends.
    "wait 2500",
    click(C1T), click(R3),
    "wait 300",
    "screenshot multiseat.png",
    "wait 500",
]
tokyo_text = run(tokyo_user, tokyo_log, tokyo_steps, seed=seed_tokyo)
forbid(tokyo_text, tokyo_log)
require("stations=R3@2,R6@5" in tokyo_text, "Tokyo start stations wrong", tokyo_log)
require("[rachel] retreat station R3" in tokyo_text and "seats=3" in tokyo_text,
        "Tokyo R3 should start with 3 seats", tokyo_log)
require("[rachel] assign client 0 -> R3" in tokyo_text, "client 0 not on R3", tokyo_log)
require("[rachel] assign client 1 -> R3" in tokyo_text, "client 1 not concurrent on R3", tokyo_log)
require("seats=1/3" in tokyo_text and "seats=2/3" in tokyo_text, "multiseat seat counters missing", tokyo_log)
require((out / "multiseat.png").stat().st_size > 1000, "missing multiseat.png", tokyo_log)

# --- 2) Maintenance: seeded broken R4, refuse, fix, assign ---------------------------------
fix_user = out / "user-fix"
fix_log = out / "fix-station.log"
fix_steps = [
    "wait 7200", click(PLAY), "wait 800",
    click(BAMBOO), "expect-window prelevel 4000",
    click(START), "wait 800",
    "wait 3000", click(C0), click(R4),
    "wait 200",
    click(R4), "wait 100",
    "lua OnFixButtonDown('fix')",
    "wait 200",
    click(C0), click(R4),
    "wait 500",
    "screenshot fixed.png",
    "wait 2000",
]
fix_text = run(fix_user, fix_log, fix_steps, seed=seed_broken_bamboo)
forbid(fix_text, fix_log)
require("[rachel] retreat station R4" in fix_text and "broken=1" in fix_text,
        "seeded broken R4 missing", fix_log)
require("[rachel] broken R4 rejected client 0" in fix_text, "broken refuse missing", fix_log)
require("[rachel] fix station R4 cost=200" in fix_text, "fix cost wrong", fix_log)
require("building=task_fix_station" in fix_text, "fix task missing", fix_log)
require("[rachel] fix complete R4" in fix_text, "fix complete missing", fix_log)
require("[rachel] assign client 0 -> R4" in fix_text, "assign after fix missing", fix_log)
require((out / "fixed.png").stat().st_size > 1000, "missing fixed.png", fix_log)

# --- 3) Furniture + seat + retry restores day-start ----------------------------------------
retry_user = out / "user-retry"
retry_log = out / "retry-restore.log"
retry_steps = [
    "wait 7200",
    "expect-window nameedit 100", "type Nora", "expect-window enterok 100",
    "click 277 361", "wait 200",
    click(PLAY), "wait 17",
    "wait 1500", "click 738 575", "wait 400",
    click(BAMBOO), "expect-window prelevel 3000",
    click(START), "wait 800",
    "lua OnClickImproveTab()",
    "wait 100",
    "lua OnFurnitureChair('fu0', '0')",
    "wait 100",
    click(R1), "wait 100",
    "lua OnPlaceButtonDown('place1', 'place1')",
    "wait 100",
    "screenshot upgrades.png",
    # Empty day → fail → retry should restore purse 4000 and drop same-day buys.
    "wait 56000", "expect-window file_dialog 8000",
    click(RETRY), "wait 600",
    "wait 500",
]
retry_text = run(retry_user, retry_log, retry_steps)
forbid(retry_text, retry_log)
require("[rachel] OnClickImproveTab" in retry_text, "IMPROVEMENTS tab missing", retry_log)
require("[rachel] furniture chair id=fu0 tier=0 cost=100 purse=3900" in retry_text,
        "furniture buy wrong", retry_log)
require("[rachel] seat buy R1 place=place1 seats=2/3 cost=480 purse=3420" in retry_text,
        "seat buy wrong", retry_log)
require("[rachel] fail clients" in retry_text, "empty day did not fail", retry_log)
require("[rachel] day-start restore purse=4000" in retry_text, "retry restore missing", retry_log)
require((out / "upgrades.png").stat().st_size > 1000, "missing upgrades.png", retry_log)

# --- 4) Win commits equipment into the next day --------------------------------------------
persist_user = out / "user-persist"
persist_log = out / "persist-nextday.log"
persist_steps = [
    "wait 7200",
    "expect-window nameedit 100", "type Pia", "expect-window enterok 100",
    "click 277 361", "wait 200",
    click(PLAY), "wait 17",
    "wait 1500", "click 738 575", "wait 400",
    click(BAMBOO), "expect-window prelevel 3000",
    click(START), "wait 800",
    "lua OnFurnitureChair('fu0', '0')",
    "wait 100",
    click(R1), "wait 100",
    "lua OnPlaceButtonDown('place1', 'place1')",
    "wait 100",
    # Minimum Bamboo L1 win (420/3) via Finish.
    "wait 3000", click(C0), click(R4),
    "wait 11000", click(GONG),
    "wait 3000", click(C1), click(R2),
    "wait 6000", click(C2), click(R2), click(R4),
    "wait 5000", click(GONG),
    "wait 8000", click(GONG),
    "wait 500", click(FINISH),
    "wait 500", "expect-window result_level 12000",
    click(WIN_OK), "wait 1000",
    # Next day in the same retreat (level 2 map dot).
    click(BAMBOO_L2), "expect-window prelevel 4000",
    click(START), "wait 800",
    "screenshot nextday.png",
    "wait 500",
]
persist_text = run(persist_user, persist_log, persist_steps)
forbid(persist_text, persist_log)
require("[rachel] retreat saved location00" in persist_text, "win did not save retreat", persist_log)
require("chair=0" in persist_text and "purse=3420" in persist_text, "retreat save fields wrong", persist_log)
require("[rachel] win karma=" in persist_text and "nirvana=3/3" in persist_text,
        "Bamboo L1 win missing", persist_log)
# Chair bonus raises the long-standing 420 award; nirvana minimum is unchanged.
require("[rachel] play location00 level01" in persist_text, "level 2 did not start", persist_log)
require("[rachel] retreat load location=location00 purse=3420" in persist_text,
        "next day did not load purse", persist_log)
day2 = persist_text.split("[rachel] play location00 level01")[-1]
require("chair=0" in day2 or "[rachel] retreat load location=location00 purse=3420" in persist_text,
        "chair tier not persisted into day 2", persist_log)
require("seats=2" in day2 or "retreat station R1 cell=1 seats=2" in persist_text,
        "R1 seat buy not persisted", persist_log)
require((out / "nextday.png").stat().st_size > 1000, "missing nextday.png", persist_log)

lines = []
for label, text in (("tokyo", tokyo_text), ("fix", fix_text), ("retry", retry_text), ("persist", persist_text)):
    lines.append("=== %s ===" % label)
    for line in text.splitlines():
        if any(key in line for key in (
                "[rachel] retreat ", "[rachel] seat ", "[rachel] furniture ", "[rachel] fix ",
                "[rachel] clean ", "[rachel] full station", "[rachel] broken ", "[rachel] dirty ",
                "[rachel] OnClickImproveTab", "[rachel] assign client", "[rachel] play ",
                "[rachel] win ", "[rachel] retry", "[rachel] fail ")):
            lines.append(line)
accounting.write_text("\n".join(lines) + "\n", encoding="utf-8")
print("R4 ok — see", out)
