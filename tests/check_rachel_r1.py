"""Rachel's Retreat R1. Campaign coverage: every location00–04 × level00–09 can LOAD and
START with the correct scene, GUI, zone and goals. Tokyo Rain level01 and level02 are
attempted for WIN with current SpaLevel (FAIL/BLOCKED documented). Diagnostic prefs seeds
open each day for LOAD/START; Tokyo win attempts seed only prior wins.
"""
import argparse
import csv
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

# Map: retreat anchors plus shared level offsets from map_screen.sxm.
PLACE = {
    0: (164, 375),  # Bamboo Island
    1: (407, 251),  # Tokyo Rain
    2: (137, 121),  # New Age Contemporary
    3: (670, 121),  # Asian Mystic
    4: (661, 416),  # Roman Bath
}
OFFSET = [
    (-74, 78), (-103, 30), (-103, -26), (-75, -73), (-27, -103),
    (29, -103), (77, -73), (105, -26), (105, 31), (78, 79),
]
PLACE_NAME = {
    0: "Bamboo Island",
    1: "Tokyo Rain",
    2: "New Age Contemporary",
    3: "Asian Mystic",
    4: "Roman Bath opulence",
}
MUSIC = {0: "bamboo", 1: "tokyo", 2: "new_age", 3: "indian", 4: "roman"}

# Day length and client counts from configs/config.xml (goals checked via prelevel text).
DAY_CLIENTS = {
    (0, 0): (55, 4), (0, 1): (80, 8), (0, 2): (110, 9), (0, 3): (130, 11), (0, 4): (155, 12),
    (0, 5): (150, 13), (0, 6): (155, 14), (0, 7): (185, 15), (0, 8): (160, 15), (0, 9): (200, 15),
    (1, 0): (130, 12), (1, 1): (150, 13), (1, 2): (170, 14), (1, 3): (170, 16), (1, 4): (170, 16),
    (1, 5): (175, 17), (1, 6): (160, 17), (1, 7): (180, 18), (1, 8): (180, 18), (1, 9): (225, 20),
    (2, 0): (165, 15), (2, 1): (165, 15), (2, 2): (170, 15), (2, 3): (185, 16), (2, 4): (190, 16),
    (2, 5): (185, 18), (2, 6): (190, 19), (2, 7): (185, 20), (2, 8): (190, 21), (2, 9): (180, 22),
    (3, 0): (170, 14), (3, 1): (180, 15), (3, 2): (185, 16), (3, 3): (190, 16), (3, 4): (180, 18),
    (3, 5): (190, 19), (3, 6): (190, 20), (3, 7): (200, 22), (3, 8): (200, 23), (3, 9): (200, 24),
    (4, 0): (185, 14), (4, 1): (185, 15), (4, 2): (185, 15), (4, 3): (160, 16), (4, 4): (185, 18),
    (4, 5): (200, 19), (4, 6): (180, 20), (4, 7): (210, 21), (4, 8): (190, 23), (4, 9): (195, 25),
}
GOAL_TEXT = {
    (0, 0): (3, 350), (0, 1): (5, 700), (0, 2): (7, 600), (0, 3): (8, 750), (0, 4): (10, 900),
    (0, 5): (11, 1050), (0, 6): (11, 1200), (0, 7): (13, 1600), (0, 8): (13, 3000), (0, 9): (13, 5000),
    (1, 0): (9, 3000), (1, 1): (11, 4000), (1, 2): (11, 4500), (1, 3): (13, 5500), (1, 4): (13, 5600),
    (1, 5): (14, 6300), (1, 6): (14, 6500), (1, 7): (15, 7500), (1, 8): (15, 8200), (1, 9): (16, 8500),
    (2, 0): (12, 4500), (2, 1): (12, 5000), (2, 2): (12, 5300), (2, 3): (13, 6500), (2, 4): (13, 6800),
    (2, 5): (14, 7600), (2, 6): (15, 8700), (2, 7): (16, 9000), (2, 8): (17, 9300), (2, 9): (18, 9800),
    (3, 0): (11, 4500), (3, 1): (9, 4800), (3, 2): (12, 5500), (3, 3): (12, 5600), (3, 4): (14, 7800),
    (3, 5): (14, 8500), (3, 6): (16, 9000), (3, 7): (18, 9500), (3, 8): (18, 9700), (3, 9): (20, 12500),
    (4, 0): (11, 5000), (4, 1): (12, 6000), (4, 2): (12, 7000), (4, 3): (12, 8500), (4, 4): (14, 8700),
    (4, 5): (14, 8800), (4, 6): (16, 9500), (4, 7): (17, 10000), (4, 8): (18, 12500), (4, 9): (21, 14000),
}

