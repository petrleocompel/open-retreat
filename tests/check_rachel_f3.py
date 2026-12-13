"""Rachel's Retreat F3. Quit Bamboo Island level 1 after one service and Continue restores that
day (karma, nirvana, clock, client phases). A finished 420/3 win deletes the snapshot, so the
next Continue opens the pre-level dialog and starts a fresh day."""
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
if out.exists():
    shutil.rmtree(out)
out.mkdir(parents=True)
assets = args.assets.resolve()

BAMBOO = (90, 453)
START = (400, 470)
C0, C1, C2 = (382, 230), (410, 244), (437, 260)
R4, R2 = (508, 247), (28, 127)
FINISH = (761, 60)
WIN_OK = (380, 437)
EXIT = (672, 339)
QUIT_YES = (281, 377)
CONTINUE = (713, 570)


def click(pt):
    return "click %d %d" % pt


def boot():
    return [
        "wait 7200",
        "expect-window nameedit 100", "type Avery", "expect-window enterok 100",
        "click 277 361", "wait 200",
        "click 672 186", "wait 17",
        "wait 1500", "click 738 575", "wait 400",
        click(BAMBOO), "expect-window prelevel 3000",
        click(START),
    ]


def run(user, name, steps, timeout):
    user.mkdir(parents=True, exist_ok=True)
    script = out / (name + ".script")
    log = out / (name + ".log")
    script.write_text("\n".join(steps) + "\n", encoding="utf-8")
    cmd = [str(args.openconche.resolve()), "--assets", str(assets), "--userdir", str(user),
           "--headless", "--script", str(script), "--log", str(log), "--log-input"]
    proc = subprocess.run(cmd, timeout=_timeout(timeout), cwd=user, stdout=subprocess.DEVNULL)
    for image in user.glob("*.png"):
        image.replace(out / image.name)
    text = log.read_text(encoding="utf-8", errors="replace") if log.is_file() else ""
    if proc.returncode != 0:
        tail = "\n".join(text.splitlines()[-60:])
        raise SystemExit("openconche exited %s\n%s" % (proc.returncode, tail))
    return text


def require(ok, message, log):
    if not ok:
        raise SystemExit(message + " (see %s)" % log)


def forbid(text, log):
    for bad in ("[lua-error]", "[native-error]", "[engine-error]", "Main died", "[unimplemented",
                "is made late", "is not in the assets", "#####"):
        require(bad not in text, bad, log)


def restore_time(text):
    needle = "[rachel] restore clients="
    at = text.find(needle)
    if at < 0:
        return None
    line = text[at:text.find("\n", at)]
    key = " t="
    t = line.find(key)
    if t < 0:
        return None
    return float(line[t + len(key):].split()[0])


# --- mid-day: one service, leave to the menu, confirmed quit ---------------------------
mid_user = out / "user-mid"
mid_log = out / "mid.log"
mid = run(mid_user, "mid", boot() + [
    "wait 3000", click(C0), click(R4),
    # Service is 10s then Ready (R2+ remainder_gong); gong to score 120/1 before leaving.
    "wait 11000", "lua OnGongDown()",
    "wait 2000", "dump", "screenshot mid.png",
    "lua OnMainButtonDown()", "wait 500", "dump", "screenshot menu.png",
    click(EXIT), "expect-window yes_no_quit 2000", "screenshot quit.png",
    click(QUIT_YES), "wait 300",
], 120)
forbid(mid, mid_log)
require("[rachel] depart client 0 station R4 karma +120 = 120 nirvana 1/3" in mid, "the first service did not score", mid_log)
require("[rachel] level snapshot saved location00 level00 karma=120 nirvana=1" in mid,
        "the mid-day snapshot was not saved", mid_log)
require("fsm 7 -(0xa)-> 1" in mid, "leaving the level did not return to the menu", mid_log)
require("[app] exit: kQuitNow" in mid, "confirmed quit did not exit", mid_log)
require("[debug] [rachel] prefs flushed" in mid, "confirmed quit did not flush prefs", mid_log)
snap = mid_user / "profiles" / "Avery" / "spa_level.txt"
require(snap.is_file(), "spa_level.txt was not written", mid_log)
saved = snap.read_text(encoding="utf-8")
require(saved.startswith("rachel-spa 3\n") or saved.startswith("rachel-spa 2\n") or
        saved.startswith("rachel-spa 1\n"),
        "snapshot header is wrong", mid_log)
