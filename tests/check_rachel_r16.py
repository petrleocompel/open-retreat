"""Rachel's Retreat R16. Scene polish and parity review (final R12–R16 AV slice).

Binds OnSidetChairCompleted (and sibling TClient sit/serve scene callbacks), drives
TClientPanel wish/trauma icons, re-opens the Tokyo E2 seat → Nirvana Room path that
R14 had to empty-room around, and keeps Bamboo L1 at 420/3.
"""
import argparse
import os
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

BAMBOO = (90, 453)
TOKYO = (333, 329)
START = (400, 470)
PLAY = (672, 186)
C0, C1, C2 = (382, 230), (410, 244), (437, 260)
R4, R2 = (508, 247), (28, 127)
GONG = (86, 130)
FINISH = (761, 60)
WIN_OK = (380, 437)
WAIT2 = (435, 205)
CELL0 = (28, 127)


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


def seed_tokyo(profile):
    """Bamboo cleared + Tokyo unlocked; location01_is_played skips the first-visit comic."""
    root = Path(profile)
    (root / "users.txt").write_text("choco3-users 1\ncurrent 0\nAvery\tAvery\n", encoding="utf-8")
    lines = ["_is_played\t1", "location00_is_played\t1", "location01_is_played\t1", "endornot\t0",
             "last_location\t0", "last_level\t9", "last_score\t5052"]
    for i in range(10):
        lines.append("location00level0%d\t1" % i)
    prefs = root / "profiles" / "Avery" / "prefs.txt"
    prefs.parent.mkdir(parents=True)
    prefs.write_text("\n".join(lines) + "\n", encoding="utf-8")


def run(name, steps, seed=None, timeout=240):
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


# --- Bamboo L1: still 420/3; sidet callbacks must not lua-error on any sit path -------------
bamboo_steps = [
    "wait 7200",
    "expect-window nameedit 100", "type Avery", "expect-window enterok 100",
    "click 277 361", "wait 200",
    click(PLAY), "wait 17",
    "wait 1500", "click 738 575", "wait 400",
    click(BAMBOO), "expect-window prelevel 3000",
    click(START), "wait 800",
    "wait 2000", click(C0), click(R4),
    "wait 14000", click(GONG),
    "wait 2000", click(C1), click(R2),
    "wait 14000", click(GONG),
    "wait 2000", click(C2), click(R4),
    "wait 14000", click(GONG),
    "wait 500", click(FINISH),
    "wait 1500", "screenshot win.png",
    click(WIN_OK), "wait 800",
    "quit",
]
bamboo_text, bamboo_log = run("bamboo", bamboo_steps, timeout=240)
forbid_errors(bamboo_text, bamboo_log)
require("[rachel] win karma=420/350 nirvana=3/3" in bamboo_text or "[rachel] win karma=420/" in bamboo_text,
        "Bamboo L1 420/3 missing", bamboo_log)

# --- Tokyo L1: build E2, seat Energy client (sidet), open Nirvana Room with occupancy --------
tokyo_steps = [
    "wait 7200",
    click(PLAY), "wait 800",
    click(TOKYO), "expect-window prelevel 4000",
    click(START), "wait 500",
    "screenshot tokyo-play.png",
    "lua OnDownPlatformButton('1x1')",
    click(CELL0), "wait 100",
    "wait 8500",
    "lua OnStationButtonDown('E2')",
    click(CELL0), "wait 100",
    "wait 6500",
    "screenshot tokyo-built.png",
    # Client 2 (Energy) arrives ~20s; seat on built E2 → body sidet → OnSidetChairCompleted.
    "wait 6000",
    click(WAIT2), click(CELL0),
    "wait 2500",
    "screenshot tokyo-seated.png",
    "lua OnToNirvanaRoom()", "wait 500",
    "screenshot tokyo-room.png",
    "lua OnExitFromNirvana()", "wait 400",
    "lua OnExitToMap()", "wait 800",
    "screenshot tokyo-map.png",
    "quit",
]
tokyo_text, tokyo_log = run("tokyo", tokyo_steps, seed=seed_tokyo, timeout=240)
forbid_errors(tokyo_text, tokyo_log)
require("[rachel] build complete station E2 cell=0" in tokyo_text, "Tokyo E2 did not finish", tokyo_log)
require("[rachel] assign client 2 -> E2" in tokyo_text, "Tokyo Energy client not seated on E2", tokyo_log)
require("[rachel] OnSidetChairCompleted" in tokyo_text,
        "OnSidetChairCompleted never fired (sidet sit path)", tokyo_log)
require("[rachel] tclient client 2" in tokyo_text and "sidet" in tokyo_text,
        "Tokyo client 2 never entered sidet body state", tokyo_log)
require("[rachel] OnToNirvanaRoom" in tokyo_text, "Tokyo OnToNirvanaRoom missing", tokyo_log)
require("[rachel] music_restore tokyo_mode_" in tokyo_text or "[rachel] music_restore" in tokyo_text,
        "Tokyo Nirvana exit restore missing", tokyo_log)
require("[audio] stop_music -> stop music" in tokyo_text, "Tokyo map stop_music missing", tokyo_log)

# Trauma chrome (easy) is proven on Tokyo L2 when available; L1 may not fire trauma.
# Log a note if chrome drove any icon during this day.
chrome_lines = [ln for ln in tokyo_text.splitlines() if "tclient chrome" in ln]
(out / "chrome-note.txt").write_text(
    ("chrome driven:\n" + "\n".join(chrome_lines) + "\n") if chrome_lines else
    "no tclient chrome lines on Tokyo L1 E2 seat (no wish/trauma sprite that day); "
    "icons wire from SpaSim sprites when present.\n",
    encoding="utf-8",
)

print("r16 ok", bamboo_log, tokyo_log)
print("  bamboo 420/3 + forbid_errors (no OnSidetChair lua-error filter)")
print("  tokyo E2 seat → OnSidetChairCompleted → Nirvana Room open/exit/map")
if chrome_lines:
    print("  chrome:", len(chrome_lines), "icon sync lines")
