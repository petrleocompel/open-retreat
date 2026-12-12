"""Rachel's Retreat M3. Fresh profile: name, Play, skip the comic, open Bamboo Island's pre-level dialog.
A click behind the dialog does not start another level. Start hands the level off once. A returning profile
cannot start a locked location."""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile

def _timeout(seconds):
    return float(seconds) * float(os.environ.get("RACHEL_CHECK_TIMEOUT_SCALE", "1"))


parser = argparse.ArgumentParser()
parser.add_argument("--openconche", type=Path, required=True)
parser.add_argument("--assets", type=Path, required=True)
parser.add_argument("--workdir", type=Path, required=True)
args = parser.parse_args()
out = args.workdir.resolve()
out.mkdir(parents=True, exist_ok=True)

# location00 is at (164, 375); location00level00 sits at (-74, 78). location01level00 is the same offset from (407, 251).
BAMBOO = (90, 453)
LOCKED = (333, 329)
# CMutantButton is 100x50, centred, 180px below centre. The scene's start control sits near the widget's middle.
START = (400, 470)
BEHIND = (24, 24)


def run(user, first):
    tag = "new" if first else "returning"
    script = out / (tag + ".script")
    log = out / (tag + ".log")
    steps = ["wait 7200", "dump"]
    if first:
        steps += ["expect-window nameedit 100", "type Avery", "expect-window enterok 100",
                  "click 277 361", "wait 200", "dump"]
    steps += ["click 672 186", "wait 17", "dump"]
    if first:
        steps += ["wait 1500", "click 738 575", "wait 400", "dump",
                  "click %d %d" % BAMBOO, "expect-window prelevel 3000", "dump",
                  "screenshot prelevel.png",
                  "click %d %d" % BEHIND, "wait 200", "dump",
                  "click %d %d" % START, "wait 300", "dump", "screenshot handoff.png"]
    else:
        steps += ["wait 800", "dump", "click %d %d" % LOCKED, "wait 400", "dump", "screenshot locked.png"]
    script.write_text("\n".join(steps) + "\n", encoding="utf-8")
    cmd = [str(args.openconche.resolve()), "--assets", str(args.assets.resolve()), "--userdir", str(user),
           "--headless", "--script", str(script), "--log", str(log), "--log-input"]
    subprocess.run(cmd, check=True, timeout=_timeout(90), cwd=user, stdout=subprocess.DEVNULL)
    text = log.read_text(encoding="utf-8", errors="replace")

    def require(ok, message):
        if not ok:
            raise SystemExit(f"{tag}: {message} (see {log})")

    for bad in ("[lua-error]", "[native-error]", "[engine-error]", "Main died", "[unimplemented",
                "is made late", "is not in the assets", "#####"):
        require(bad not in text, bad)
    require("map Bamboo Island open; locked location01" in text, "map did not lock the other retreats")
    starts = re.findall(r"fsm 6 -\(0xb\)-> 7", text)
    if first:
        require(len(starts) == 1, "expected one start-level transition, got %d" % len(starts))
        require('script="scripts/pre_level_dialog.lua"' in text, "pre-level dialog did not open")
        require("OnLevelDown location00level00 (Bamboo Island)" in text, "Bamboo Island was not selected")
        require("prelevel Level 1 | Send 3 clients to Nirvana | Earn 350 Karma" in text, "goals do not match level 1")
        require('label="Send 3 clients to Nirvana"' in text, "dialog client goal was not filled")
        require('label="Earn 350 Karma"' in text, "dialog karma goal was not filled")
        require(text.count("[rachel] handoff location00 level00") == 1, "Start did not hand off once")
        require("screen CanlLevelScreen" in text, "CanlLevelScreen was not created")
        # The click behind the dialog is after the one transition and does not add another.
        behind = text.find("[input] mouse-down 24 24")
        require(behind > 0, "missing click behind the dialog")
        require("fsm 6 -(0xb)-> 7" not in text[behind:], "a click behind the dialog started a level")
    else:
        require(not starts, "a locked location started a level")
        require('script="scripts/pre_level_dialog.lua"' not in text, "locked location opened the pre-level dialog")
        require("[input] mouse-down 333 329" in text, "locked location was not clicked")
    for image in user.glob("*.png"):
        image.replace(out / (tag + "-" + image.name))
    print(tag, "ok", log)


with tempfile.TemporaryDirectory(dir=out) as profile:
    run(Path(profile), True)
    run(Path(profile), False)
