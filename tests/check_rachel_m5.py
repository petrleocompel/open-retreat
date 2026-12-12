"""Rachel's Retreat M5. Finish a level as Avery, change the sound option, cancel quit, then
confirm quit. Relaunch restores Continue and the option. Blair has no progress; Avery's remains."""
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
user = out / "user"
user.mkdir()
assets = args.assets.resolve()
assets_stamp = (assets / "assets.pfp").stat().st_mtime_ns
assets_dir_stamp = assets.stat().st_mtime_ns

BAMBOO = (90, 453)
START = (400, 470)
C0, C1, C2 = (382, 230), (410, 244), (437, 260)
R4, R2 = (508, 247), (28, 127)
WIN_OK = (380, 437)
# Menu, map, options and quit. Measured from a headless window dump (parent rects added up).
OPTIONS = (610, 243)
# sfx slider: screen origin (366, 238), width 156, knob starts at value 0.750. Drag sets the value from x/width.
SLIDER_DOWN = (477, 256)
SLIDER_UP = (405, 256)
OPTIONS_OK = (500, 369)
EXIT = (672, 339)
QUIT_NO = (518, 375)
QUIT_YES = (281, 377)
MAP_MENU = (54, 576)
CONTINUE = (713, 570)
CHANGE = (672, 127)
NEW_PLAYER = (343, 450)
CHOOSE_OK = (331, 488)
AVERY_ROW = (300, 151)


def click(pt):
    return "click %d %d" % pt


def run(name, steps, timeout):
    script = out / (name + ".script")
    log = out / (name + ".log")
    script.write_text("\n".join(steps) + "\n", encoding="utf-8")
    cmd = [str(args.openconche.resolve()), "--assets", str(assets), "--userdir", str(user),
           "--headless", "--script", str(script), "--log", str(log), "--log-input"]
    subprocess.run(cmd, check=True, timeout=_timeout(timeout), cwd=user, stdout=subprocess.DEVNULL)
    text = log.read_text(encoding="utf-8", errors="replace")
    for image in user.glob("*.png"):
        image.replace(out / image.name)
    return text


def require(ok, message, log):
    if not ok:
        raise SystemExit(message + " (see %s)" % log)


play = [
    "wait 7200",
    "expect-window nameedit 100", "type Avery", "expect-window enterok 100",
    "click 277 361", "wait 200",
    "click 672 186", "wait 17",
    "wait 1500", "click 738 575", "wait 400",
    click(BAMBOO), "expect-window prelevel 3000",
    click(START), "wait 800",
    "wait 3000", click(C0), click(R4),
    "wait 14000", click(C1), click(R2),
    "wait 6000", click(C2), click(R2), click(R4),
    "wait 12000", "expect-window result_level 8000", "screenshot win.png",
    click(WIN_OK), "wait 800", "dump", "screenshot map.png",
    click(MAP_MENU), "wait 400",
    click(OPTIONS), "expect-window sfxlevelslider 2000",
    "down %d %d" % SLIDER_DOWN, "move %d %d" % SLIDER_UP, "up %d %d" % SLIDER_UP,
    "wait 100", "screenshot options.png",
    click(OPTIONS_OK), "wait 300",
    click(EXIT), "expect-window yes_no_quit 2000", "screenshot quit.png",
    click(QUIT_NO), "wait 300", "dump", "screenshot menu-cancel.png",
    click(EXIT), "expect-window yes 2000",
    click(QUIT_YES), "wait 200",
]
play_log = out / "play.log"
text = run("play", play, 180)
for bad in ("[lua-error]", "[native-error]", "[engine-error]", "Main died", "[unimplemented",
            "is made late", "is not in the assets", "#####"):
    require(bad not in text, bad, play_log)
require("[rachel] win karma=420/350 nirvana=3/3" in text, "Avery did not win", play_log)
require("[rachel] save last_location=0 last_level=0" in text, "Continue was not saved", play_log)
require("[rachel] hiscore offline 420 location00level00" in text, "offline hiscore was not recorded", play_log)
saved_at = text.find("[rachel] saved location00level00")
require(saved_at >= 0, "the level flag was not saved", play_log)
after_win = text[saved_at:]
require("[rachel] levels open location00level00 location00level01" in after_win, "the next level did not open", play_log)
require("locked location01" in after_win, "the next retreat opened after one level", play_log)
require("[rachel] user Avery continue location00 level00" in text, "Continue was not offered", play_log)
require("[rachel] options sound=750 music=750" in text, "options did not open at the default", play_log)
require("[rachel] volumes sound=250 music=750" in text, "the sound slider was not stored", play_log)
require("fsm 6 -(0xa)-> 1" in text, "the map did not return to the menu", play_log)
first = text.find("[rachel] quit ask")
second = text.find("[rachel] quit ask", first + 1)
require(first >= 0 and second > first, "quit was not asked twice", play_log)
mid = text[first:second]
require("ok expect-window yes_no_quit" in mid, "the quit dialog did not open", play_log)
require("[app] exit: kQuitNow" not in mid, "cancel quit left the game", play_log)
last_dump = mid.rfind("[windows]")
require(last_dump >= 0, "no dump after cancelling quit", play_log)
require("yes_no_quit" not in mid[last_dump:], "the quit dialog stayed up after No", play_log)
require("fsm=1" in mid[last_dump:], "cancel quit did not leave the menu", play_log)
tail = text[second:]
require("[app] exit: kQuitNow" in tail, "Yes did not quit", play_log)
require("[debug] [rachel] prefs flushed" in tail, "confirmed exit did not flush", play_log)

