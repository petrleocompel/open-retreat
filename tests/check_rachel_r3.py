"""Rachel's Retreat R3. Scene input and construction: BUILD natives place a paid
platform and station from the location purse, refuse occupied / funds / locked
choices, and a client can be served on the new station. Tokyo Rain level 1 is the
happy path (quotes allow Energy). Bamboo level 1 proves locked quotes.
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
args = parser.parse_args()
out = args.workdir.resolve()
out.mkdir(parents=True, exist_ok=True)
assets = args.assets.resolve()

TOKYO = (333, 329)
BAMBOO = (90, 453)
START = (400, 470)
PLAY = (672, 186)
# Tokyo zone01 waiting spots / platform0.
WAIT2 = (435, 205)
CELL0 = (28, 127)
CELL2 = (508, 127)  # start R3 — occupied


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
    proc = subprocess.run(cmd, timeout=_timeout(360), cwd=user, stdout=subprocess.DEVNULL)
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

# --- 1) Tokyo: platform + E2 + serve -------------------------------------------------------
tokyo_user = out / "user-tokyo"
tokyo_log = out / "tokyo-build.log"
tokyo_steps = [
    "wait 7200", click(PLAY), "wait 800",
    click(TOKYO), "expect-window prelevel 4000",
    click(START), "wait 500",
    "screenshot before.png",
    # BUILD tab click proves GUI-first routing; natives match the tab scripts.
    click((398, 561)), "wait 400",
    "lua OnDownPlatformButton('1x1')",
    click(CELL0), "wait 100",
    "screenshot building.png",
    "wait 8500",
    "screenshot built-platform.png",
    "lua OnStationButtonDown('E2')",
    click(CELL0), "wait 100",
    "wait 6500",
    "screenshot built.png",
    # Client 2 (Energy) arrives at 20s; build finishes ~15s wall from start.
    "wait 6000",
    click(WAIT2), click(CELL0),
    "wait 500",
    "screenshot served.png",
    # Occupied refuse (R3 already on cell 2).
    "lua OnStationButtonDown('E4')",
    click(CELL2), "wait 100",
    # Funds refuse: purse is 600; build another platform (500) then try E1 (2800) on it.
    "lua OnDownPlatformButton('1x1')",
    click((268, 127)), "wait 8500",
    "lua OnStationButtonDown('E1')",
    click((268, 127)), "wait 100",
    "wait 23000",
]
tokyo_text = run(tokyo_user, tokyo_log, tokyo_steps, seed=seed_tokyo)
forbid(tokyo_text, tokyo_log)
require("[rachel] play location01 level00" in tokyo_text and "stations=R3@2,R6@5" in tokyo_text,
        "Tokyo start stations should be R3@2,R6@5 without auto E2", tokyo_log)
require("auto=0" in tokyo_text, "Tokyo should not auto-place stations", tokyo_log)
require("[rachel] OnClickBildTab" in tokyo_text, "BUILD tab click missing", tokyo_log)
require("[rachel] build platform cell=0 cost=500 purse=3500" in tokyo_text, "platform cost wrong", tokyo_log)
require("building=task_build_platform" in tokyo_text, "platform task missing", tokyo_log)
require("[rachel] build complete platform cell=0" in tokyo_text, "platform did not finish", tokyo_log)
require("[rachel] build station E2 cell=0 cost=2900 purse=600" in tokyo_text, "station cost wrong", tokyo_log)
require("building=task_build_station" in tokyo_text, "station task missing", tokyo_log)
require("[rachel] build complete station E2 cell=0" in tokyo_text, "station did not finish", tokyo_log)
require("[rachel] build refused occupied cell=2" in tokyo_text, "occupied refuse missing", tokyo_log)
require("[rachel] build refused funds cost=2800 purse=100" in tokyo_text, "funds refuse missing", tokyo_log)
require("[rachel] assign client 2 -> E2" in tokyo_text, "client was not served on built E2", tokyo_log)
require((out / "before.png").stat().st_size > 1000, "missing before.png", tokyo_log)
require((out / "building.png").stat().st_size > 1000, "missing building.png", tokyo_log)
require((out / "built.png").stat().st_size > 1000, "missing built.png", tokyo_log)
require((out / "served.png").stat().st_size > 1000, "missing served.png", tokyo_log)

# --- 2) Bamboo: locked station quote -------------------------------------------------------
bamboo_user = out / "user-bamboo"
bamboo_log = out / "bamboo-locked.log"
bamboo_steps = [
    "wait 7200",
    "expect-window nameedit 100", "type Mina", "expect-window enterok 100",
    "click 277 361", "wait 200",
    click(PLAY), "wait 17",
    "wait 1500", "click 738 575", "wait 400",
    click(BAMBOO), "expect-window prelevel 3000",
    click(START), "wait 500",
    "lua OnStationButtonDown('E2')",
    "wait 200",
]
bamboo_text = run(bamboo_user, bamboo_log, bamboo_steps)
forbid(bamboo_text, bamboo_log)
require("auto=1" in bamboo_text, "Bamboo should keep gated auto stations", bamboo_log)
require("[rachel] build refused locked E2 quote=0" in bamboo_text, "Bamboo locked refuse missing", bamboo_log)

lines = []
for label, text in (("tokyo", tokyo_text), ("bamboo", bamboo_text)):
    lines.append("=== %s ===" % label)
    for line in text.splitlines():
        if any(key in line for key in (
                "[rachel] build ", "[rachel] OnStationButtonDown", "[rachel] OnClickBildTab",
                "[rachel] OnDownPlatformButton", "[rachel] assign client", "[rachel] play ",
                "[rachel] build quote")):
            lines.append(line)
accounting.write_text("\n".join(lines) + "\n", encoding="utf-8")
print("R3 ok — see", out)
