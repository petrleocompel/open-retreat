"""Rachel's Retreat R6. Drinks and client incidents: buy/prep/serve water, juice and tea
on Tokyo L2, trauma easy/hard sprites with assistant help and timeout, and mid-day Continue
that restores drink ownership without double-counting trauma karma."""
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

PLAY = (672, 186)
START = (400, 470)
CONTINUE = (713, 570)
EXIT = (672, 339)
QUIT_YES = (281, 377)
# Tokyo Rain map dots: PLACE[1] + OFFSET[level] from check_rachel_r1.
TOKYO = (407, 251)
TOKYO_L2 = (407 - 103, 251 + 30)   # level01
TOKYO_L3 = (407 - 103, 251 - 26)   # level02
# zone01 waiting: client 1 (arrive 8, Drink+easy trauma) uses waiting index 1.
WAIT1 = (408, 189)
R3 = (508, 127)


def click(pt):
    return "click %d %d" % pt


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


# --- 1) Tokyo L2: buy water / juice / tea, serve water to a Drink client --------------------
water_user = out / "user-water"
water_log = out / "water.log"
water_text = run(water_user, water_log, [
    "wait 7200", click(PLAY), "wait 800",
    click(TOKYO_L2), "expect-window prelevel 4000",
    click(START), "wait 800",
    "lua OnClickImproveTab()",
    "lua OnDrinkDown('water_device')",
    "lua OnDrinkDown('juice_device')",
    "lua OnDrinkDown('tea_device')",
    "wait 3000",
    "wait 9000",
    click(WAIT1), "wait 200",
    "lua OnClickWaterDevice()",
    "wait 500",
    "screenshot water.png",
    "wait 500",
], seed=seed_tokyo_l2)
forbid(water_text, water_log)
require("[rachel] drinks water=" in water_text or "[rachel] OnDrinkDown water_device" in water_text,
        "drink config / OnDrinkDown missing", water_log)
require("[rachel] OnDrinkDown water_device" in water_text, "water buy missing", water_log)
require("[rachel] OnDrinkDown juice_device" in water_text, "juice buy missing", water_log)
require("[rachel] OnDrinkDown tea_device" in water_text, "tea buy missing", water_log)
require("[rachel] drink buy water" in water_text, "water purchase accounting missing", water_log)
require("[rachel] drink buy juice" in water_text, "juice purchase accounting missing", water_log)
require("[rachel] drink buy tea" in water_text, "tea purchase accounting missing", water_log)
require("[rachel] drink order client" in water_text and " water" in water_text,
        "water serve/order missing", water_log)
require("[rachel] sprite client" in water_text and "trauma_easy" in water_text,
        "trauma-easy sprite missing on Tokyo L2 Drink client", water_log)
require((out / "water.png").stat().st_size > 1000, "missing water.png", water_log)

# --- 2) Juice / tea prep on Tokyo L2 -------------------------------------------------------
juice_user = out / "user-juice"
juice_log = out / "juice.log"
juice_text = run(juice_user, juice_log, [
    "wait 7200", click(PLAY), "wait 800",
    click(TOKYO_L2), "expect-window prelevel 4000",
    click(START), "wait 800",
    "lua OnDrinkDown('juice_device')",
    "wait 2500",
    "lua OnClickJuiceDevice()",
    "wait 2500",
    "lua OnDrinkDown('tea_device')",
    "wait 2500",
    "lua OnClickTeaDevice()",
    "wait 3500",
    "screenshot juice.png",
    "wait 500",
], seed=seed_tokyo_l2)
forbid(juice_text, juice_log)
require("[rachel] drink prep start juice" in juice_text or "[rachel] drink prep complete juice" in juice_text,
        "juice prep missing", juice_log)
require("[rachel] drink prep complete juice" in juice_text, "juice prep complete missing", juice_log)
require("[rachel] drink prep complete tea" in juice_text, "tea prep complete missing", juice_log)
require((out / "juice.png").stat().st_size > 1000, "missing juice.png", juice_log)

# --- 3) Trauma assisted (hire assistant, call help) ----------------------------------------
assist_user = out / "user-assisted"
assist_log = out / "assisted.log"
assist_text = run(assist_user, assist_log, [
    "wait 7200", click(PLAY), "wait 800",
    click(TOKYO_L2), "expect-window prelevel 4000",
    click(START), "wait 800",
    "lua OnHireAssistantDown()",
    "wait 9000",
    click(WAIT1), "wait 200",
    "wait 6000",
    "screenshot assisted.png",
    "wait 500",
], seed=seed_tokyo_l2)
forbid(assist_text, assist_log)
require("[rachel] assistant hire" in assist_text, "assistant hire missing", assist_log)
require("[rachel] trauma call client" in assist_text and "assistant" in assist_text,
        "trauma assisted call missing", assist_log)
require("[rachel] trauma assisted client" in assist_text, "trauma assisted marker missing", assist_log)
require("[rachel] trauma resolved client" in assist_text, "trauma resolve missing", assist_log)
require((out / "assisted.png").stat().st_size > 1000, "missing assisted.png", assist_log)

# --- 4) Trauma timeout (no call) -----------------------------------------------------------
timeout_user = out / "user-timeout"
timeout_log = out / "timeout.log"
timeout_text = run(timeout_user, timeout_log, [
    "wait 7200", click(PLAY), "wait 800",
    click(TOKYO_L2), "expect-window prelevel 4000",
    click(START), "wait 800",
    # Client 1 arrives at 8s with easy trauma; wait_fail/window without a call.
    "wait 35000",
    "screenshot timeout.png",
    "wait 500",
], seed=seed_tokyo_l2)
forbid(timeout_text, timeout_log)
require("[rachel] sprite client" in timeout_text and "trauma" in timeout_text,
        "trauma sprite missing for timeout path", timeout_log)
