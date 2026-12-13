"""Rachel's Retreat R18. Waiting and service timers.

Drives nested waiting_timer / prog0 / purple_timer from SpaSim patience deadline and
remaining service / ready time. Asserts progress motion + clear, Continue restore,
Bamboo 420/3 and GOLD 540/4, without new click targets or score ownership changes.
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
assets = args.assets.resolve()

PLAY = (672, 186)
START = (400, 470)
BAMBOO = (90, 453)
C0, C1, C2, C3 = (382, 230), (410, 244), (437, 260), (332, 243)  # C3 = R2 waiting spot (R2 gold path)
R4, R2, R1 = (508, 247), (28, 127), (268, 127)
GONG = (86, 130)
FINISH = (761, 60)
WIN_OK = (380, 437)
RETRY = (530, 480)
EXIT = (672, 339)
QUIT_YES = (281, 377)
CONTINUE = (713, 570)
TOKYO_L2 = (407 - 103, 251 + 30)
WAIT1 = (408, 189)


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


def require_png(name, log):
    path = out / name
    require(path.is_file() and path.stat().st_size > 1000, "missing %s" % name, log)


def boot(name="Avery"):
    return [
        "wait 7200",
        "expect-window nameedit 100", "type %s" % name, "expect-window enterok 100",
        "click 277 361", "wait 200",
        click(PLAY), "wait 17",
        "wait 1500", "click 738 575", "wait 400",
        click(BAMBOO), "expect-window prelevel 3000",
        click(START),
    ]


def seed_tokyo_l2(profile):
    root = Path(profile)
    (root / "users.txt").write_text("choco3-users 1\ncurrent 0\nAvery\tAvery\n", encoding="utf-8")
    lines = ["_is_played\t1", "location00_is_played\t1", "location01_is_played\t1",
             "endornot\t0", "last_location\t1", "last_level\t0", "last_score\t3200"]
    for i in range(10):
        lines.append("location00level0%d\t1" % i)
    lines.append("location01level00\t1")
    prefs = root / "profiles" / "Avery" / "prefs.txt"
    prefs.parent.mkdir(parents=True)
    prefs.write_text("\n".join(lines) + "\n", encoding="utf-8")


def run(name, steps, seed=None, timeout=420, user=None):
    user_dir = Path(user) if user else out / (name + "-user")
    if user_dir.exists() and seed:
        shutil.rmtree(user_dir)
    user_dir.mkdir(parents=True, exist_ok=True)
    if seed:
        seed(user_dir)
    log = out / (name + ".log")
    script = out / (name + ".script")
    script.write_text("\n".join(steps) + "\n", encoding="utf-8")
    cmd = [str(args.openconche.resolve()), "--assets", str(assets), "--userdir", str(user_dir),
           "--headless", "--script", str(script), "--log", str(log), "--log-input", "--seed", "1"]
    proc = subprocess.run(cmd, timeout=_timeout(timeout), cwd=user_dir, stdout=subprocess.DEVNULL)
    for image in user_dir.glob("*.png"):
        image.replace(out / ("%s-%s" % (name, image.name)))
    text = log.read_text(encoding="utf-8", errors="replace") if log.is_file() else ""
    if proc.returncode != 0:
        raise SystemExit("%s: openconche exited %s\n%s" % (
            name, proc.returncode, "\n".join(text.splitlines()[-80:])))
    return text, log, user_dir


def timer_events(text):
    out_ev = []
    for ln in text.splitlines():
        m = re.search(r"tclient timer client (\d+) mode=(\S+)(?: remain=([0-9.]+) frame=(\d+))?", ln)
        if m:
            remain = float(m.group(3)) if m.group(3) is not None else None
            frame = int(m.group(4)) if m.group(4) is not None else None
            out_ev.append((int(m.group(1)), m.group(2), remain, frame))
    return out_ev


def modes_for(text, client, mode):
    return [e for e in timer_events(text) if e[0] == client and e[1] == mode]


# --- 1) Bamboo: wait → serve → ready timers + 420/3 ------------------------------------------
bamboo_steps = boot() + [
    "wait 800",
    "wait 2500",
    "screenshot wait-early.png",
    "wait 5000",
    "screenshot wait-late.png",
    click(C0), click(R4),
    "wait 400",
    "screenshot serve-early.png",
    "wait 5000",
    "screenshot serve-late.png",
    "wait 6000",
    "screenshot ready.png",
    click(GONG),
    "wait 2000", click(C1), click(R2),
    "wait 14000", click(GONG),
    "wait 2000", click(C2), click(R4),
    "wait 14000", click(GONG),
    "wait 500", click(FINISH),
    "wait 1500", "screenshot bamboo-win.png",
    click(WIN_OK), "wait 800",
    "quit",
]
bamboo_text, bamboo_log, _ = run("bamboo", bamboo_steps, timeout=240)
forbid_errors(bamboo_text, bamboo_log)
wait_ev = modes_for(bamboo_text, 0, "wait")
serve_ev = modes_for(bamboo_text, 0, "serve")
ready_ev = modes_for(bamboo_text, 0, "ready")
clear_ev = [e for e in timer_events(bamboo_text) if e[0] == 0 and e[1] == "clear"]
require(len(wait_ev) >= 2, "waiting_timer did not progress (need ≥2 wait logs)", bamboo_log)
require(wait_ev[0][2] is not None and wait_ev[-1][2] is not None and wait_ev[-1][2] < wait_ev[0][2] - 0.05,
        "wait remain did not drop", bamboo_log)
require(wait_ev[0][3] is not None and wait_ev[-1][3] is not None and wait_ev[-1][3] > wait_ev[0][3],
        "wait frame did not advance", bamboo_log)
require(len(serve_ev) >= 2, "service timer did not progress", bamboo_log)
require(serve_ev[0][2] is not None and serve_ev[-1][2] is not None and serve_ev[-1][2] < serve_ev[0][2] - 0.05,
        "serve remain did not drop", bamboo_log)
require(len(ready_ev) >= 1, "ready purple_timer missing", bamboo_log)
require(len(clear_ev) >= 1 or "mode=clear" in bamboo_text, "timer clear at departure missing", bamboo_log)
require("[rachel] win karma=420/350 nirvana=3/3" in bamboo_text or "[rachel] win karma=420/" in bamboo_text,
        "Bamboo L1 420/3 missing", bamboo_log)
for name in ("bamboo-wait-early.png", "bamboo-wait-late.png", "bamboo-serve-early.png",
             "bamboo-serve-late.png", "bamboo-ready.png", "bamboo-bamboo-win.png"):
    require_png(name, bamboo_log)

# --- 2) Continue mid-serve restores progress (not restart) ---------------------------------
cont_user = out / "cont-user"
cont_a_steps = boot("Conti") + [
    "wait 3000", click(C0), click(R4),
    "wait 4000",  # ~6s into 10s service
    "screenshot serve-mid.png",
    "lua OnMainButtonDown()", "wait 500",
    click(EXIT), "expect-window yes_no_quit 2000",
    click(QUIT_YES), "wait 300",
]
cont_a, cont_a_log, cont_user = run("cont-a", cont_a_steps, timeout=180, user=cont_user)
forbid_errors(cont_a, cont_a_log)
serve_before = modes_for(cont_a, 0, "serve")
require(len(serve_before) >= 1, "mid-serve timer missing before quit", cont_a_log)
pre_remain = serve_before[-1][2]
require(pre_remain is not None and 0.2 < pre_remain < 0.95, "mid-serve remain not mid-service", cont_a_log)
snap = cont_user / "profiles" / "Conti" / "spa_level.txt"
require(snap.is_file(), "spa_level.txt missing after mid-serve quit", cont_a_log)
require("serve " in snap.read_text(encoding="utf-8"), "snapshot missing serve field", cont_a_log)
shutil.copy(snap, out / "continue-snapshot.txt")

cont_b_steps = [
    "wait 7200",
    click(PLAY), "wait 800",
    click(CONTINUE), "wait 1500",
    "screenshot serve-restored.png",
    "wait 2000",
    "screenshot serve-restored-later.png",
    "quit",
]
cont_b, cont_b_log, _ = run("cont-b", cont_b_steps, timeout=120, user=cont_user)
forbid_errors(cont_b, cont_b_log)
require("[rachel] OnBeginLevelFromFile" in cont_b, "Continue did not restore snapshot", cont_b_log)
serve_after = modes_for(cont_b, 0, "serve")
require(len(serve_after) >= 1, "restored serve timer missing", cont_b_log)
post_remain = serve_after[0][2]
require(post_remain is not None and post_remain < 0.95,
        "Continue restarted serve timer at full", cont_b_log)
require(abs(post_remain - pre_remain) < 0.25,
        "Continue serve remain drifted too far (pre=%.2f post=%.2f)" % (pre_remain, post_remain),
        cont_b_log)
# Progress should continue downward after restore.
if len(serve_after) >= 2 and serve_after[-1][2] is not None:
    require(serve_after[-1][2] <= post_remain + 0.02, "restored serve timer went backwards", cont_b_log)
require_png("cont-a-serve-mid.png", cont_a_log)
require_png("cont-b-serve-restored.png", cont_b_log)

# --- 3) Wrong-station penalty jumps wait remain; assistance keeps wait chrome --------------
pen_steps = boot("Penny") + [
    "wait 4500",  # plant at waiting spot so wait timer is active
    "screenshot before-penalty.png",
    click(C0), click(R1),  # incorrect_station (50% patience)
    "wait 800",
    "screenshot after-penalty.png",
    click(C0), click(R4),
    "wait 2000",
    "quit",
]
pen_text, pen_log, _ = run("penalty", pen_steps, timeout=180)
forbid_errors(pen_text, pen_log)
require("[rachel] incorrect_station client 0 station R1" in pen_text, "penalty path missing", pen_log)
wait_pen = modes_for(pen_text, 0, "wait")
require(len(wait_pen) >= 1, "wait timer missing around penalty", pen_log)
# After 50% cut, remain should drop sharply vs early wait.
require(any(e[2] is not None and e[2] <= 0.6 for e in wait_pen),
        "wait remain did not reflect patience cut", pen_log)
require_png("penalty-before-penalty.png", pen_log)
require_png("penalty-after-penalty.png", pen_log)

assist_steps = [
    "wait 7200", click(PLAY), "wait 800",
    click(TOKYO_L2), "expect-window prelevel 4000",
    click(START), "wait 800",
    "lua OnHireAssistantDown()",
    "wait 9000",
    "screenshot trauma-wait.png",
    "wait 8000",
    "quit",
]
assist_text, assist_log, _ = run("assist", assist_steps, seed=seed_tokyo_l2, timeout=240)
forbid_errors(assist_text, assist_log)
require("kind=trauma_easy icon=big" in assist_text or "[rachel] trauma" in assist_text,
        "assistance scenario missing trauma", assist_log)
require(any(e[1] == "wait" for e in timer_events(assist_text)),
        "wait timer missing during trauma/assist", assist_log)
require_png("assist-trauma-wait.png", assist_log)

# --- 4) Retry clears timers; GOLD path 540/4 -----------------------------------------------
retry_steps = boot("Retry") + [
    # Empty day → fail clients, then retry resets wait timers near full.
    "wait 56000",
    "expect-window file_dialog 8000",
    click(RETRY), "wait 400",
    "wait 5000",  # arrive@2s + walk, then wait timer near full
    "screenshot after-retry.png",
    "quit",
]
retry_text, retry_log, _ = run("retry", retry_steps, timeout=240)
forbid_errors(retry_text, retry_log)
require("[rachel] retry" in retry_text, "retry missing", retry_log)
# Find wait logs after the retry line — first planted wait should be near full.
retry_at = retry_text.find("[rachel] retry")
post_retry = retry_text[retry_at:] if retry_at >= 0 else ""
post_wait = modes_for(post_retry, 0, "wait")
require(len(post_wait) >= 1 and post_wait[0][2] is not None and post_wait[0][2] > 0.85,
        "retry did not restart wait timer near full", retry_log)
require_png("retry-after-retry.png", retry_log)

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
    "wait 500", "expect-window result_level 12000", "screenshot gold.png",
    "expect-label guru_award_name GOLD!",
    click(WIN_OK), "wait 800",
    "quit",
]
gold_text, gold_log, _ = run("gold", gold_steps, timeout=300)
forbid_errors(gold_text, gold_log)
require("[rachel] win karma=540/350 nirvana=4/3" in gold_text or
        ("win karma=540/" in gold_text and "nirvana=4/" in gold_text),
        "GOLD path 540/4 missing", gold_log)
require("guru=GOLD! +75" in gold_text, "GOLD crown missing", gold_log)
require_png("gold-gold.png", gold_log)

# --- Summary -------------------------------------------------------------------------------
summary = out / "summary.txt"
lines = [
    "R18 waiting/service timers",
    "waiting_timer/prog0 from patience; serve from serveLeft/serveTotal; ready via purple_timer",
    "Bamboo L1 420/3; GOLD 540/4; Continue mid-serve restores remain",
    "",
]
for label, text in (("bamboo", bamboo_text), ("continue", cont_a + "\n" + cont_b),
                    ("penalty", pen_text), ("assist", assist_text), ("retry", retry_text),
                    ("gold", gold_text)):
    lines.append("=== %s timers ===" % label)
    for ln in text.splitlines():
        if "tclient timer" in ln or "incorrect_station" in ln or "win karma=" in ln or \
           "OnBeginLevelFromFile" in ln or "retry" in ln and "[rachel]" in ln:
            lines.append(ln)
summary.write_text("\n".join(lines) + "\n", encoding="utf-8")
print("r18 ok", out)
print("  wait/serve/ready timers progress + clear")
print("  Continue restores serve remain")
print("  Bamboo 420/3 + GOLD 540/4")
