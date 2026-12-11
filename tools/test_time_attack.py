#!/usr/bin/env python3
"""Time Attack, headless: the menu driven by button presses, a timed run (stage 20, cleared by
holding Right), its record and replay, the replay played back to the same time, and leaving a
run from the pause.
Usage: python tools/test_time_attack.py [path/to/coi.exe] [case...]   (default build/port/Release/coi.exe)
"""
import os
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
args = sys.argv[1:]
EXE = os.path.abspath(args.pop(0)) if args and not args[0].isidentifier() else os.path.join(ROOT, "build", "port", "Release", "coi.exe")

# The title's logo at once, then on to the first screen (ready from frame 455).
TITLE = [60, 150, 300, 420]
STAGE20 = ["--press", "right@150-925"]          # stage 20: swim right to the exit


def press(button, *frames):
    return sum((["--press", f"{button}@{f}-{f + 3}"] for f in frames), [])


def run(saves, frames, *extra):
    cmd = [EXE, "--frames", str(frames), "--log-state", "--saves", saves, "--no-mdplus", "--save-slots",
           "--peek", "FFFB00", "--peek", "FFFF50", "--peek", "FFFF42"]
    cmd += [x for e in extra for x in (e if isinstance(e, list) else [e])]
    r = subprocess.run(cmd, cwd=ROOT, env=dict(os.environ, SDL_AUDIODRIVER="dummy"), capture_output=True, text=True)
    if r.returncode != 0:
        raise AssertionError(f"coi failed ({r.returncode}): {' '.join(cmd)}\n{r.stdout[-1500:]}{r.stderr[-1500:]}")
    states = [(int(f), int(s, 16)) for f, s in re.findall(r"frame\s+(\d+) \(picture\s+\d+\): GameState \$(\w+)", r.stdout)]
    words = {a.upper(): int(v, 16) for a, v in re.findall(r"RAM \$(\w+) = -?\d+ \(\$(\w+)\)", r.stdout)}
    return states, words, r.stdout


def finished(out):
    """(key, frames, replay) of each finished run in the output."""
    return [(k, int(n), rep == "replay ") for k, rep, n in
            re.findall(r"Time Attack: (\S+) (replay )?finished, \S+ \((\d+) frames\)", out)]


def check(ok, what):
    if not ok:
        raise AssertionError(what)


def case_menu(d):
    # Up from NEW GAME to TIME ATTACK, C: the menu (screen 6), Mickey on START; C: stage 1 starts.
    states, ram, out = run(d, 700, press("start", *TITLE), press("up", 480), press("c", 540))
    check(ram["FFFF50"] >> 8 == 6, f"menu shown: {ram}")
    states, ram, out = run(d, 900, press("start", *TITLE), press("up", 480), press("c", 540), press("c", 640))
    check(any(s == 0x0E for f, s in states if f > 640), f"level play: {states}")
    check(ram["FFFF42"] == 0 and ram["FFFB00"] >> 8 == 1, f"stage 1, the clock in the HUD: {ram}")


def case_record_and_replay(d):
    _, _, out = run(d, 1200, "--time-attack", "60:stage:20:normal:enhanced", *STAGE20)
    runs = finished(out)
    check(len(runs) == 1 and runs[0][0] == "stage-20-normal-enhanced" and 500 < runs[0][1] < 900 and "new record" in out, out[-800:])
    check(os.path.exists(os.path.join(d, "records.dat")), "records.dat")
    check(os.path.exists(os.path.join(d, "replays", "stage-20-normal-enhanced.replay")), "the replay")
    rec = open(os.path.join(d, "records.dat")).read()
    check(f"run stage-20-normal-enhanced {runs[0][1]} " in rec, rec)
    # The replay, from the menu's WATCH BEST RUN (here from the command line): the same time.
    _, ram, out2 = run(d, 1400, "--time-attack-watch", "100:stage:20:normal:enhanced")
    replays = finished(out2)
    check(replays == [("stage-20-normal-enhanced", runs[0][1], True)], out2[-800:])
    check(ram["FFFF50"] >> 8 == 8, f"the results: {ram}")
    # Rewind in the replay (frame 500 back to 350): it still plays to the same time.
    _, ram, out4 = run(d, 1550, "--time-attack-watch", "100:stage:20:normal:enhanced", "--rewind-play", "350", "500")
    check("rewind play: frame 500 back to 350" in out4 and finished(out4) == [("stage-20-normal-enhanced", runs[0][1], True)],
          out4[-800:])
    # A slower run (Right let go for a while) is no record.
    _, _, out3 = run(d, 1500, "--time-attack", "60:stage:20:normal:enhanced", "--press", "right@150-400", "--press", "right@600-1300")
    slower = finished(out3)
    check(len(slower) == 1 and slower[0][1] > runs[0][1] and "new record" not in out3, out3[-800:])
    check(f"run stage-20-normal-enhanced {runs[0][1]} " in open(os.path.join(d, "records.dat")).read(), "the record kept")


