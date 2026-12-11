#!/usr/bin/env python3
"""Achievements, headless: the approved stage routes (docs/notes/routes, kept beside the stage maps)
played with --achievements-test, which lets their --go-to-stage and invincibility unlock; the
same routes without it unlock nothing (Go to stage blocks the game); RAM pokes for the item and
score feats; achievements.dat kept between runs.
Usage: python tools/test_achievements.py [path/to/coi.exe] [case...]   (default build/port/Release/coi.exe)
Routes: C:/Castle_of_Illusion_stages/routes, or COI_ROUTES.
"""
import os
import re
import shlex
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
args = sys.argv[1:]
EXE = os.path.abspath(args.pop(0)) if args and not args[0].isidentifier() else os.path.join(ROOT, "build", "port", "Release", "coi.exe")
ROUTES = os.environ.get("COI_ROUTES", "C:/Castle_of_Illusion_stages/routes")


def route(stage):
    """A route script's coi.exe arguments."""
    text = re.sub(r"\\\r?\n", " ", open(os.path.join(ROUTES, "stage%02d_route1.sh" % stage)).read())
    line = next(l for l in text.splitlines() if "coi.exe" in l)
    return [a for a in shlex.split(line.split("coi.exe", 1)[1]) if a != "$@"]


def run(saves, frames, *extra):
    cmd = [EXE, "--frames", str(frames), "--saves", saves, "--no-mdplus", "--achievements-print"]
    cmd += [x for e in extra for x in (e if isinstance(e, list) else [e])]
    r = subprocess.run(cmd, cwd=ROOT, env=dict(os.environ, SDL_AUDIODRIVER="dummy"), capture_output=True, text=True)
    if r.returncode != 0:
        raise AssertionError(f"coi failed ({r.returncode}): {' '.join(cmd)}\n{r.stdout[-1500:]}{r.stderr[-1500:]}")
    unlocked = re.findall(r"Achievement unlocked: (\S+)", r.stdout)
    lists = re.findall(r"Achievements: ?(.*)", r.stdout)
    return unlocked, lists[-1].split() if lists else [], r.stdout


def check(ok, what):
    if not ok:
        raise AssertionError(what)


def case_first_steps(d):
    got, now, out = run(d, 3100, route(1), "--achievements-test")
    check(got == ["first_steps"], f"stage 1 cleared: {got}")
    check(now == ["first_steps"], f"listed: {now}")
    dat = open(os.path.join(d, "achievements.dat"), "rb").read()
    check(dat[:5] == b"COIA\x02" and b"first_steps" not in dat, f"scrambled: {dat[:40]!r}")
    # Kept: listed at the start of the next run, not unlocked again; the install ID stays.
    got, now, out = run(d, 3100, route(1), "--achievements-test")
    check(got == [] and out.count("Achievements: first_steps") == 2, out[-600:])
    check(open(os.path.join(d, "achievements.dat"), "rb").read()[5:13] == dat[5:13], "the same install ID")


def case_tampered(d):
    got, _, _ = run(d, 3100, route(1), "--achievements-test")
    path = os.path.join(d, "achievements.dat")
    data = bytearray(open(path, "rb").read())
    data[20] ^= 1                                   # one bit of the list changed
    open(path, "wb").write(data)
    got, now, out = run(d, 100, "--no-save-slots")
    check(now == [] and os.path.exists(path + ".invalid") and not os.path.exists(path), f"set aside: {now} {os.listdir(d)}")


def case_plain_text(d):
    # The first test builds' plain-text file: read, then rewritten scrambled.
    path = os.path.join(d, "achievements.dat")
    open(path, "w").write("COI achievements 1\nrainbow_gem 1764900000\nsome_future_key 1764900001\n")
    got, now, _ = run(d, 100, "--no-save-slots")
    check(now == ["rainbow_gem"], f"read: {now}")
    data = open(path, "rb").read()
    check(data[:5] == b"COIA\x02" and b"rainbow_gem" not in data, f"rewritten: {data[:40]!r}")
    got, now, _ = run(d, 100, "--no-save-slots")
    check(now == ["rainbow_gem"], f"read back: {now}")


def case_blocked(d):
    # The same route without --achievements-test: Go to stage (and invincibility) block the game.
    got, now, _ = run(d, 3100, route(1))
    check(got == [] and now == [], f"nothing: {got} {now}")
    check(not os.path.exists(os.path.join(d, "achievements.dat")), "no file written")