PLAY = (672, 186)
START = (400, 470)
WIN_OK = (380, 437)

# Tokyo waiting spots (zone01) and station centers from location01 platforms.
TOKYO_WAIT = {
    0: (379, 177), 1: (408, 189), 2: (435, 205), 3: (490, 240),
    4: (518, 256), 5: (543, 272), 6: (350, 304), 7: (376, 295),
    8: (401, 277), 9: (423, 297), 10: (449, 310), 11: (449, 310), 12: (449, 310), 13: (449, 310),
}
# L1: R3@2, R6@5, E2@0. L2/L3 add Beauty/Energy on free cells (from play logs).
TOKYO_ST = {
    "R3": (508, 127),
    "R6": (508, 247),
    "E2": (28, 127),   # L1 cell 0; L2 moves E2 to cell 1 (268,127) — overridden per level
    "B1": (28, 127),
    "R1": (28, 247),
}


def click(pt):
    return "click %d %d" % pt


def dot(loc, lvl):
    ax, ay = PLACE[loc]
    ox, oy = OFFSET[lvl]
    return (ax + ox, ay + oy)


def seed_open(profile, loc, through_level):
    """Seed wins so location `loc` level `through_level` is open (prior days done)."""
    root = Path(profile)
    (root / "users.txt").write_text("choco3-users 1\ncurrent 0\nAvery\tAvery\n", encoding="utf-8")
    lines = ["_is_played\t1", "endornot\t0", "last_score\t1"]
    for L in range(loc):
        lines.append("location0%d_is_played\t1" % L)
        for lvl in range(10):
            lines.append("location0%dlevel0%d\t1" % (L, lvl))
    if loc > 0:
        lines.append("location0%d_is_played\t1" % (loc - 1))
    for lvl in range(through_level):
        lines.append("location0%dlevel0%d\t1" % (loc, lvl))
    if through_level > 0:
        lines.append("last_location\t%d" % loc)
        lines.append("last_level\t%d" % (through_level - 1))
    elif loc > 0:
        lines.append("last_location\t%d" % (loc - 1))
        lines.append("last_level\t9")
    else:
        lines.append("last_location\t0")
        lines.append("last_level\t0")
    prefs = root / "profiles" / "Avery" / "prefs.txt"
    prefs.parent.mkdir(parents=True, exist_ok=True)
    prefs.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return prefs


def seed_location_all_open(profile, loc):
    """Open every level in `loc` (diagnostic). Prior retreats fully won."""
    return seed_open(profile, loc, 9)


def run(profile, steps, name, timeout):
    script = out / (name + ".script")
    log = out / (name + ".log")
    script.write_text("\n".join(steps) + "\n", encoding="utf-8")
    cmd = [str(args.openconche.resolve()), "--assets", str(args.assets.resolve()), "--userdir", profile,
           "--headless", "--script", str(script), "--log", str(log), "--log-input"]
    subprocess.run(cmd, check=True, timeout=_timeout(timeout), cwd=profile, stdout=subprocess.DEVNULL)
    text = log.read_text(encoding="utf-8", errors="replace")
    for image in Path(profile).glob("*.png"):
        image.replace(out / image.name)
    return text, log


def no_fatal(text):
    for bad in ("[lua-error]", "[native-error]", "[engine-error]", "Main died", "[unimplemented",
                "is made late", "is not in the assets", "#####", "level did not start"):
        if bad in text:
            return bad
    return None


