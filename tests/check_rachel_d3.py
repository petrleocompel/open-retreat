"""Rachel's Retreat D3. Bamboo Island level 1 can hire a worker and an assistant from the
zone workman spot. The worker seats the waiting client, builds soothers, and both staff tips
land on the award. A day that never hires is still 420/3; this check is the hire path.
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
GONG = (86, 130)
# configs/zone00.zxm <workman pos="176,106, ...">. The first click hires a worker, the second an assistant.
WORKER = (176, 106)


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
    # Client 0 arrives at 2s and wants only R4. Nobody clicks the client: the worker seats them.
    "wait 3000", click(WORKER), click(WORKER),
    # Service is 10s; R2 remainder_gong is 15s — gong once Ready so depart lands inside this check.
    "wait 12000", click(GONG),
    "wait 3000", "dump", "screenshot staff.png",
]
script = out / "staff.script"
log = out / "staff.log"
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
            "is made late", "is not in the assets", "#####",
            "[audio] unknown event", "[audio] rejected", "[audio] missing file"):
    require(bad not in text, bad)

require("[rachel] staff worker cost=450 salary=6 time_salary=60 start=1 max=3 allow=1 "
        "assistant cost=450 salary=6 time_salary=60 start=1 max=3 allow=1 purse=4000" in text,
        "staff config was not read")
require("[rachel] worker hire cost=450 salary=6 time_salary=60 roster=1/3 purse=3550" in text,
        "the worker was not hired")
require("[rachel] assistant hire cost=450 salary=6 time_salary=60 roster=1/3 purse=3100" in text,
        "the assistant was not hired")
# Purse after hires (3100) + R4 intake_manna tip on seat (12) − sooters_cost (240) = 2872 (R9 mid-day tips).
require("[rachel] soother client 0 station R4 cost=240 purse=2872 "
        "particles=particles/client_soothers.lua effect_nirvana +1 sooters_station +15 "
        "building=task_build_soothers" in text,
        "soothers were not built on the client")
require("[rachel] worker assist client 0 station R4 karma +1" in text, "the assist tip was not applied")
require("[rachel] assistant mentoting client 0 station R4 karma +1" in text, "the mentoting tip was not applied")
require("select client" not in text, "the player seated the client")
require("[rachel] assign client 0 -> R4 service=10s" in text, "the worker did not seat R4")
require("[rachel] depart client 0 station R4 karma +123 = 123 nirvana 1/3" in text,
        "the staff tips did not change the award")
require("[rachel] win karma=420/350 nirvana=3/3" not in text, "the hire path won the unassisted total")
require((out / "staff.png").is_file() and (out / "staff.png").stat().st_size > 1000, "missing screenshot staff.png")
print("d3 ok", log)
