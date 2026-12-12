"""Rachel's Retreat M6. Start a level, serve a client, fail, retry, serve again, return to the map.
The CAD bank beside assets/ plays a UI click, a service cue and one music bed. The bed does not
restart on retry and is gone on the map. Sound and music sliders change the mixer and survive a relaunch.

Headless runs log the same play and stop lines. Music streams are not decoded there (silence by design);
oneshots are decoded. A unit test decodes the UI cue, the service cue and one frame of the bed.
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
user = out / "user"
user.mkdir()
assets = args.assets.resolve()

BAMBOO = (90, 453)
START = (400, 470)
C0, C1, C2 = (382, 230), (410, 244), (437, 260)
R4, R2 = (508, 247), (28, 127)
RETRY = (530, 480)
WIN_OK = (380, 437)
MAP_MENU = (54, 576)
OPTIONS = (610, 243)
SLIDER_DOWN = (477, 256)
SLIDER_UP = (405, 256)
MUSIC_DOWN = (477, 297)
MUSIC_UP = (428, 297)
OPTIONS_OK = (500, 369)
EXIT = (672, 339)
QUIT_YES = (281, 377)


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


def levels(text):
    found = re.findall(r"audio levels sfx=([0-9.]+) music=([0-9.]+)", text)
    return [(float(s), float(m)) for s, m in found]


play = [
    "wait 7200",
    "expect-window nameedit 100", "type Avery", "expect-window enterok 100",
    "click 277 361", "wait 200",
    "click 672 186", "wait 17",
    "wait 1500", "click 738 575", "wait 400",
    click(BAMBOO), "expect-window prelevel 3000",
    click(START), "wait 800",
    # One service, then let the day run out so Retry is the next step.
    "wait 2500", click(C0), click(R4),
    "wait 12000",
    "wait 42000", "expect-window file_dialog 8000", "screenshot fail.png",
    click(RETRY), "wait 400", "dump",
    "wait 3000", click(C0), click(R4),
    "wait 14000", click(C1), click(R2),
    "wait 6000", click(C2), click(R2), click(R4),
    "wait 12000", "expect-window result_level 8000", "screenshot win.png",
    click(WIN_OK), "wait 800", "dump", "screenshot map.png",
    click(MAP_MENU), "wait 400",
    click(OPTIONS), "expect-window sfxlevelslider 2000",
    # Release outside the sound slider. A mouse-up still inside it keeps the slider as the mouse listener,
    # and the next press never reaches the music slider.
    "down %d %d" % SLIDER_DOWN, "move %d %d" % SLIDER_UP, "up %d %d" % (SLIDER_UP[0], 200),
    "down %d %d" % MUSIC_DOWN, "move %d %d" % MUSIC_UP, "up %d %d" % (MUSIC_UP[0], 200),
    "wait 100", "screenshot options.png",
    click(OPTIONS_OK), "wait 300", "dump",
    click(EXIT), "expect-window yes 2000",
    click(QUIT_YES), "wait 200",
]
play_log = out / "play.log"
text = run("play", play, 240)
for bad in ("[lua-error]", "[native-error]", "[engine-error]", "Main died", "[unimplemented",
            "is made late", "is not in the assets", "#####",
            "[audio] unknown event", "[audio] rejected", "[audio] missing file",
            "cannot stream", "cannot decode", "not started", "stop music not done"):
    require(bad not in text, bad, play_log)

require(text.count("[rachel] music bamboo_environment") == 1, "the level bed started more than once", play_log)
require("[audio] button_click -> oneshot button_click.ogg" in text, "no UI click", play_log)
retry_at = text.find("[rachel] retry")
require(retry_at > 0, "retry did not run", play_log)
require("[audio] client_finish -> oneshot client_finish.ogg" in text[:retry_at], "no service cue before retry", play_log)
require("[audio] client_finish -> oneshot client_finish.ogg" in text[retry_at:], "no service cue after retry", play_log)
require("[audio] music file cadi/audio/BambooIsland.ogg loop" in text, "the level bed did not play", play_log)
require("[audio] music file cadi/audio/UI_Music1_3.ogg loop" in text, "menu music did not play", play_log)

stopped = text.rfind("[rachel] level stopped")
require(stopped > 0, "the map return did not stop the level", play_log)
before = text[max(0, stopped - 900):stopped]
require("[audio] stop_music -> stop music" in before, "map return did not stop music", play_log)
require("[audio] stop_sfx -> stop sfx" in before, "map return did not stop sfx", play_log)
options_at = text.find("[rachel] options", stopped)
require(options_at > stopped, "options did not open after the map", play_log)
mapped = text[stopped:options_at]
require("audio music none" in mapped, "level music was still playing on the map", play_log)
require("\naudio loop " not in mapped, "a loop was still playing on the map", play_log)
require(re.search(r"BambooIsland\.ogg=1(?!\d)", mapped), "the level bed did not play once", play_log)
require(not re.search(r"BambooIsland\.ogg=(?:[2-9]|\d{2,})", mapped), "the level bed restarted", play_log)
require("[rachel] win karma=420/350 nirvana=3/3" in text, "the level was not won", play_log)
require("[rachel] volumes sound=250 music=" in text, "the sound slider was not stored", play_log)

after_ok = text[text.rfind("[rachel] volumes "):]
got = levels(after_ok)
require(got, "no mixer levels after options", play_log)
sfx, music = got[-1]
require(abs(sfx - 0.25) < 0.02, "soundlevel did not reach the mixer (sfx=%s)" % sfx, play_log)
require(music < 0.5, "musiclevel did not reach the mixer (music=%s)" % music, play_log)
require("[debug] [rachel] prefs flushed" in text, "quit did not flush prefs", play_log)

reload_steps = ["wait 4000", "dump", "quit"]
reload_log = out / "reload.log"
text2 = run("reload", reload_steps, 60)
for bad in ("[lua-error]", "[native-error]", "[engine-error]", "[audio] unknown event", "[audio] rejected",
            "[audio] missing file", "cannot stream", "cannot decode"):
    require(bad not in text2, bad, reload_log)
got2 = levels(text2)
require(got2, "reload did not dump mixer levels", reload_log)
sfx2, music2 = got2[-1]
require(abs(sfx2 - sfx) < 0.02 and abs(music2 - music) < 0.02,
        "volume did not survive restart (sfx=%s music=%s)" % (sfx2, music2), reload_log)
print("m6 ok", play_log)