def case_forest(d):
    # The stage 5 boss: beaten with power to spare (invincible), then the gem.
    got, _, _ = run(d, 2600, route(5), "--achievements-test")
    check(got == ["forest_cleared", "not_a_scratch", "rainbow_gem"], f"stage 5: {got}")


def case_mizrabel(d):
    got, _, out = run(d, 4200, route(28), "--achievements-test")
    check("castle_of_illusion" in got, f"stage 28: {got}")
    check("the_hard_way" not in got and "iron_mouse" not in got and "rush_survivor" not in got, f"not these: {got}")


def route_until(stage, cut):
    """A route's arguments with its presses cut off before game frame CUT."""
    out, args = [], route(stage)
    i = 0
    while i < len(args):
        if args[i] == "--press":
            button, span = args[i + 1].split("@")
            first, last = map(int, span.split("-"))
            if first < cut:
                out += ["--press", "%s@%d-%d" % (button, first, min(last, cut - 1))]
            i += 2
        else:
            out.append(args[i])
            i += 1
    return out


def case_any_percent(d):
    # Stage 4: the route to frame 1500 drops Mickey on the Turn Back sign's cliff (X 1523, Y 368);
    # run right, jump at the edge, land on the far cliff (Y 432).
    sign = route_until(4, 1500) + ["--press", "right@1610-1900"]
    got, _, _ = run(d, 1900, sign, "--achievements-test", "--press", "c@1720-1765")
    check(got == ["any_percent_mouse"], f"the jump: {got}")
    with tempfile.TemporaryDirectory() as d2:
        got, _, _ = run(d2, 1900, sign, "--achievements-test", "--press", "c@1729-1774")
        check(got == [], f"too late, into the pit: {got}")
    with tempfile.TemporaryDirectory() as d3:
        got, _, _ = run(d3, 3000, route(4), "--achievements-test")
        check("any_percent_mouse" not in got, f"the usual way, over the ghosts: {got}")


def shifted(args, by):
    """Presses moved later by BY game frames (other arguments dropped)."""
    out = []
    for i, a in enumerate(args):
        if a == "--press":
            button, span = args[i + 1].split("@")
            first, last = map(int, span.split("-"))
            out += ["--press", "%s@%d-%d" % (button, first + by, last + by)]
    return out


def case_rewind(d):
    # Rewind blocks the clean-run feats in its own stage: rewound in stage 4, the jump counts for nothing.
    sign = route_until(4, 1500) + ["--press", "right@1610-1900", "--press", "c@1720-1765"]
    got, _, out = run(d, 1900, sign, "--achievements-test", "--rewind", "--rewind-play", "1100", "1200")
    check("frame 1200 back to 1100" in out and got == [], f"rewound in stage 4: {got}")
    # Rewound in stage 3, the stage 4 jump counts: route 3 reaches stage 4's play 1917 frames later
    # than route 4 alone does.
    with tempfile.TemporaryDirectory() as d2:
        got, _, out = run(d2, 3900, route(3), "--achievements-test", "--rewind", "--rewind-play", "800", "900",
                          shifted(sign, 1917))
        check("frame 900 back to 800" in out and got == ["any_percent_mouse"], f"rewound in stage 3: {got}")


def case_pokes(d):
    # 30 items, then 327,680 points, during stage 1.
    got, _, _ = run(d, 600, route(1), "--achievements-test", "--poke", "400:FFF320=1E", "--poke", "450:FFF22C=5")
    check(got == ["well_stocked", "treasure_hunter"], f"items and score: {got}")
    got, _, _ = run(d, 600, route(1), "--achievements-test", "--poke", "400:FFF320=1D")
    check(got == [], f"29 items: {got}")


CASES = {name[5:]: fn for name, fn in globals().items() if name.startswith("case_")}

if __name__ == "__main__":
    chosen = args or list(CASES)
    def one(name):
        with tempfile.TemporaryDirectory() as d:
            try:
                CASES[name](d)
                return name, None
            except AssertionError as e:
                return name, str(e)
    with ThreadPoolExecutor(max_workers=4) as pool:
        results = list(pool.map(one, chosen))
    failed = 0
    for name, err in results:
        print(("ok    " if err is None else "FAIL  ") + name + ("" if err is None else "\n      " + err.replace("\n", "\n      ")))
        failed += err is not None
    print(f"{len(results) - failed}/{len(results)} passed")
    sys.exit(1 if failed else 0)
