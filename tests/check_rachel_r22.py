"""Rachel's Retreat R22. Map day numbers / crowns and Trophy Room.

Retail (FUN_004ca4a0 / FUN_004cb510):
- Day labels are absolute 1..50 via sprintf "%d" (level+1 + location*10), not template "10-10".
- Completed days use state normal + crown_gold_s / crown_silver_s / empty; frontier uses current + number.
- OnTrophiesButtonDown: menu 0xf, map 0x10; OnTrophyRoomClose posts 0x11.
- Trophy shelf prefs trg_* / tr_upgrades; verifiable grants: Bridge (all retreats), Gold Crown (50 GOLD).

Evidence: work/r22/acceptance/ (map screenshots, trophy open/list).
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
parser.add_argument(
    "--from-r20",
    type=Path,
    default=None,
    help="R20 acceptance dir (or campaign profile); default work/r20/acceptance",
)
args = parser.parse_args()
out = args.workdir.resolve()
out.mkdir(parents=True, exist_ok=True)
assets = args.assets.resolve()

PLAY = (672, 186)
TROPHIES_MAP = (154, 576)
TROPHIES_MENU = (400, 420)  # approximate; menu trophies button — use lua if needed
CLOSE = (738, 575)


def click(pt):
    return "click %d %d" % pt


def require(ok, message, log):
    if not ok:
        raise SystemExit(message + " (see %s)" % log)


def forbid(text, log):
    for bad in ("[lua-error]", "[native-error]", "[engine-error]", "Main died", "[unimplemented",
                "is made late", "is not in the assets", "#####"):
        require(bad not in text, bad, log)


def ensure_profile(path):
    if path.exists():
        shutil.rmtree(path)
    path.mkdir(parents=True)


def write_users(profile, name="Avery"):
    (Path(profile) / "users.txt").write_text(
        "choco3-users 1\ncurrent 0\n%s\t%s\n" % (name, name), encoding="utf-8")


def read_prefs(profile, name="Avery"):
    return (Path(profile) / "profiles" / name / "prefs.txt").read_text(encoding="utf-8")


def write_prefs(profile, text, name="Avery"):
    path = Path(profile) / "profiles" / name / "prefs.txt"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8")


def pref_value(text, key, default=""):
    for line in text.splitlines():
        if line.startswith(key + "\t"):
            return line.split("\t", 1)[1]
    return default


def set_pref(text, key, value):
    lines, found = [], False
    for line in text.splitlines():
        if line.startswith(key + "\t"):
            lines.append("%s\t%s" % (key, value))
            found = True
        else:
            lines.append(line)
    if not found:
        lines.append("%s\t%s" % (key, value))
    return "\n".join(lines) + "\n"


def find_r20_profile():
    if args.from_r20:
        p = args.from_r20.resolve()
        if (p / "profiles" / "Avery" / "prefs.txt").is_file():
            return p
        if (p / "campaign" / "profiles" / "Avery" / "prefs.txt").is_file():
            return p / "campaign"
        raise SystemExit("--from-r20 does not contain profiles/Avery/prefs.txt: %s" % p)
    for candidate in (
        Path("work/r20/acceptance/campaign").resolve(),
        Path("work/r20/acceptance").resolve(),
    ):
        if (candidate / "profiles" / "Avery" / "prefs.txt").is_file():
            return candidate
    raise SystemExit("R20 campaign prefs missing; pass --from-r20 or run check_rachel_r20 first")


def copy_profile(src_profile, dst_profile):
    ensure_profile(dst_profile)
    src = Path(src_profile) / "profiles" / "Avery"
    dst = Path(dst_profile) / "profiles" / "Avery"
    dst.mkdir(parents=True, exist_ok=True)
    shutil.copy2(src / "prefs.txt", dst / "prefs.txt")
    write_users(dst_profile)
    for path in src.glob("retreat_*.txt"):
        shutil.copy2(path, dst / path.name)
    his = Path(src_profile) / "hiscore.dat"
    if his.is_file():
        shutil.copy2(his, Path(dst_profile) / "hiscore.dat")


def boot_returning():
    return ["wait 7200", click(PLAY), "wait 800"]


def run(profile, steps, name, timeout):
    script = out / (name + ".script")
    log = out / (name + ".log")
    script.write_text("\n".join(steps) + "\n", encoding="utf-8")
    cmd = [str(args.openconche.resolve()), "--assets", str(assets), "--userdir", str(profile),
           "--headless", "--script", str(script), "--log", str(log), "--log-input", "--seed", "1"]
    proc = subprocess.run(cmd, timeout=_timeout(timeout), cwd=profile, stdout=subprocess.DEVNULL)
    for image in Path(profile).glob("*.png"):
        image.replace(out / image.name)
    text = log.read_text(encoding="utf-8", errors="replace") if log.is_file() else ""
    return text, log, proc.returncode


def require_ordered(text, needles, log):
    at = 0
    for needle in needles:
        found = text.find(needle, at)
        require(found >= 0, "missing %r" % needle, log)
        at = found + len(needle)


def parse_map_days(text):
    m = re.search(r"\[rachel\] map days (.+)", text)
    require(m, "missing map days log", out)
    out_map = {}
    for part in m.group(1).split():
        if "=" not in part:
            continue
        k, v = part.split("=", 1)
        out_map[k] = v
    return out_map


def parse_map_crowns(text):
    m = re.search(r"\[rachel\] map crowns (.+)", text)
    if not m:
        return {}
    out_map = {}
    for part in m.group(1).split():
        if "=" not in part:
            continue
        k, v = part.split("=", 1)
        out_map[k] = v
    return out_map


# --- 1) Mid-campaign map: real day numbers + earned crowns (R20 save) ----------------------
r20 = find_r20_profile()
map_user = out / "map-crowns"
copy_profile(r20, map_user)
prefs0 = read_prefs(map_user)
require(pref_value(prefs0, "guru_location00level00").startswith("GOLD"),
        "R20 seed missing bamboo L1 GOLD", out)
require("SILVER" in pref_value(prefs0, "guru_location00level07", ""),
        "R20 seed missing a SILVER crown for map paint", out)

map_steps = boot_returning() + [
    "dump",
    "screenshot map-days.png",
    "wait 200",
]
map_text, map_log, map_rc = run(map_user, map_steps, "map-crowns", 60)
require(map_rc == 0, "map-crowns exited %s" % map_rc, map_log)
forbid(map_text, map_log)
require("CanlMapScreen" in map_text, "did not reach map", map_log)
days = parse_map_days(map_text)
require("location00level00" in days and days["location00level00"] == "1",
        "bamboo L1 day label want 1 got %r" % days.get("location00level00"), map_log)
require("location00level09" in days and days["location00level09"] == "10",
        "bamboo L10 day label want 10", map_log)
require(all(v != "10-10" for v in days.values()), "template 10-10 still present in map days", map_log)
crowns = parse_map_crowns(map_text)
require(crowns.get("location00level00") == "G", "bamboo L1 should show GOLD crown", map_log)
require(crowns.get("location00level07") == "S", "bamboo L8 should show SILVER crown", map_log)
# R20 bamboo L6 (index 5) is an ordinary win — done, open, but no guru crown.
require("location00level05" in days, "bamboo L6 missing from map days", map_log)
require("location00level05" not in crowns, "ordinary win painted a crown", map_log)
shutil.copy(Path(map_user) / "profiles" / "Avery" / "prefs.txt", out / "map-crowns-prefs.txt")

# --- 2) Trophy Room from map: open, list awards, close ------------------------------------
trophy_user = out / "trophy-room"
copy_profile(r20, trophy_user)
# Seed a few shelf prefs plus conditions that auto-grant Bridge / Gold Crown.
prefs_t = read_prefs(trophy_user)
prefs_t = set_pref(prefs_t, "trg_candle", "1")
prefs_t = set_pref(prefs_t, "trg_teapot", "1")
prefs_t = set_pref(prefs_t, "trg_lotus", "1")
# Fill 50 GOLD so refreshTrophies grants trg_g_crown.
for loc in range(5):
    for lvl in range(10):
        prefs_t = set_pref(prefs_t, "guru_location0%dlevel0%d" % (loc, lvl), "GOLD! +75")
write_prefs(trophy_user, prefs_t)

trophy_steps = boot_returning() + [
    "screenshot map-before-trophy.png",
    click(TROPHIES_MAP),
    "wait 600",
    "dump",
    "screenshot trophy-open.png",
    "wait 200",
    click(CLOSE),
    "wait 600",
    "dump",
    "screenshot map-after-trophy.png",
]
tr_text, tr_log, tr_rc = run(trophy_user, trophy_steps, "trophy-room", 60)
require(tr_rc == 0, "trophy-room exited %s" % tr_rc, tr_log)
forbid(tr_text, tr_log)
require_ordered(tr_text, [
    "fsm 6 -(0x10)-> 0xc",
    "CanlTrophyRoomScreen",
    "trophy room awards",
    "fsm 0xc -(0x11)-> 6",
], tr_log)
require("trophy room awards" in tr_text and "bridge" in tr_text.split("trophy room awards")[1].splitlines()[0],
        "Bridge not shown (all retreats unlocked)", tr_log)
require("g_crown" in tr_text.split("trophy room awards")[1].splitlines()[0],
        "Gold Crown not shown after 50 GOLD grant", tr_log)
require("candle" in tr_text and "teapot" in tr_text and "lotus" in tr_text,
        "seeded trg_* awards missing from list", tr_log)
require("trophy grant Gold Crown" in tr_text or pref_value(read_prefs(trophy_user), "trg_g_crown") == "1",
        "trg_g_crown not persisted", tr_log)
tr_prefs = read_prefs(trophy_user)
require(pref_value(tr_prefs, "trg_bridge") == "1", "trg_bridge not granted", tr_log)
require(pref_value(tr_prefs, "trg_g_crown") == "1", "trg_g_crown not granted", tr_log)
(out / "trophy-room-prefs.txt").write_text(tr_prefs, encoding="utf-8")

# --- 3) Trophy Room from main menu --------------------------------------------------------
menu_user = out / "trophy-menu"
copy_profile(r20, menu_user)
menu_steps = [
    "wait 7200",
    "screenshot menu-before-trophy.png",
    "lua OnTrophiesButtonDown()",
    "wait 600",
    "dump",
    "screenshot trophy-from-menu.png",
    "lua OnTrophyRoomClose()",
    "wait 400",
    "dump",
    "screenshot menu-after-trophy.png",
]
menu_text, menu_log, menu_rc = run(menu_user, menu_steps, "trophy-menu", 45)
require(menu_rc == 0, "trophy-menu exited %s" % menu_rc, menu_log)
forbid(menu_text, menu_log)
require_ordered(menu_text, [
    "fsm 1 -(0xf)-> 0xb",
    "CanlTrophyRoomScreen",
    "trophy room awards",
    "fsm 0xb -(0x11)-> 1",
], menu_log)

# --- Document award conditions ------------------------------------------------------------
(out / "AWARDS.md").write_text(
    """# R22 Trophy award conditions