require("[rachel] trauma timeout client" in timeout_text, "trauma timeout missing", timeout_log)
require((out / "timeout.png").stat().st_size > 1000, "missing timeout.png", timeout_log)

# --- 5) Hard trauma sprite (first Tokyo hard_trauma is L4 / level03 at arrive 160s) --------
TOKYO_L4 = (407 - 75, 251 - 73)  # OFFSET[3]


def seed_tokyo_l4(profile):
    seed_tokyo_l2(profile)
    prefs = Path(profile) / "profiles" / "Avery" / "prefs.txt"
    lines = prefs.read_text(encoding="utf-8").splitlines()
    for i in range(1, 3):
        flag = "location01level0%d\t1" % i
        if flag not in lines:
            lines.append(flag)
    lines = [ln if not ln.startswith("last_level") else "last_level\t2" for ln in lines]
    prefs.write_text("\n".join(lines) + "\n", encoding="utf-8")


hard_user = out / "user-hard"
hard_log = out / "trauma-hard.log"
hard_text = run(hard_user, hard_log, [
    "wait 7200", click(PLAY), "wait 800",
    click(TOKYO_L4), "expect-window prelevel 4000",
    click(START), "wait 800",
    "wait 165000",
    "screenshot trauma-hard.png",
    "wait 500",
], seed=seed_tokyo_l4)
forbid(hard_text, hard_log)
require("[rachel] sprite client" in hard_text and "trauma_hard" in hard_text,
        "trauma-hard sprite missing", hard_log)
require((out / "trauma-hard.png").stat().st_size > 1000, "missing trauma-hard.png", hard_log)

# --- 6) Continue mid-drink: no double trauma / restore devices -----------------------------
cont_user = out / "user-continue"
cont_log = out / "continue.log"
cont_text_a = run(cont_user, cont_log, [
    "wait 7200", click(PLAY), "wait 800",
    click(TOKYO_L2), "expect-window prelevel 4000",
    click(START), "wait 800",
    "lua OnDrinkDown('water_device')",
    "wait 2500",
    "wait 9000",
    click(WAIT1), "wait 200",
    "lua OnClickWaterDevice()",
    "wait 300",
    "screenshot continue-mid.png",
    "lua OnMainButtonDown()", "wait 500",
    click(EXIT), "expect-window yes_no_quit 2000",
    click(QUIT_YES), "wait 300",
], seed=seed_tokyo_l2)
forbid(cont_text_a, cont_log)
snap = cont_user / "profiles" / "Avery" / "spa_level.txt"
require(snap.is_file(), "spa_level.txt missing after mid-drink quit", cont_log)
saved = snap.read_text(encoding="utf-8")
require(saved.startswith("rachel-spa 3\n"), "snapshot is not v3", cont_log)
require("drinks owned=" in saved, "snapshot missing drinks line", cont_log)
require("drink_kind " in saved or "trauma_help " in saved, "snapshot missing incident fields", cont_log)
shutil.copy(snap, out / "continue-snapshot.txt")
trauma_a = cont_text_a.count("[rachel] trauma client ")

cont_log_b = out / "continue-resume.log"
script_b = cont_log_b.with_suffix(".script")
script_b.write_text("\n".join([
    "wait 7200",
    click(PLAY), "wait 800",
    click(CONTINUE), "wait 1500",
    "wait 4000",
    "screenshot continue.png",
    "wait 500",
]) + "\n", encoding="utf-8")
cmd_b = [str(args.openconche.resolve()), "--assets", str(assets), "--userdir", str(cont_user),
         "--headless", "--script", str(script_b), "--log", str(cont_log_b), "--log-input"]
proc_b = subprocess.run(cmd_b, timeout=_timeout(180), cwd=cont_user, stdout=subprocess.DEVNULL)
for image in cont_user.glob("*.png"):
    image.replace(out / image.name)
cont_text_b = cont_log_b.read_text(encoding="utf-8", errors="replace") if cont_log_b.is_file() else ""
require(proc_b.returncode == 0, "continue exited %s" % proc_b.returncode, cont_log_b)
forbid(cont_text_b, cont_log_b)
require("[rachel] OnBeginLevelFromPrefs" in cont_text_b or "[rachel] restore clients=" in cont_text_b,
        "Continue did not restore", cont_log_b)
require("pre_level_dialog" not in cont_text_b, "Continue opened pre-level instead of resume", cont_log_b)
trauma_b = cont_text_b.count("[rachel] trauma client ")
require(trauma_b == 0, "Continue re-applied trauma (double-count)", cont_log_b)
require((out / "continue.png").stat().st_size > 1000, "missing continue.png", cont_log_b)

# --- 7) Accounting summary -----------------------------------------------------------------
accounting = out / "accounting.log"
acc = ["trauma_a=%d trauma_b=%d" % (trauma_a, trauma_b)]
for label, text in (("water", water_text), ("juice", juice_text), ("assisted", assist_text),
                    ("timeout", timeout_text), ("continue", cont_text_a + "\n" + cont_text_b)):
    acc.append("=== %s ===" % label)
    for line in text.splitlines():
        if any(key in line for key in (
                "[rachel] OnDrinkDown", "[rachel] drink ", "[rachel] drinks ",
                "[rachel] trauma ", "[rachel] sprite ", "[rachel] restore ",
                "[rachel] level snapshot", "[rachel] OnClickWater", "[rachel] OnClickJuice",
                "[rachel] OnClickTea")):
            acc.append(line)
accounting.write_text("\n".join(acc) + "\n", encoding="utf-8")
print("R6 ok — see", out)
