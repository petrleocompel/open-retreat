"""Rachel's Retreat R5. Staff and Continue: HIRE-tab natives, idle-gated seating,
salaries on time_salary, no payday on Bamboo's 55s day, and mid-day Continue that
restores staff / purse / builds / payday epochs."""
import argparse
import os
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
CONTINUE = (713, 570)
EXIT = (672, 339)
QUIT_YES = (281, 377)
CELL0 = (28, 127)
WORKER = (176, 106)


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


def has_salary(text):
    return "[rachel] worker salary " in text or "[rachel] assistant salary " in text


# --- 1) HIRE tab natives seat a client -------------------------------------------------------
hire_user = out / "user-hire"
hire_log = out / "hire.log"
hire_text = run(hire_user, hire_log, [
    "wait 7200",
    "expect-window nameedit 100", "type Avery", "expect-window enterok 100",
    "click 277 361", "wait 200",
    click(PLAY), "wait 17",
    "wait 1500", "click 738 575", "wait 400",
    click(BAMBOO), "expect-window prelevel 3000",
    click(START), "wait 800",
    "lua OnClickHireTab()",
    "lua OnHireWorkmanDown()",
    "lua OnHireAssistantDown()",
    "wait 14000",
    "screenshot hire.png",
    "wait 500",
])
forbid(hire_text, hire_log)
require("[rachel] OnClickHireTab" in hire_text, "hire tab not wired", hire_log)
require("[rachel] OnHireWorkmanDown" in hire_text, "OnHireWorkmanDown not wired", hire_log)
require("[rachel] OnHireAssistantDown" in hire_text, "OnHireAssistantDown not wired", hire_log)
require("[rachel] worker hire cost=450" in hire_text, "worker hire missing", hire_log)
require("[rachel] assistant hire cost=450" in hire_text, "assistant hire missing", hire_log)
require("floor=0" in hire_text, "start_count floor clarification missing", hire_log)
require("[rachel] staff task seat client 0" in hire_text, "idle worker did not seat", hire_log)
require("[rachel] soother client 0" in hire_text, "soother missing", hire_log)
require("[rachel] worker assist client 0" in hire_text, "assist tip missing", hire_log)
require("[rachel] assistant mentoting client 0" in hire_text, "mentoting tip missing", hire_log)
require((out / "hire.png").stat().st_size > 1000, "missing hire.png", hire_log)

# --- 2) Payday on Tokyo (day 130s > time_salary 60) ----------------------------------------
pay_user = out / "user-payday"
pay_log = out / "payday.log"
pay_text = run(pay_user, pay_log, [
    "wait 7200", click(PLAY), "wait 800",
    click(TOKYO), "expect-window prelevel 4000",
    click(START), "wait 800",
    "lua OnHireWorkmanDown()",
    "lua OnHireAssistantDown()",
    "wait 65000",
    "screenshot payday.png",
    "wait 500",
], seed=seed_tokyo)
forbid(pay_text, pay_log)
require("[rachel] worker hire cost=450" in pay_text, "payday hire worker missing", pay_log)
require(has_salary(pay_text), "no salary after 60s on Tokyo", pay_log)
require("[rachel] worker salary -6" in pay_text, "worker payday missing", pay_log)
require("[rachel] assistant salary -6" in pay_text, "assistant payday missing", pay_log)
require((out / "payday.png").stat().st_size > 1000, "missing payday.png", pay_log)

# --- 3) Short Bamboo day (55s) never reaches payday ----------------------------------------
# Hired staff may auto-seat and win; the point is the 55s clock never crosses time_salary=60.
short_user = out / "user-short"
short_log = out / "short-day.log"
short_text = run(short_user, short_log, [
    "wait 7200",
    "expect-window nameedit 100", "type Mina", "expect-window enterok 100",
    "click 277 361", "wait 200",
    click(PLAY), "wait 17",
    "wait 1500", "click 738 575", "wait 400",
    click(BAMBOO), "expect-window prelevel 3000",
    click(START), "wait 800",
    "lua OnHireWorkmanDown()",
    "lua OnHireAssistantDown()",
    "wait 58000",
    "screenshot short-day.png",
    "wait 500",
])
forbid(short_text, short_log)
require("[rachel] worker hire cost=450" in short_text, "short-day hire missing", short_log)
require("[rachel] fail" in short_text or "[rachel] win" in short_text or "[rachel] clock paused" in short_text,
        "short day did not end", short_log)