String-table copy (`strings.xml`) and EXE grant helpers. Prefs: `trg_<id>` except Decor (`tr_upgrades`).

| Id | Caption | Condition (strings) | Port grant |
|---|---|---|---|
| bridge | Bridge | All Retreats are fully extended | **yes** — `levelOpen(4,0)` (FUN_0040e830 four extension flags) |
| candle | Candle | Sent 6 clients to Nirvana at Once | unknown counter (`+0x100c+0x128`) |
| crown | Diamond Crown | All Levels are completed with Diamond Crown | unknown (no diamond tier in guru prefs) |
| cup | Gold Cup | 35,000 Coins Earned | unknown lifetime coin counter |
| g_crown | Gold Crown | All Levels are completed with Gold Crown | **yes** — 50 `guru_*` GOLD (FUN_0040ece0) |
| lotus | Lotus | Solved 35 Nirvana Room puzzles | unknown |
| magic_hands | Magic Hands | 20 Stations Bought | unknown |
| manna | Karma | Achieved 10 Goals | unknown |
| medal | Gold Medal | 10 Crystals Popped in a Row | unknown |
| meditation | Meditating Girl | 50 Clients have reached Nirvana | unknown lifetime |
| star | Star | Changed 25 Clients’ Minds | unknown |
| teapot | Golden Teapot | 30 Beverages Served | unknown |
| upgrades | Decor Upgrades | 20 Decor objects Bought | unknown (`tr_upgrades`) |

Shelf display: earned prefs set `_bridge`…`_upgrades` to `visible` on Trophy Room open.
""",
    encoding="utf-8",
)

print("R22 OK")
print("  map days/crowns:", out / "map-days.png")
print("  trophy open:", out / "trophy-open.png")
print("  awards doc:", out / "AWARDS.md")
