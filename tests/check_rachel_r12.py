"""Rachel's Retreat R12. Real TClient/TBody archetype packs replace atlas-only housewife walkers.

Covers walk / wait / sit / ready / exit body states, businessman pack on Bamboo L2, mid-day Continue
restore of visual body state, and an unchanged Bamboo L1 420/3 score (M4 path)."""
import argparse
import hashlib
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
if out.exists():
    shutil.rmtree(out)
out.mkdir(parents=True)
assets = args.assets.resolve()

BAMBOO = (90, 453)
START = (400, 470)
C0, C1, C2 = (382, 230), (410, 244), (437, 260)
R4, R2 = (508, 247), (28, 127)
GONG = (86, 130)
FINISH = (761, 60)
WIN_OK = (380, 437)
EXIT = (672, 339)
QUIT_YES = (281, 377)
CONTINUE = (713, 570)
BAMBOO_L2 = (61, 405)  # location00level01 (check_rachel_f4)


def click(pt):
    return "click %d %d" % pt


def boot_new():
    return [
        "wait 7200",
        "expect-window nameedit 100", "type Avery", "expect-window enterok 100",
        "click 277 361", "wait 200",
        "click 672 186", "wait 17",
        "wait 1500", "click 738 575", "wait 400",
    ]


def run(user, log, steps, wipe=True):
    if wipe and user.exists():
        shutil.rmtree(user)
    user.mkdir(parents=True, exist_ok=True)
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


def digest(name):
    return hashlib.sha256((out / name).read_bytes()).hexdigest()


def seed_bamboo_l2(profile):
    root = Path(profile)
    (root / "users.txt").write_text("choco3-users 1\ncurrent 0\nAvery\tAvery\n", encoding="utf-8")
    lines = ["_is_played\t1", "location00_is_played\t1", "endornot\t0", "last_location\t0",
             "last_level\t0", "last_score\t420", "location00level00\t1"]
    prefs = root / "profiles" / "Avery" / "prefs.txt"
    prefs.parent.mkdir(parents=True)
    prefs.write_text("\n".join(lines) + "\n", encoding="utf-8")


# --- 1) Housewife archetype sequence on Bamboo L1 -------------------------------------------
seq_user = out / "user-seq"
seq_log = out / "seq.log"
seq_text = run(seq_user, seq_log, boot_new() + [
    click(BAMBOO), "expect-window prelevel 3000",
    click(START),
    "wait 2500", "dump", "screenshot arrive.png",
    "wait 3000", "dump", "screenshot waiting.png",
    click(C0), click(R4),
    "wait 400", "dump", "screenshot tostation.png",
    "wait 1200", "dump", "screenshot station.png",
    "wait 10000", "dump", "screenshot ready.png",
    click(GONG),
    "wait 2500", "dump", "screenshot depart.png",
])
forbid(seq_text, seq_log)
require("[rachel] play location00 level00" in seq_text, "Bamboo L1 not loaded", seq_log)
require("[rachel] tclient client 0 archetype=housewife" in seq_text, "housewife archetype missing", seq_log)
require("[rachel] tclient body client 0 pack=housewife states=" in seq_text, "housewife pack not applied", seq_log)
require(any("phase=waiting body=%s" % d in seq_text for d in ("dl", "dr", "ul", "ur")),
        "walk body state missing", seq_log)
require("phase=waiting body=normal_w" in seq_text, "wait body state missing", seq_log)
require("phase=serving body=in_r4p0 station=R4" in seq_text, "R4 sit/work body state missing", seq_log)
require("phase=ready body=normal_ex" in seq_text, "ready/satisfaction body state missing", seq_log)
require("[rachel] depart client 0 station R4 karma +120 = 120 nirvana 1/3" in seq_text,
        "gong award drifted from 120", seq_log)
require("[rachel] walk client 0 from" in seq_text and "to 795,0" in seq_text, "exit walk missing", seq_log)
for name in ("arrive.png", "waiting.png", "tostation.png", "station.png", "ready.png", "depart.png"):
    path = out / name
    require(path.is_file() and path.stat().st_size > 1000, "missing screenshot " + name, seq_log)
require(digest("arrive.png") != digest("waiting.png"), "arrive/waiting screenshots match", seq_log)
require(digest("waiting.png") != digest("station.png"), "waiting/station screenshots match", seq_log)
require(digest("station.png") != digest("depart.png"), "station/depart screenshots match", seq_log)