require(not has_salary(short_text), "undeserved payday on 55s Bamboo day", short_log)
require((out / "short-day.png").stat().st_size > 1000, "missing short-day.png", short_log)

# --- 4) Continue mid-build -----------------------------------------------------------------
build_user = out / "user-resume-build"
build_log = out / "resume-build.log"
build_steps_a = [
    "wait 7200", click(PLAY), "wait 800",
    click(TOKYO), "expect-window prelevel 4000",
    click(START), "wait 500",
    "lua OnDownPlatformButton('1x1')",
    click(CELL0), "wait 100",
    "wait 2500",
    "screenshot resume-build-mid.png",
    "lua OnMainButtonDown()", "wait 500",
    click(EXIT), "expect-window yes_no_quit 2000",
    click(QUIT_YES), "wait 300",
]
build_text_a = run(build_user, build_log, build_steps_a, seed=seed_tokyo)
forbid(build_text_a, build_log)
require("[rachel] build platform cell=0" in build_text_a, "platform build not started", build_log)
require("[rachel] level snapshot saved" in build_text_a, "mid-build snapshot missing", build_log)
require("build complete platform" not in build_text_a.split("[rachel] level snapshot saved")[0],
        "platform finished before quit", build_log)
snap = build_user / "profiles" / "Avery" / "spa_level.txt"
require(snap.is_file(), "spa_level.txt missing after mid-build quit", build_log)
saved = snap.read_text(encoding="utf-8")
require(saved.startswith("rachel-spa 2\n") or saved.startswith("rachel-spa 3\n"),
        "snapshot is not v2/v3", build_log)
require("build kind=platform" in saved, "snapshot missing build queue", build_log)
require("purse " in saved and "workers " in saved, "snapshot missing staff/purse", build_log)
shutil.copy(snap, out / "resume-build-snapshot.txt")

build_log_b = out / "resume-build-continue.log"
build_steps_b = [
    "wait 7200",
    click(PLAY), "wait 800",
    click(CONTINUE), "wait 1500",
    "wait 7000",
    "screenshot resume-build.png",
    "wait 500",
]
# Reuse the same userdir so Continue finds the snapshot.
script_b = build_log_b.with_suffix(".script")
script_b.write_text("\n".join(build_steps_b) + "\n", encoding="utf-8")
cmd_b = [str(args.openconche.resolve()), "--assets", str(assets), "--userdir", str(build_user),
         "--headless", "--script", str(script_b), "--log", str(build_log_b), "--log-input"]
proc_b = subprocess.run(cmd_b, timeout=_timeout(180), cwd=build_user, stdout=subprocess.DEVNULL)
for image in build_user.glob("*.png"):
    image.replace(out / image.name)
build_text_b = build_log_b.read_text(encoding="utf-8", errors="replace") if build_log_b.is_file() else ""
require(proc_b.returncode == 0, "continue mid-build exited %s" % proc_b.returncode, build_log_b)
forbid(build_text_b, build_log_b)
require("[rachel] OnBeginLevelFromPrefs" in build_text_b or "[rachel] restore clients=" in build_text_b,
        "Continue did not restore mid-build", build_log_b)
require("builds=" in build_text_b or "build complete platform" in build_text_b,
        "mid-build restore/complete missing", build_log_b)
require("[rachel] build complete platform cell=0" in build_text_b,
        "platform did not finish after Continue", build_log_b)
require((out / "resume-build.png").stat().st_size > 1000, "missing resume-build.png", build_log_b)

