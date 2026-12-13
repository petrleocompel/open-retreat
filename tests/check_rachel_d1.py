"""Rachel's Retreat D1. Bamboo Island level 1: a same-family wrong station is refused and
spends incorrect_station patience plus the housewife not_station tip. A later correct seat
still scores intake_manna * client_time, so the running total is 119 rather than 120.
The M4 happy path (correct stations only) is a separate check and stays 420/3.
"""
import argparse
import os
from pathlib import Path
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

BAMBOO = (90, 453)
START = (400, 470)
C0 = (382, 230)
R4, R1 = (508, 247), (268, 127)


def click(pt):
    return "click %d %d" % pt


steps = [
    "wait 7200",
    "expect-window nameedit 100", "type Avery", "expect-window enterok 100",
    "click 277 361", "wait 200",
    "click 672 186", "wait 17",
    "wait 1500", "click 738 575", "wait 400",
    click(BAMBOO), "expect-window prelevel 3000",
    click(START), "wait 800",
    # Client 0 wants only R4. R1 is the same family and is not in the wish.
    "wait 3000", click(C0), click(R1),
    "wait 200", click(R4),
    # R2+: service → Ready (remainder_gong 15s); gong to depart.
    "wait 11000", "lua OnGongDown()",
    "wait 1000", "dump", "screenshot penalty.png",
]
script = out / "penalty.script"
log = out / "penalty.log"
script.write_text("\n".join(steps) + "\n", encoding="utf-8")

with tempfile.TemporaryDirectory(dir=out) as profile:
    cmd = [str(args.openconche.resolve()), "--assets", str(args.assets.resolve()), "--userdir", profile,
           "--headless", "--script", str(script), "--log", str(log), "--log-input"]
    subprocess.run(cmd, check=True, timeout=_timeout(180), cwd=profile, stdout=subprocess.DEVNULL)
    text = log.read_text(encoding="utf-8", errors="replace")
    for image in Path(profile).glob("*.png"):
        image.replace(out / image.name)


def require(ok, message):
    if not ok:
        raise SystemExit(message + " (see %s)" % log)


for bad in ("[lua-error]", "[native-error]", "[engine-error]", "Main died", "[unimplemented",
            "is made late", "is not in the assets", "#####"):
    require(bad not in text, bad)

require("[rachel] play location00 level00 day=55 clients=4 stations=R2@0,R4@5,R1@1" in text, "level was not loaded")
require("[rachel] incorrect_station client 0 station R1 value=50 karma -1 patience 20 -> 10" in text,
        "wrong station did not spend incorrect_station")
require("assign client 0 -> R1" not in text, "the wrong station was seated")
require("[rachel] hud karma=-1/350 nirvana=0/3" in text, "the tip did not change karma")
require("[rachel] assign client 0 -> R4 service=10s" in text, "the correct seat changed service time")
require("[rachel] depart client 0 station R4 karma +120 = 119 nirvana 1/3" in text,
        "the correct award was not added on top of the penalty")
require((out / "penalty.png").is_file() and (out / "penalty.png").stat().st_size > 1000, "missing screenshot penalty.png")
print("d1 ok", log)
