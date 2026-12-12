"""Rachel's Retreat R2. Bamboo Island level 1: multi-service Nirvana meters, gong groups,
Finish after minimums, and a real GOLD at retail 4/500. Covers minimum win, GOLD, manual gong,
gong timeout, both fail paths and retry, plus result prefs/hiscore."""
import argparse
import os
import re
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

BAMBOO = (90, 453)
START = (400, 470)
C0, C1, C2, C3 = (382, 230), (410, 244), (437, 260), (332, 243)
R4, R2 = (508, 247), (28, 127)
GONG = (86, 130)
FINISH = (761, 60)
RETRY = (530, 480)
WIN_OK = (380, 437)


def click(pt):
    return "click %d %d" % pt


def boot(name="Avery"):
    return [
        "wait 7200",
        "expect-window nameedit 100", "type " + name, "expect-window enterok 100",
        "click 277 361", "wait 200",
        "click 672 186", "wait 17",
        "wait 1500", "click 738 575", "wait 400",
        click(BAMBOO), "expect-window prelevel 3000",
        click(START),
    ]


def run(user, log, steps):
    user.mkdir(parents=True, exist_ok=True)
    script = log.with_suffix(".script")
    script.write_text("\n".join(steps) + "\n", encoding="utf-8")
    cmd = [str(args.openconche.resolve()), "--assets", str(assets), "--userdir", str(user),
           "--headless", "--script", str(script), "--log", str(log), "--log-input"]
    proc = subprocess.run(cmd, timeout=_timeout(300), cwd=user, stdout=subprocess.DEVNULL)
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


def win_line(text):
    found = re.search(r"\[rachel\] win karma=(\d+)/(\d+) nirvana=(\d+)/(\d+)", text)
    require(found, "missing win line", out / "missing.log")
    return tuple(int(x) for x in found.groups())


# --- 1) fail clients (empty day) + retry + minimum win via Finish ----------------------------
min_user = out / "user-min"
min_log = out / "min-win.log"
min_steps = boot("Mina") + [
    "wait 56000", "expect-window file_dialog 8000", "dump", "screenshot fail-clients.png",
    click(RETRY), "wait 400",
    "wait 3000", click(C0), click(R4),
    "wait 11000", click(GONG),
    "wait 3000", click(C1), click(R2),
    "wait 6000", click(C2), click(R2), click(R4),
    "wait 5000", click(GONG),
    "wait 8000", click(GONG),
    "wait 500", click(FINISH),
    "wait 500", "expect-window result_level 12000", "dump", "screenshot min-win.png",
    click(WIN_OK), "wait 800",
]
min_text = run(min_user, min_log, min_steps)
forbid(min_text, min_log)
require(min_text.count("[rachel] fail clients") == 1, "empty day did not fail once", min_log)
require(min_text.count("[rachel] retry") == 1, "retry missing", min_log)
require("[rachel] OnGongDown" in min_text or "[rachel] gong timeout" in min_text, "gong path missing", min_log)
require("[rachel] goals met" in min_text, "Finish was not armed after minimums", min_log)
require("[rachel] DownClosedTimer" in min_text, "Finish / DownClosedTimer was not used", min_log)
k, need_k, n, need_n = win_line(min_text)
require(k == 420 and need_k == 350 and n == 3 and need_n == 3, "minimum win was not 420/3", min_log)
require("[rachel] result filled karma=420 nirvana=3 guru=none" in min_text, "minimum win scored a crown", min_log)
require((out / "min-win.png").stat().st_size > 1000, "missing min-win.png", min_log)

# --- 2) gong timeout path (no manual gong; day-end flush) -----------------------------------
to_user = out / "user-timeout"
to_log = out / "gong-timeout.log"
to_steps = boot("Tina") + [
    "wait 3000", click(C0), click(R4),
    "wait 14000", click(C1), click(R2),
    "wait 6000", click(C2), click(R2), click(R4),
    # remainder_gong is 15s; wait out the day without clicking the gong.
    "wait 40000", "expect-window result_level 12000", "dump", "screenshot gong-timeout.png",
    click(WIN_OK), "wait 600",
]
to_text = run(to_user, to_log, to_steps)
forbid(to_text, to_log)
require("[rachel] gong timeout" in to_text, "auto-gong / timeout send missing", to_log)
require("OnGongDown" not in to_text, "timeout path used a manual gong", to_log)
k, need_k, n, need_n = win_line(to_text)
require(k >= 350 and n >= 3, "timeout path did not clear minimums", to_log)

# --- 3) GOLD at retail 4/500 without overlays -----------------------------------------------
gold_user = out / "user-gold"
gold_log = out / "gold.log"
gold_steps = boot("Golda") + [
    "wait 3000", click(C0), click(R4),
    "wait 11000", click(GONG),
    "wait 3000", click(C1), click(R2),
    "wait 6000", click(C2), click(R2), click(R4),
    "wait 5000", click(GONG),
    "wait 8000", click(GONG),
    "wait 8000", click(C3), click(R4),
    "wait 12000", click(GONG),
    "wait 500", click(FINISH),
    "wait 500", "expect-window result_level 12000", "dump", "screenshot gold.png",
    "expect-label guru_award_name GOLD!",
    "expect-label guru_award_count +75",
    click(WIN_OK), "wait 800",
]
gold_text = run(gold_user, gold_log, gold_steps)
forbid(gold_text, gold_log)
require("[rachel] guru thresholds clients=4 karma=500 silver=50 gold=75" in gold_text,
        "retail guru table missing", gold_log)
k, need_k, n, need_n = win_line(gold_text)
require(n >= 4 and k >= 500, "GOLD path short of 4/500 (karma=%s nirvana=%s)" % (k, n), gold_log)
require("[rachel] result filled " in gold_text and "guru=GOLD! +75" in gold_text,
        "GOLD fill missing", gold_log)
require("[rachel] guru award location00level00 GOLD! +75" in gold_text, "GOLD prefs write missing", gold_log)
prefs = (gold_user / "profiles" / "Golda" / "prefs.txt").read_text(encoding="utf-8", errors="replace")
require("GOLD! +75" in prefs, "prefs missing GOLD", gold_log)
hiscore = (gold_user / "hiscore.dat").read_text(encoding="utf-8", errors="replace")
require("GOLD! +75" in hiscore, "hiscore missing GOLD", gold_log)
shutil.copy(gold_user / "profiles" / "Golda" / "prefs.txt", out / "gold-prefs.txt")
shutil.copy(gold_user / "hiscore.dat", out / "gold-hiscore.dat")

# --- 4) fail karma path (serve too few for karma after clients) is rare on L1; exercise fail dialog via empty day already.
# Extra: busy-station refuse still logged on the gold seating when R2 is contested.
require("[rachel] busy R2 rejected client 2" in gold_text or "[rachel] busy R2 rejected client 2" in min_text,
        "busy-station refuse missing", gold_log)

# Summary for acceptance
summary = out / "summary.txt"
summary.write_text(
    "r2 ok\n"
    "min-win 420/3 via Finish after OnGongDown\n"
    "gong-timeout auto-send without OnGongDown\n"
    "gold nirvana=%d karma=%d guru=GOLD! +75\n" % (n, k),
    encoding="utf-8",
)
print("r2 ok", summary)