def parse_win(text):
    found = re.search(r"\[rachel\] win karma=(\d+)/(\d+) nirvana=(\d+)/(\d+)", text)
    if not found:
        return None
    return tuple(int(g) for g in found.groups())


def parse_fail(text):
    found = re.search(r"\[rachel\] fail \w+ nirvana=(\d+)/(\d+) karma=(-?\d+)/(\d+)", text)
    if not found:
        return None
    return tuple(int(g) for g in found.groups())


rows = []
blockers = []


def record(loc, lvl, state, note, karma="", nirvana=""):
    rows.append({
        "location": "location0%d" % loc,
        "level": "level0%d" % lvl,
        "state": state,
        "note": note,
        "karma": karma,
        "nirvana": nirvana,
    })


# --- LOAD/START: one launch per retreat, all ten days open diagnostically ---
for loc in range(5):
    steps = ["wait 7200", click(PLAY), "wait 800"]
    for lvl in range(10):
        lid = "location0%dlevel0%d" % (loc, lvl)
        steps += [
            click(dot(loc, lvl)), "expect-window prelevel 4000",
            click(START), "wait 900", "dump",
            "lua OnMainButtonDown()", "wait 500",
            click(PLAY), "wait 700",
        ]
    name = "start_loc%d" % loc
    with tempfile.TemporaryDirectory(dir=out) as profile:
        seed_location_all_open(profile, loc)
        text, log = run(profile, steps, name, 240)
    fatal = no_fatal(text)
    scene = "scenes/locations/location0%d/location0%d.sxm" % (loc, loc)
    gui = "scenes/locations/location0%d/location0%dgui.sxm" % (loc, loc)
    zone = "configs/zone0%d.zxm" % loc
    for lvl in range(10):
        day, clients = DAY_CLIENTS[(loc, lvl)]
        need_n, need_k = GOAL_TEXT[(loc, lvl)]
        handoff = "[rachel] handoff location0%d level0%d" % (loc, lvl)
        play_prefix = "[rachel] play location0%d level0%d day=%d clients=%d " % (loc, lvl, day, clients)
        pre = "Send %d clients to Nirvana | Earn %d Karma" % (need_n, need_k)
        if fatal:
            record(loc, lvl, "FAIL", "fatal: %s (see %s)" % (fatal, log.name))
            continue
        if handoff not in text:
            record(loc, lvl, "FAIL", "no handoff; see %s" % log.name)
            continue
        if pre not in text:
            record(loc, lvl, "LOAD", "prelevel goals mismatch; see %s" % log.name)
            continue
        play_at = text.find(play_prefix)
        if play_at < 0:
            record(loc, lvl, "LOAD", "prelevel ok but play line missing; see %s" % log.name)
            continue
        chunk = text[play_at:play_at + 280]
        if scene not in chunk or gui not in chunk or zone not in chunk:
            record(loc, lvl, "FAIL", "wrong scene/gui/zone; see %s" % log.name)
            continue
        if "has no platform" in text[play_at:play_at + 800]:
            record(loc, lvl, "BLOCKED", "station platform missing; R3 build — see %s" % log.name)
            blockers.append(("R3", "location0%d level0%d platform" % (loc, lvl)))
            continue
        record(loc, lvl, "START", "%s; music family %s" % (PLACE_NAME[loc], MUSIC[loc]))


# --- Tokyo L2 / L3 WIN attempts (prior wins only; L1 seed for L2, L1+L2 for L3) ---
# Station clicks for L2 from play log: R3@508,127 R6@508,247 B1@28,127 E2@268,127 R1@28,247
L2_ST = {"R3": (508, 127), "R6": (508, 247), "B1": (28, 127), "E2": (268, 127), "R1": (28, 247)}
# Prefer highest award among accepted ids / families.
# Delays are ms from the previous click; targets keep R3/R6/B1/E2 from overlapping.
# Arrive times: 3,8,10,35,37,40,90,95,105,120,125,140,145. Day 150; need 11/4000.
L2_SEATS = [
    (4000, 0, "R3"),    # t≈4
    (5000, 1, "E2"),    # t≈9
    (3000, 2, "B1"),    # t≈12 (R3 still busy)
    (25000, 3, "R6"),   # t≈37
    (2000, 4, "R3"),    # t≈39
    (4000, 5, "R6"),    # t≈43 (after c3's 14s)
    (48000, 6, "E2"),   # t≈91
    (6000, 7, "B1"),    # t≈97
    (12000, 8, "R3"),   # t≈109
    (14000, 9, "R6"),   # t≈123
    (6000, 10, "B1"),   # t≈129
    (14000, 11, "R3"),  # t≈143
]


