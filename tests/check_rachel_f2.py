"""Rachel's Retreat F2. Bamboo Island level 1 guru bar is 4 clients / 500 karma (silver +50,
gold +75). R2's client loop no longer ends the day at the 3/350 minimum, so a miss stays at
420/3 with no crown, and a hit serves the fourth client for a real GOLD without a config overlay."""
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
real_assets = args.assets.resolve()

BAMBOO = (90, 453)
START = (400, 470)
C0, C1, C2, C3 = (382, 230), (410, 244), (437, 260), (332, 243)
R4, R2 = (508, 247), (28, 127)
GONG = (86, 130)
FINISH = (761, 60)
WIN_OK = (380, 437)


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


def seat_three():
    # Gong singly so the pair bonus does not lift the miss above 420 (still below 4/500).
    return [
    "wait 3000", click(C0), click(R4),
    "wait 11000", click(GONG),
    "wait 3000", click(C1), click(R2),
    "wait 6000", click(C2), click(R2), click(R4),
    "wait 5000", click(GONG),
    "wait 8000", click(GONG),
    "wait 500", click(FINISH),
    "wait 500",
    ]


def run(user, log, steps):
    user.mkdir(parents=True, exist_ok=True)
    script = log.with_suffix(".script")
    script.write_text("\n".join(steps) + "\n", encoding="utf-8")
    cmd = [str(args.openconche.resolve()), "--assets", str(real_assets), "--userdir", str(user),
           "--headless", "--script", str(script), "--log", str(log), "--log-input"]
    proc = subprocess.run(cmd, timeout=_timeout(240), cwd=user, stdout=subprocess.DEVNULL)
    for image in user.glob("*.png"):
        image.replace(out / image.name)
    text = log.read_text(encoding="utf-8", errors="replace") if log.is_file() else ""
    if proc.returncode != 0:
        tail = "\n".join(text.splitlines()[-50:])
        raise SystemExit("openconche exited %s\n%s" % (proc.returncode, tail))
    return text


def require(ok, message, log):
    if not ok:
        raise SystemExit(message + " (see %s)" % log)


def forbid(text, log):
    for bad in ("[lua-error]", "[native-error]", "[engine-error]", "Main died", "[unimplemented",
                "is made late", "is not in the assets", "#####"):
        require(bad not in text, bad, log)


def window_line(text, name):
    needle = '"%s"' % name
    for line in text.splitlines():
        if needle in line:
            return line
    return ""


# --- miss: three Nirvana clients, below the 4/500 guru bar ---------------------------------
miss_user = out / "user-miss"
miss_log = out / "miss.log"
miss_steps = boot() + seat_three() + [
    "expect-window result_level 12000",
    "wait 300", "dump", "screenshot miss.png",
    "expect-label guru_award_name ",
    "expect-label guru_award_count ",
    click(WIN_OK), "wait 800",
]
miss = run(miss_user, miss_log, miss_steps)
forbid(miss, miss_log)
require("[rachel] guru thresholds clients=4 karma=500 silver=50 gold=75" in miss,
        "the PFP guru table was not 4/500 silver 50 gold 75", miss_log)
require("[rachel] depart client 2 station R4 karma +120 = 420 nirvana 3/3" in miss,
        "the third Nirvana send was not 420/3", miss_log)
require(miss.count("[rachel] win karma=420/350 nirvana=3/3") == 1, "win did not resolve once at 420/3", miss_log)
require("[rachel] result filled karma=420 nirvana=3 guru=none" in miss, "a miss was scored as a crown", miss_log)
require("[rachel] guru award " not in miss, "a miss wrote a guru award", miss_log)
for name in ("crown_image", "check_1", "check_2"):
    line = window_line(miss, name)
    require("hidden" in line, name + " stayed visible on a miss", miss_log)
prefs = (miss_user / "profiles" / "Avery" / "prefs.txt").read_text(encoding="utf-8", errors="replace")
require("guru_" not in prefs and "guru_awards" not in prefs, "a miss stored a guru pref", miss_log)
hiscore = (miss_user / "hiscore.dat").read_text(encoding="utf-8", errors="replace")
require("GOLD!" not in hiscore and "SILVER!" not in hiscore, "a miss wrote a crown into hiscore.dat", miss_log)
require((out / "miss.png").is_file() and (out / "miss.png").stat().st_size > 1000, "missing miss.png", miss_log)

# --- hit: fourth client reaches the retail 4/500 GOLD bar (no config overlay) --------------
hit_user = out / "user-hit"
hit_log = out / "hit.log"
hit_steps = boot() + [
    "wait 3000", click(C0), click(R4),
    "wait 11000", click(GONG),
    "wait 3000", click(C1), click(R2),
    "wait 6000", click(C2), click(R2), click(R4),
    "wait 5000", click(GONG),
    "wait 8000", click(GONG),
    # Client 3 arrives at 40s; do not Finish at the 3/350 minimum or GOLD is lost.
    "wait 8000", click(C3), click(R4),
    "wait 12000", click(GONG),
    "wait 500", click(FINISH),
    "wait 500", "expect-window result_level 12000",
    "wait 300", "dump", "screenshot hit.png",
    "expect-label guru_award_name GOLD!",
    "expect-label guru_award_count +75",
    click(WIN_OK), "wait 800",
]
hit = run(hit_user, hit_log, hit_steps)
forbid(hit, hit_log)
require("[rachel] guru thresholds clients=4 karma=500 silver=50 gold=75" in hit,
        "the PFP guru table was not used", hit_log)
require("[rachel] win karma=" in hit and "nirvana=4/" in hit, "gold path did not win with 4 nirvana", hit_log)
require("[rachel] result filled " in hit and "guru=GOLD! +75" in hit, "the gold crown was not filled", hit_log)
require("[rachel] guru award location00level00 GOLD! +75" in hit, "the award was not saved", hit_log)
shown = window_line(hit, "crown_image")
require(shown and "hidden" not in shown and "rs_gold" in shown, "the gold crown was not the visible bitmap", hit_log)
for name in ("check_1", "check_2"):
    line = window_line(hit, name)
    require(line and "hidden" not in line, name + " was hidden on a gold crown", hit_log)
hit_prefs = (hit_user / "profiles" / "Avery" / "prefs.txt").read_text(encoding="utf-8", errors="replace")
require("guru_location00level00\tGOLD! +75" in hit_prefs or "guru_location00level00 GOLD! +75" in hit_prefs,
        "prefs did not keep the gold crown", hit_log)
require("guru_awards" in hit_prefs and "location00level00 GOLD! +75" in hit_prefs,
        "guru_awards did not keep the gold crown", hit_log)
hit_scores = (hit_user / "hiscore.dat").read_text(encoding="utf-8", errors="replace")
require("GOLD! +75" in hit_scores, "hiscore.dat did not keep the crown", hit_log)
require((out / "hit.png").is_file() and (out / "hit.png").stat().st_size > 1000, "missing hit.png", hit_log)
shutil.copy(hit_user / "profiles" / "Avery" / "prefs.txt", out / "hit-prefs.txt")
shutil.copy(hit_user / "hiscore.dat", out / "hit-hiscore.dat")

reload_log = out / "reload.log"
reload = run(hit_user, reload_log, ["wait 7200"])
forbid(reload, reload_log)
require("[rachel] guru award location00level00 GOLD! +75" in reload,
        "relaunch did not report the saved crown", reload_log)

shutil.copy(miss_user / "profiles" / "Avery" / "prefs.txt", out / "miss-prefs.txt")
shutil.copy(miss_user / "hiscore.dat", out / "miss-hiscore.dat")
print("f2 ok", miss_log)