def case_death(d):
    # Stage 3, Right held: Mickey dies (the exit's flag goes up for a death too). No record; the
    # run goes on, and the time lost counts.
    _, ram, out = run(d, 1500, "--time-attack", "60:stage:3", "--press", "right@150-1400")
    check(finished(out) == [] and "started again" not in out and ram["FFFB00"] >> 8 == 1, f"{ram}\n{out[-600:]}")
    check(not os.path.exists(os.path.join(d, "records.dat")), "no record")


def case_cheats(d):
    # A run with a cheat isn't recorded (without --time-attack-keep).
    _, _, out = run(d, 1200, "--time-attack", "60:stage:20", "--cheat", "invincibility", *STAGE20)
    check(len(finished(out)) == 1 and "not recorded" in out, out[-600:])
    check(not os.path.exists(os.path.join(d, "records.dat")) or "run " not in open(os.path.join(d, "records.dat")).read(), "no record")


def case_vanilla(d):
    # Vanilla rules: 4:3 for the run (the frame is 320 wide), back to widescreen after.
    _, _, out = run(d, 1200, "--time-attack", "60:stage:20:normal:vanilla", *STAGE20)
    check(len(finished(out)) == 1 and finished(out)[0][0] == "stage-20-normal-vanilla", out[-600:])


def case_new_game_after_run(d):
    # A finished run, the results, back to the first screen and up to NEW GAME: the new game
    # starts (and saves) at stage 1, not the stage after the run's.
    _, ram, out = run(d, 2600, "--time-attack", "60:stage:20:normal:enhanced", *STAGE20, press("start", 1000),
                      press("b", 1060), press("up", 1120, 1160, 1200), press("start", 1260, 1360, 1460, 1560, 1660))
    check(len(finished(out)) == 1 and "Saved stage 1 in save slot 1" in out, out[-800:])


def case_pause_quit(d):
    # Start pauses; B there leaves the run for the menu.
    states, ram, out = run(d, 700, "--time-attack", "60:stage:1", press("start", 400), press("b", 460))
    check("stopped" in out and ram["FFFF50"] >> 8 == 6 and ram["FFFB00"] >> 8 == 0, f"{ram}\n{out[-600:]}")
    # A there starts it again.
    states, ram, out = run(d, 700, "--time-attack", "60:stage:1", press("start", 400), press("a", 460))
    check("started again" in out and sum(1 for f, s in states if s == 0x0C) >= 2, f"{states}\n{out[-600:]}")


CASES = {name[5:]: f for name, f in globals().items() if name.startswith("case_")}


def main():
    names = args or list(CASES)
    def one(name):
        with tempfile.TemporaryDirectory() as d:
            try:
                CASES[name](d)
                return name, None
            except Exception as e:
                return name, e
    passed = 0
    with ThreadPoolExecutor(6) as pool:
        for name, error in pool.map(one, names):
            print(("ok   " if error is None else "FAIL ") + name)
            if error is not None:
                print("     " + str(error).replace("\n", "\n     ")[:2000])
            passed += error is None
    print(f"{passed} of {len(names)} passed")
    return 0 if passed == len(names) else 1


if __name__ == "__main__":
    sys.exit(main())