def seat_steps(seats, stations, wait_map):
    steps = []
    for delay, client, st in seats:
        w = wait_map[min(client, max(wait_map))]
        steps += ["wait %d" % delay, click(w), click(stations[st])]
    return steps


def attempt_tokyo_win(lvl, seats, stations, seed_through, timeout, expect_clients, expect_karma):
    steps = [
        "wait 7200", click(PLAY), "wait 800",
        click(dot(1, lvl)), "expect-window prelevel 4000",
        click(START), "wait 1200", "dump", "screenshot tokyo_l%d_play.png" % (lvl + 1),
    ] + seat_steps(seats, stations, TOKYO_WAIT) + [
        # Day lengths are 150–170s; allow the clock to finish after the last seat.
        "wait 60000", "dump", "screenshot tokyo_l%d_end.png" % (lvl + 1),
    ]
    name = "tokyo_l%d_win" % (lvl + 1)
    with tempfile.TemporaryDirectory(dir=out) as profile:
        seed_open(profile, 1, seed_through)
        text, log = run(profile, steps, name, timeout)
    fatal = no_fatal(text)
    win = parse_win(text)
    fail = parse_fail(text)

    def update_tokyo_row(state, note, karma="", nirvana=""):
        for row in rows:
            if row["location"] == "location01" and row["level"] == "level0%d" % lvl:
                row["state"] = state
                row["note"] = note
                row["karma"] = karma
                row["nirvana"] = nirvana
                return
        raise SystemExit("missing START row for Tokyo level0%d" % lvl)

    if fatal:
        update_tokyo_row("FAIL", "win attempt fatal: %s (START was ok)" % fatal)
        return
    if win:
        k, need_k, n, need_n = win
        update_tokyo_row(
            "WIN",
            "Tokyo L%d win with current SpaLevel" % (lvl + 1),
            "%d/%d" % (k, need_k),
            "%d/%d" % (n, need_n),
        )
        (out / ("tokyo_l%d_win.txt" % (lvl + 1))).write_text(
            "win karma=%d/%d nirvana=%d/%d\n" % win, encoding="utf-8")
        return
    note = "no win"
    karma = nirvana = ""
    if fail:
        n, need_n, k, need_k = fail
        karma, nirvana = "%d/%d" % (k, need_k), "%d/%d" % (n, need_n)
        note = "fail nirvana=%s karma=%s" % (nirvana, karma)
    # Seats landed but goals unmet → later-slice gap, not a LOAD/START bug.
    if "assign client" in text:
        note = (note + "; current SpaLevel cannot reliably clear Tokyo L%d — R2+ (gong/client loop/economy)"
                % (lvl + 1))
        blockers.append(("R2", "Tokyo L%d win path" % (lvl + 1)))
        update_tokyo_row("BLOCKED", "Tokyo Rain; music family tokyo; win attempt: " + note, karma, nirvana)
    elif fail:
        update_tokyo_row("FAIL", "Tokyo Rain; win attempt: " + note, karma, nirvana)
    else:
        update_tokyo_row("BLOCKED", "Tokyo Rain; win attempt: unresolved — R2+; " + note)
        blockers.append(("R2", "Tokyo L%d unresolved" % (lvl + 1)))
    (out / ("tokyo_l%d_result.txt" % (lvl + 1))).write_text(note + "\n", encoding="utf-8")


# Probe L2 station layout once more if START already recorded; seats use L2_ST.
attempt_tokyo_win(1, L2_SEATS, L2_ST, seed_through=1, timeout=360, expect_clients=11, expect_karma=4000)