# --- 5) Continue mid-day staff -------------------------------------------------------------
staff_user = out / "user-resume-staff"
staff_log = out / "resume-staff.log"
staff_text_a = run(staff_user, staff_log, [
    "wait 7200",
    "expect-window nameedit 100", "type Pia", "expect-window enterok 100",
    "click 277 361", "wait 200",
    click(PLAY), "wait 17",
    "wait 1500", "click 738 575", "wait 400",
    click(BAMBOO), "expect-window prelevel 3000",
    click(START), "wait 800",
    "lua OnHireWorkmanDown()",
    "lua OnHireAssistantDown()",
    "wait 8000",
    "screenshot resume-staff-mid.png",
    "lua OnMainButtonDown()", "wait 500",
    click(EXIT), "expect-window yes_no_quit 2000",
    click(QUIT_YES), "wait 300",
])
forbid(staff_text_a, staff_log)
staff_snap = staff_user / "profiles" / "Pia" / "spa_level.txt"
require(staff_snap.is_file(), "staff snapshot missing", staff_log)
staff_saved = staff_snap.read_text(encoding="utf-8")
require("workers 1" in staff_saved and "assistants 1" in staff_saved, "snapshot staff counts wrong", staff_log)
require("purse 3100" in staff_saved or "purse 2860" in staff_saved or "purse " in staff_saved,
        "snapshot purse missing", staff_log)
shutil.copy(staff_snap, out / "resume-staff-snapshot.txt")

staff_log_b = out / "resume-staff-continue.log"
script_sb = staff_log_b.with_suffix(".script")
script_sb.write_text("\n".join([
    "wait 7200",
    click(PLAY), "wait 800",
    click(CONTINUE), "wait 1500",
    "wait 4000",
    "screenshot resume-staff.png",
    "wait 500",
]) + "\n", encoding="utf-8")
cmd_sb = [str(args.openconche.resolve()), "--assets", str(assets), "--userdir", str(staff_user),
          "--headless", "--script", str(script_sb), "--log", str(staff_log_b), "--log-input"]
proc_sb = subprocess.run(cmd_sb, timeout=_timeout(180), cwd=staff_user, stdout=subprocess.DEVNULL)
for image in staff_user.glob("*.png"):
    image.replace(out / image.name)
staff_text_b = staff_log_b.read_text(encoding="utf-8", errors="replace") if staff_log_b.is_file() else ""
require(proc_sb.returncode == 0, "continue staff exited %s" % proc_sb.returncode, staff_log_b)
forbid(staff_text_b, staff_log_b)
require("workers=1" in staff_text_b and "assistants=1" in staff_text_b,
        "Continue did not restore staff roster", staff_log_b)
require("pre_level_dialog" not in staff_text_b, "Continue opened pre-level instead of resume", staff_log_b)
require((out / "resume-staff.png").stat().st_size > 1000, "missing resume-staff.png", staff_log_b)

# --- 6) Snapshot diffs summary -------------------------------------------------------------
diff = out / "snapshot-diffs.txt"
lines = [
    "=== resume-build snapshot ===",
    (out / "resume-build-snapshot.txt").read_text(encoding="utf-8"),
    "=== resume-staff snapshot ===",
    (out / "resume-staff-snapshot.txt").read_text(encoding="utf-8"),
]
diff.write_text("\n".join(lines), encoding="utf-8")
require("worker_epoch" in diff.read_text(encoding="utf-8"), "payday clock not in snapshot", diff)
require("patience " in diff.read_text(encoding="utf-8") or "wish " in diff.read_text(encoding="utf-8"),
        "client wish/patience not in snapshot", diff)

accounting = out / "accounting.log"
acc = []
for label, text in (("hire", hire_text), ("payday", pay_text), ("short-day", short_text),
                    ("resume-build", build_text_a + "\n" + build_text_b),
                    ("resume-staff", staff_text_a + "\n" + staff_text_b)):
    acc.append("=== %s ===" % label)
    for line in text.splitlines():
        if any(key in line for key in (
                "[rachel] OnClickHire", "[rachel] OnHire", "[rachel] worker hire",
                "[rachel] assistant hire", "[rachel] staff task", "[rachel] worker salary",
                "[rachel] assistant salary", "[rachel] build ", "[rachel] restore ",
                "[rachel] level snapshot", "[rachel] soother ", "[rachel] play ")):
            acc.append(line)
accounting.write_text("\n".join(acc) + "\n", encoding="utf-8")
print("R5 ok — see", out)
