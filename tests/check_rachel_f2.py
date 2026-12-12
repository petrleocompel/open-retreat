"""Rachel's Retreat F2. Bamboo Island level 1's real guru bar is 4 clients and 500 karma
(silver +50, gold +75 in configs/config.xml). The M4 win is 420 karma / 3 nirvana, so the crown
stays hidden. The level ends on that win, before the fourth client can be served, so the gold
crown is shown by the same dialog on a loose config overlay that lowers only those two thresholds
to 3 and 400. A second launch of that profile logs the saved award."""
import argparse
import os
from pathlib import Path
import shutil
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
real_assets = args.assets.resolve()

BAMBOO = (90, 453)
START = (400, 470)
C0, C1, C2 = (382, 230), (410, 244), (437, 260)
R4, R2 = (508, 247), (28, 127)
WIN_OK = (380, 437)

GURU_OLD = (
    "<guru>\n"
    "\t\t\t\t\t\t<client_nirvana value=\"4\"/>\n"
    "\t\t\t\t\t\t<manna value=\"500\"/>\n"
    "\t\t\t\t\t\t<silver value=\"50\"/>\n"
    "\t\t\t\t\t\t<gold value=\"75\"/>\n"
    "\t\t\t\t\t</guru>"
)
GURU_NEW = (
    "<guru>\n"
    "\t\t\t\t\t\t<client_nirvana value=\"3\"/>\n"
    "\t\t\t\t\t\t<manna value=\"400\"/>\n"
    "\t\t\t\t\t\t<silver value=\"50\"/>\n"
    "\t\t\t\t\t\t<gold value=\"75\"/>\n"
    "\t\t\t\t\t</guru>"
)


def click(pt):
    return "click %d %d" % pt


def read_pfp_text(pfp, want):
    data = pfp.read_bytes()
    if data[:4] != b"PFPK":
        raise SystemExit("not a PFPK archive: %s" % pfp)
    count = int.from_bytes(data[4:8], "little")
    pos = 8
    for _ in range(count):
        n = data[pos]
        pos += 1
        name = data[pos:pos + n].decode("latin-1").replace("\\", "/")
        pos += n
        off, size = int.from_bytes(data[pos:pos + 4], "little"), int.from_bytes(data[pos + 4:pos + 8], "little")
        pos += 8
        if name.lower() == want.lower():
            return data[off:off + size].decode("utf-8")
    raise SystemExit("missing %s in %s" % (want, pfp))


def win_steps(shot, award_name, award_count):
    steps = [
        "wait 7200",
        "expect-window nameedit 100", "type Avery", "expect-window enterok 100",
        "click 277 361", "wait 200",
        "click 672 186", "wait 17",
        "wait 1500", "click 738 575", "wait 400",
        click(BAMBOO), "expect-window prelevel 3000",
        click(START),
        # Same three services as M4's win, without the opening fail. Client 2 is offered to R2 while it is busy.
        "wait 3000", click(C0), click(R4),
        "wait 14000", click(C1), click(R2),
        "wait 6000", click(C2), click(R2), click(R4),
        "wait 12000", "expect-window result_level 8000",
        "wait 300", "dump", "screenshot " + shot,
        "expect-label guru_award_name " + award_name,
        "expect-label guru_award_count " + award_count,
        click(WIN_OK), "wait 800",
    ]
    return steps


def run(assets, user, log, steps):
    user.mkdir(parents=True, exist_ok=True)
    script = log.with_suffix(".script")
    script.write_text("\n".join(steps) + "\n", encoding="utf-8")
    cmd = [str(args.openconche.resolve()), "--assets", str(assets), "--userdir", str(user),
           "--headless", "--script", str(script), "--log", str(log), "--log-input"]
    proc = subprocess.run(cmd, timeout=_timeout(180), cwd=user, stdout=subprocess.DEVNULL)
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


def check_score(text, log):
    require("[rachel] depart client 2 station R4 karma +120 = 420 nirvana 3/3" in text, "the third service was not 420/3", log)
    require(text.count("[rachel] win karma=420/350 nirvana=3/3") == 1, "win did not resolve once at 420/3", log)
    require(text.count("[rachel] result scripts/result_level_dialog.lua") == 1, "win dialog was not opened", log)
    require("[rachel] hiscore offline 420 location00level00" in text, "offline hiscore was not 420", log)


# --- miss: the real PFP thresholds -------------------------------------------------
miss_user = out / "user-miss"
miss_log = out / "miss.log"
miss = run(real_assets, miss_user, miss_log, win_steps("miss.png", "", ""))
forbid(miss, miss_log)
require("[rachel] guru thresholds clients=4 karma=500 silver=50 gold=75" in miss,
        "the PFP guru table was not 4/500 silver 50 gold 75", miss_log)
check_score(miss, miss_log)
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

# --- hit: same route, guru thresholds lowered to what 420/3 actually reaches -------
xml = read_pfp_text(real_assets / "assets.pfp", "configs/config.xml").replace("\r\n", "\n").replace("\r", "\n")
require(GURU_OLD in xml, "the PFP guru block did not match Bamboo L1", miss_log)
patched = xml.replace(GURU_OLD, GURU_NEW, 1)
goals_at = patched.find("<goals>")
guru_at = patched.find("<guru>")
goals = patched[goals_at:guru_at]
require("value=\"3\"" in goals and "value=\"350\"" in goals, "the win goals were changed with the guru bar", miss_log)

fixture = Path(tempfile.mkdtemp(prefix="rachel-f2-", dir=out))
try:
    cad = real_assets.parent / "RachelsRetreat11-18.CAD"
    if cad.is_file():
        (fixture / cad.name).symlink_to(cad)
    assets = fixture / "assets"
    assets.mkdir()
    (assets / "assets.pfp").symlink_to(real_assets / "assets.pfp")
    cfg = assets / "configs"
    cfg.mkdir()
    (cfg / "config.xml").write_text(patched, encoding="utf-8")

    hit_user = out / "user-hit"
    hit_log = out / "hit.log"
    hit = run(assets, hit_user, hit_log, win_steps("hit.png", "GOLD!", "+75"))
    forbid(hit, hit_log)
    require("[rachel] guru thresholds clients=3 karma=400 silver=50 gold=75" in hit,
            "the overlay guru table was not used", hit_log)
    check_score(hit, hit_log)
    require("[rachel] result filled karma=420 nirvana=3 guru=GOLD! +75" in hit, "the gold crown was not filled", hit_log)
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
    require("GOLD! +75" in hit_scores and "420" in hit_scores, "hiscore.dat did not keep the crown", hit_log)
    require((out / "hit.png").is_file() and (out / "hit.png").stat().st_size > 1000, "missing hit.png", hit_log)
    shutil.copy(hit_user / "profiles" / "Avery" / "prefs.txt", out / "hit-prefs.txt")
    shutil.copy(hit_user / "hiscore.dat", out / "hit-hiscore.dat")

    reload_log = out / "reload.log"
    reload = run(assets, hit_user, reload_log, ["wait 1500"])
    forbid(reload, reload_log)
    require("[rachel] guru award location00level00 GOLD! +75" in reload,
            "relaunch did not report the saved crown", reload_log)
finally:
    shutil.rmtree(fixture, ignore_errors=True)

shutil.copy(miss_user / "profiles" / "Avery" / "prefs.txt", out / "miss-prefs.txt")
shutil.copy(miss_user / "hiscore.dat", out / "miss-hiscore.dat")
print("f2 ok", miss_log)