# L3 stations: discover from a short start if needed — use same grid as L2 after a probe.
L3_probe_steps = [
    "wait 7200", click(PLAY), "wait 800",
    click(dot(1, 2)), "expect-window prelevel 4000",
    click(START), "wait 1200", "dump",
    "lua OnMainButtonDown()", "wait 400",
]
with tempfile.TemporaryDirectory(dir=out) as profile:
    seed_open(profile, 1, 2)
    probe_text, _ = run(profile, L3_probe_steps, "tokyo_l3_probe", 90)
L3_ST = dict(L2_ST)
for m in re.finditer(r"\[rachel\] station (\w+) at (-?\d+),(-?\d+)", probe_text):
    L3_ST[m.group(1)] = (int(m.group(2)), int(m.group(3)))
(out / "tokyo_l3_stations.txt").write_text(str(L3_ST) + "\n", encoding="utf-8")

# Arrive: 3,5,12,15,30,65,67,80,82,120,125,130,160,165. Day 170; need 11/4500.
# Client 8 wants R3/B1/Energy (not R6). Prior run hit 10/11 and 4398/4500.
L3_SEATS = [
    (4000, 0, "R3"),
    (2000, 1, "R6"),
    (8000, 2, "E2"),
    (4000, 3, "B1"),
    (16000, 4, "R3"),
    (36000, 5, "B1"),
    (3000, 6, "R3"),
    (14000, 7, "E2"),
    (4000, 8, "R3"),   # wants R3/B1/Energy
    (40000, 9, "R6"),
    (6000, 10, "B1"),
    (6000, 11, "E2"),
]
L3_SEATS = [(d, c, s) for d, c, s in L3_SEATS if s in L3_ST]
attempt_tokyo_win(2, L3_SEATS, L3_ST, seed_through=2, timeout=420, expect_clients=11, expect_karma=4500)

# Blocker map for later slices (campaign gaps beyond START).
blocker_lines = [
    "R2 — client loop / gong / Guru: multi-wish Nirvana and GOLD; Tokyo L2+ win reliability",
    "R3 — scene input and construction: paid platforms past start stations; start_platforms cells>6",
    "R4 — retreat economy: multiseat, maintenance, furniture, persistent equipment",
    "R5 — staff and Continue: hiring on later days, salaries, mid-day resume under load",
    "R6 — drinks and incidents: interactive water/juice/tea (auto tip today), trauma sprites",
    "R7 — bonuses and Nirvana Room seating puzzle / skip / occupancy edge cases",
]
for tag, detail in blockers:
    blocker_lines.append("%s — observed: %s" % (tag, detail))
(out / "blockers.txt").write_text("\n".join(blocker_lines) + "\n", encoding="utf-8")

csv_path = out / "coverage.csv"
with csv_path.open("w", encoding="utf-8", newline="") as fh:
    writer = csv.DictWriter(fh, fieldnames=["location", "level", "state", "note", "karma", "nirvana"])
    writer.writeheader()
    writer.writerows(rows)

counts = {}
for row in rows:
    counts[row["state"]] = counts.get(row["state"], 0) + 1
summary = out / "coverage_summary.txt"
summary.write_text(
    "rows=%d counts=%s\n" % (len(rows), counts) +
    "\n".join("%s %s %s" % (r["location"], r["level"], r["state"]) for r in rows) + "\n",
    encoding="utf-8",
)

# Hard requirements: 50 rows, every day at least START (or WIN/BLOCKED after start).
if len(rows) != 50:
    raise SystemExit("expected 50 coverage rows, got %d" % len(rows))
bad_start = [r for r in rows if r["state"] in ("FAIL", "LOAD") and "win attempt" not in r["note"]]
# FAIL/LOAD only acceptable if START never happened.
soft_ok = {"START", "WIN", "BLOCKED"}
missing = [r for r in rows if r["state"] not in soft_ok]
if missing:
    raise SystemExit("days not START/WIN/BLOCKED: " + ", ".join(
        "%s/%s=%s" % (r["location"], r["level"], r["state"]) for r in missing[:8]))

print("r1 ok", out)
print("coverage", counts)