prefs = (user / "profiles" / "Avery" / "prefs.txt").read_text(encoding="utf-8")
for line in ("last_location\t0", "last_level\t0", "endornot\t0", "location00level00\t1",
             "location00_is_played\t1", "last_score\t420", "soundlevel\t250", "_is_played\t1"):
    require(line in prefs.splitlines(), "Avery prefs missing " + line, play_log)
hiscore = (user / "hiscore.dat").read_text(encoding="utf-8")
require("420" in hiscore and "Avery" in hiscore, "hiscore.dat has no local row for Avery", play_log)
require("current 0" in (user / "users.txt").read_text(encoding="utf-8"), "Avery was not the active profile", play_log)

reload = [
    "wait 7200", "dump",
    click(OPTIONS), "expect-window sfxlevelslider 2000", "dump", "screenshot options-restored.png",
    click(OPTIONS_OK), "wait 300",
    click(CHANGE), "expect-window user_list 2000",
    click(NEW_PLAYER), "expect-window nameedit 2000", "type Blair", "expect-window enterok 2000",
    "click 277 361", "wait 300",
    click(CHOOSE_OK), "wait 400",
    "click 672 186", "wait 17",
    "wait 1500", "click 738 575", "wait 500", "dump", "screenshot blair.png",
    click(MAP_MENU), "wait 400",
    click(CHANGE), "expect-window user_list 2000",
    click(AVERY_ROW), "wait 100",
    click(CHOOSE_OK), "wait 400",
    "click 672 186", "wait 400", "dump",
    click(CONTINUE), "expect-window prelevel 3000", "dump", "screenshot continue.png",
]
reload_log = out / "reload.log"
text2 = run("reload", reload, 120)
for bad in ("[lua-error]", "[native-error]", "[engine-error]", "Main died", "[unimplemented",
            "is made late", "is not in the assets", "#####"):
    require(bad not in text2, bad, reload_log)
before_switch = text2.split("[rachel] choose player", 1)[0]
require("entername" not in before_switch, "relaunch asked for a name", reload_log)
require("[rachel] options sound=250 music=750" in text2, "the sound option was not restored", reload_log)
require('Slider "sfxlevelslider"' in text2 and "value=0.250" in text2, "the slider did not show the saved level", reload_log)
require("[rachel] user Blair continue none" in text2, "Blair inherited Avery's Continue", reload_log)
require("fsm 9 -(8)-> 5" in text2, "Blair did not get a new player's intro", reload_log)
require("[rachel] user list select 0 Avery" in text2, "Avery was not selected", reload_log)
require("[rachel] user Avery continue location00 level00" in text2, "Avery's Continue was not restored", reload_log)
switched = text2.find("[rachel] user list select 0 Avery")
require("OnLevelDown location00level00" in text2[switched:], "Continue did not open Avery's level", reload_log)
require('script="scripts/pre_level_dialog.lua"' in text2[switched:], "Continue did not open the pre-level dialog", reload_log)

blair = (user / "profiles" / "Blair" / "prefs.txt").read_text(encoding="utf-8")
require("last_location" not in blair and "location00level00" not in blair, "Blair stored Avery's progress", reload_log)
avery = (user / "profiles" / "Avery" / "prefs.txt").read_text(encoding="utf-8")
for line in ("last_location\t0", "last_level\t0", "location00level00\t1", "soundlevel\t250", "last_score\t420"):
    require(line in avery.splitlines(), "Avery's prefs changed after Blair: " + line, reload_log)
require("current 0" in (user / "users.txt").read_text(encoding="utf-8"), "Avery was not current at the end", reload_log)
require((assets / "assets.pfp").stat().st_mtime_ns == assets_stamp, "assets.pfp was written", reload_log)
require(assets.stat().st_mtime_ns == assets_dir_stamp, "the asset directory was written", reload_log)
for name in ("win.png", "map.png", "options.png", "quit.png", "menu-cancel.png",
             "options-restored.png", "blair.png", "continue.png"):
    require((out / name).is_file() and (out / name).stat().st_size > 1000, "missing screenshot " + name, reload_log)
print("m5 ok", play_log)