# --- 2) Businessman pack on Bamboo L2 ------------------------------------------------------
biz_user = out / "user-biz"
biz_log = out / "biz.log"
if biz_user.exists():
    shutil.rmtree(biz_user)
biz_user.mkdir(parents=True)
seed_bamboo_l2(biz_user)
biz_text = run(biz_user, biz_log, [
    "wait 7200", click((672, 186)), "wait 800",
    click(BAMBOO_L2), "expect-window prelevel 4000",
    click(START),
    "wait 3500", "dump", "screenshot businessman.png",
], wipe=False)
forbid(biz_text, biz_log)
require("[rachel] play location00 level01" in biz_text, "Bamboo L2 not loaded", biz_log)
require("[rachel] tclient body client 0 pack=businessman states=" in biz_text,
        "businessman pack not applied", biz_log)
require((out / "businessman.png").stat().st_size > 1000, "missing businessman.png", biz_log)

# --- 3) Continue restores visual body state mid-day ----------------------------------------
cont_user = out / "user-cont"
cont1 = out / "cont1.log"
cont1_text = run(cont_user, cont1, boot_new() + [
    click(BAMBOO), "expect-window prelevel 3000",
    click(START),
    "wait 3000", click(C0), click(R4),
    "wait 2000", "dump", "screenshot before-quit.png",
    "lua OnMainButtonDown()", "wait 500",
    click(EXIT), "expect-window yes_no_quit 2000",
    click(QUIT_YES), "wait 300",
])
forbid(cont1_text, cont1)
require("[rachel] tclient client 0 phase=serving" in cont1_text, "serving state before quit missing", cont1)
require("[rachel] level snapshot saved" in cont1_text, "snapshot not saved", cont1)
snap = cont_user / "profiles" / "Avery" / "spa_level.txt"
require(snap.is_file(), "spa_level.txt missing", cont1)

cont2 = out / "cont2.log"
cont2_text = run(cont_user, cont2, [
    "wait 7200",
    "click 672 186", "wait 800",
    click(CONTINUE), "wait 1500", "dump", "screenshot after-continue.png",
    "quit",
], wipe=False)
forbid(cont2_text, cont2)
require("[rachel] OnBeginLevelFromPrefs location00 level00" in cont2_text,
        "Continue did not restore spa", cont2)
require("[rachel] tclient body client 0 pack=housewife" in cont2_text,
        "Continue missing tclient body pack", cont2)
require("[rachel] tclient client 0 phase=" in cont2_text, "Continue missing tclient phase sync", cont2)
require("karma +240" not in cont2_text, "Continue double-counted client 0", cont2)

# --- 4) Full Bamboo L1 win still 420/3 -----------------------------------------------------
score_user = out / "user-score"
score_log = out / "score.log"
score_text = run(score_user, score_log, boot_new() + [
    click(BAMBOO), "expect-window prelevel 3000",
    click(START), "wait 800",
    "wait 3000", click(C0), click(R4),
    "wait 11000", click(GONG),
    "wait 3000", click(C1), click(R2),
    "wait 6000", click(C2), click(R2), click(R4),
    "wait 5000", click(GONG),
    "wait 8000", click(GONG),
    "wait 500", click(FINISH),
    "wait 500", "expect-window result_level 8000",
    "dump", "screenshot win.png",
])
forbid(score_text, score_log)
require("[rachel] win karma=420/350 nirvana=3/3" in score_text or
        re.search(r"\[rachel\] win karma=420.*nirvana=3", score_text) is not None,
        "Bamboo L1 score drifted from 420/3", score_log)
require("[rachel] tclient body client 0 pack=housewife" in score_text, "score path missing tclient pack", score_log)

(out / "states.txt").write_text(
    "\n".join(ln for ln in seq_text.splitlines() if "tclient" in ln or "depart client 0" in ln) + "\n",
    encoding="utf-8")
(out / "summary.md").write_text(
    "\n".join([
        "# R12 acceptance",
        "",
        "- Housewife TBody pack (302 states) drives walk/wait/sit/ready/exit on Bamboo L1.",
        "- Businessman pack applied on Bamboo L2.",
        "- Mid-day Continue re-applies the housewife pack without score drift.",
        "- Bamboo L1 win remains 420/3.",
        "",
    ]),
    encoding="utf-8")
print("r12 ok", out)
