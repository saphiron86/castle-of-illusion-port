#!/usr/bin/env python3
"""Rewind: the input log and the states kept in memory must rebuild any past frame exactly.

For each case, four runs of the port (muted):
  A  the plain run, with --state-hash and --wav;
  B  the same with --rewind (recording, never used): hashes and sound must equal A's;
  C  --rewind-check X Y: at the start of frame Y, frame X is rebuilt and then Y; the port prints
     each machine's hash beside the rebuilt one's (SAME / DIFFERENT), and the run goes on as A;
  D  --rewind-play X Y: at the start of frame Y, back to X and play on (the same inputs again):
     every frame's hash, the second time too, must be A's for that frame.

Usage: python tools/test_rewind.py [path/to/coi.exe]   (default build/port/Release/coi.exe)
"""
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EXE = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "build", "port", "Release", "coi.exe")

# Stage 1 along the user's first drawn route (as tools/test_save_states.py).
JUMPS = [538, 753, 850, 916, 1061, 1376, 1605, 1664, 1839, 1881, 1965]
WALK = ["--go-to-stage", "60:1", "--cheat", "invincibility", "--easy-bounce", "--smooth-swing",
        "--press", "right@158-2925"] + sum((["--press", f"c@{f}-{f + 27}"] for f in JUMPS), [])
COOP = ["--join2", "300", "--press2", "right@330-2400"] + sum(
    (["--press2", f"c@{f + 20}-{f + 47}"] for f in JUMPS), [])

CASES = [   # name, flags, frames, check X Y, play X Y
    ("native, widescreen", ["--no-mdplus"], 1800, (1000, 1590), (1000, 1590)),
    ("interpreter (--no-native)", ["--no-native", "--no-mdplus"], 1800, (1000, 1590), (1100, 1500)),
    ("native, 4:3", ["--no-widescreen", "--no-mdplus"], 1800, (700, 1300), (700, 1300)),
    ("native, Extra Sound Channels, effects playing", ["--no-mdplus", "--extra-sound-channels"], 1500, (900, 940), (900, 940)),
    ("native, MD+ on", ["--mdplus"], 1800, (1000, 1590), (1000, 1590)),
    ("native, co-op", COOP, 1800, (1000, 1590), (1000, 1590)),
]


def run(args):
    env = dict(os.environ, SDL_AUDIODRIVER="dummy")
    r = subprocess.run([EXE] + args, cwd=ROOT, env=env, capture_output=True, text=True)
    if r.returncode != 0:
        sys.exit(f"coi failed ({r.returncode}): {' '.join(args)}\n{r.stdout[-2000:]}\n{r.stderr[-2000:]}")
    return r.stdout


def lines(path):
    with open(path) as f:
        return [(int(l.split()[0]), l.split()[2]) for l in f if l.strip()]


def wav(path):
    with open(path, "rb") as f:
        return f.read()[44:]


def main():
    failed = 0
    with tempfile.TemporaryDirectory() as tmp:
        p = lambda s: os.path.join(tmp, s)
        for name, extra, frames, check, play in CASES:
            base = WALK + extra + ["--frames", str(frames)]
            run(base + ["--state-hash", p("a.txt"), "--wav", p("a.wav")])
            run(base + ["--rewind", "--state-hash", p("b.txt"), "--wav", p("b.wav")])
            out_c = run(base + ["--rewind-check", str(check[0]), str(check[1]), "--state-hash", p("c.txt")])
            out_d = run(base + ["--rewind-play", str(play[0]), str(play[1]), "--state-hash", p("d.txt")])
            a = lines(p("a.txt"))
            expected = dict(a)
            problems = []
            if lines(p("b.txt")) != a:
                problems.append("recording changed the run")
            if wav(p("b.wav")) != wav(p("a.wav")):
                problems.append("recording changed the sound")
            said = [l for l in out_c.splitlines() if l.startswith("rewind check")]
            if not said or "DIFFERENT" in said[0]:
                problems.append(said[0] if said else "no rewind check printed")
            if lines(p("c.txt")) != a:
                problems.append("the run after the check differs")
            d = lines(p("d.txt"))
            wrong = [f for f, h in d if expected.get(f) != h]
            if "rewind play: frame" not in out_d or "can't" in out_d:
                problems.append("no rewind play")
            if wrong:
                problems.append(f"{len(wrong)} frames differ after rewinding, first {wrong[0]}")
            print(f"{'FAIL' if problems else 'ok  '}  {name}: rebuilt {check[0]} at {check[1]}, "
                  f"played on from {play[0]} at {play[1]} ({len(d)} frames compared)"
                  + ("".join(f"\n      {x}" for x in problems)))
            failed += bool(problems)
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