require("location location00" in saved and "level level00" in saved, "snapshot is not Bamboo L1", mid_log)
require("karma 120" in saved and "nirvana 1" in saved, "snapshot did not keep 120/1", mid_log)
require("phase departed" in saved or "phase serving" in saved, "snapshot has no served client", mid_log)
require("phase waiting" in saved, "snapshot has no waiting client", mid_log)
shutil.copy(snap, out / "mid-snapshot.txt")

# --- relaunch Continue restores the day, and does not open pre-level -------------------
reload_log = out / "reload.log"
reload = run(mid_user, "reload", [
    "wait 7200",
    "click 672 186", "wait 800",
    click(CONTINUE), "wait 1500", "dump", "screenshot restored.png",
    "quit",
], 90)
forbid(reload, reload_log)
require("[rachel] OnBeginLevelFromFile profiles/Avery/spa_level.txt" in reload,
        "Continue did not read the snapshot file", reload_log)
require("[rachel] OnBeginLevelFromPrefs location00 level00" in reload,
        "Continue did not take the prefs path", reload_log)
require("[rachel] restore clients=4 karma=120 nirvana=1" in reload, "the day was not restored at 120/1", reload_log)
require("[rachel] restore client 0 phase=" in reload, "restored clients were not logged", reload_log)
require("phase=waiting" in reload or "phase=serving" in reload, "no client was still in the spa", reload_log)
restored_t = restore_time(reload)
require(restored_t is not None and restored_t > 10, "the restored clock was not mid-day", reload_log)
require("[rachel] clock started" not in reload, "Continue started a fresh clock", reload_log)
require("scripts/pre_level_dialog.lua" not in reload, "Continue opened pre-level instead of restoring", reload_log)
require("[rachel] handoff " not in reload, "Continue went through Start", reload_log)
require((out / "mid.png").is_file() and (out / "restored.png").is_file(), "missing mid-day screenshots", reload_log)

# --- a clean win drops the snapshot; Continue is the pre-level dialog again ------------
win_user = out / "user-win"
win_log = out / "win.log"
win = run(win_user, "win", boot() + [
    "wait 3000", click(C0), click(R4),
    "wait 11000", "lua OnGongDown()",
    "wait 3000", click(C1), click(R2),
    "wait 6000", click(C2), click(R2), click(R4),
    "wait 5000", "lua OnGongDown()",
    "wait 8000", "lua OnGongDown()",
    "wait 500", click(FINISH),
    "wait 500", "expect-window result_level 12000", "screenshot win.png",
    click(WIN_OK), "wait 800",
    "quit",
], 180)
forbid(win, win_log)
require("[rachel] win karma=420/350 nirvana=3/3" in win, "the clean win was not 420/3", win_log)
require("[rachel] level snapshot cleared" in win, "the win left the mid-day file in place", win_log)
require(not (win_user / "profiles" / "Avery" / "spa_level.txt").exists(),
        "spa_level.txt survived the win", win_log)
cleared_at = win.rfind("[rachel] level snapshot cleared")
require(cleared_at > win.rfind("[rachel] level snapshot saved"), "the snapshot was rewritten after the win", win_log)

win_reload_log = out / "win-reload.log"
win_reload = run(win_user, "win-reload", [
    "wait 7200",
    "click 672 186", "wait 800",
    click(CONTINUE), "expect-window prelevel 3000", "dump", "screenshot continue.png",
    "quit",
], 90)
forbid(win_reload, win_reload_log)
require("[rachel] OnBeginLevelFromPrefs" not in win_reload, "a finished day was restored", win_reload_log)
require("OnLevelDown location00level00" in win_reload, "Continue did not open the level", win_reload_log)
require('script="scripts/pre_level_dialog.lua"' in win_reload, "Continue did not open pre-level after a win", win_reload_log)
require(not (win_user / "profiles" / "Avery" / "spa_level.txt").exists(),
        "pre-level Continue wrote a snapshot before Start", win_reload_log)
print("f3 ok", mid_log)
