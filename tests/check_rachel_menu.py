"""Rachel's Retreat M2. Exercise Play through actual window input, then restart with the same profile."""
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

MENU = "CanlMainMenuScreen scenes/main_menu_screen/main_menu_screen.sxm"
COMIC = "CanlComicsScreen scenes/comics/scene_01/comics.sxm"
MAP = "CanlMapScreen scenes/map_screen/map_screen.sxm"


def run(user, first):
    tag = "new" if first else "returning"
    script = out / (tag + ".script")
    log = out / (tag + ".log")
    steps = ["wait 7200", "dump"]
    if first:
        steps += ["expect-window nameedit 100", "type Avery", "expect-window enterok 100",
                  "click 277 361", "wait 200", "dump", "screenshot menu.png"]
    steps += ["click 672 186", "wait 17", "dump"]
    if first:
        steps += ["wait 1500", "screenshot comic.png", "click 738 575", "wait 50", "dump"]
    else:
        steps += ["wait 500", "screenshot map.png"]
    script.write_text("\n".join(steps) + "\n", encoding="utf-8")
    cmd = [args.openconche.resolve(), "--assets", args.assets.resolve(), "--userdir", user,
           "--headless", "--script", script, "--log", log, "--log-input"]
    subprocess.run(cmd, check=True, timeout=_timeout(60), cwd=user, stdout=subprocess.DEVNULL)
    text = log.read_text(encoding="utf-8", errors="replace")

    def require(ok, message):
        if not ok:
            raise SystemExit(f"{tag}: {message} (see {log})")

    for bad in ("[lua-error]", "[native-error]", "[engine-error]", "Main died", "[unimplemented",
                "is made late", "is not in the assets", "#####"):
        require(bad not in text, bad)
    require(('Modal "scripts/entername.lua"' in text) == first, "unexpected name dialog state")
    ordered = ["screen " + MENU, "loading1=normal b_play=normal", "[input] mouse-down 672 186",
               "[input] mouse-up 672 186", "fsm 1 -(2)-> 9"]
    if first:
        ordered += ["fsm 9 -(8)-> 5", "screen " + COMIC, "fsm=5 screen=CanlComicsScreen", "mouse-down 738 575",
                    "fsm 5 -(0xd)-> 6"]
    else:
        ordered += ["fsm 9 -(5)-> 6"]
    ordered += ["screen " + MAP, "fsm=6 screen=CanlMapScreen"]
    pos = 0
    for marker in ordered:
        pos = text.find(marker, pos)
        require(pos >= 0, "missing or out of order: " + marker)
        pos += len(marker)
    transitions = re.findall(r"\[rachel\] (fsm \d+ -\(.*?\)-> \d+)", text)
    require(transitions == [s for s in ordered if s.startswith("fsm ")], "unexpected transitions")
    if first:
        prefs = (user / "profiles" / "Avery" / "prefs.txt").read_text(encoding="utf-8")
        require("_is_played\t1" in prefs.splitlines(), "first Play was not saved")
    for image in user.glob("*.png"):
        image.replace(out / image.name)
    print(tag, *transitions, log)


with tempfile.TemporaryDirectory(dir=out) as profile:
    run(Path(profile), True)
    run(Path(profile), False)
