#!/usr/bin/env python3
"""Save Slots, headless: the New / Load / No Save screens driven by button presses, and what the
save files hold after.

Usage: python tools/test_save_slots.py [path/to/coi.exe] [case...]   (default build/port/Release/coi.exe)
"""
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
args = sys.argv[1:]
EXE = args.pop(0) if args and not args[0].isidentifier() else os.path.join(ROOT, "build", "port", "Release", "coi.exe")

# The title's logo at once, then on to the first screen (ready from frame 455).
TITLE = [60, 150, 300, 420]
FIELDS = [("stage", 2), ("playing", 1), ("difficulty", 1), ("control", 1), ("score", 4), ("next", 4), ("tries", 2),
          ("continues", 1), ("set", 1), ("power", 2), ("items", 2), ("begun", 1), ("refill", 1), ("kept", 1),
          ("gem1", 1), ("gem2", 1), ("hardcore", 1)]
PEEKS = {"score": "FFF22E", "tries": "FFF324", "power": "FFF322", "items": "FFF320", "continues": "FFFF40",
         "stage": "FFFF42", "difficulty": "FFFF0E", "game": "FFFF2C", "slot": "FFFF2A", "next": "FFF284",
         "gems": "FFFF4A", "hardcore": "FFFF28", "swing": "FFD402", "swing_y": "FFD414", "swing_to": "FFD436"}


def press(button, *frames):
    return sum((["--press", f"{button}@{f}-{f + 3}"] for f in frames), [])


def run(saves, frames, *extra, slots=True, mdplus=False):
    """Runs the port; returns (its game states as (frame, state), the peeked RAM words, its output)."""
    cmd = [EXE, "--frames", str(frames + 90 * mdplus), "--log-state", "--saves", saves, "--mdplus" if mdplus else "--no-mdplus"]
    cmd += ["--save-slots"] if slots else ["--no-save-slots"]
    for a in PEEKS.values():
        cmd += ["--peek", a]
    cmd += [x for e in extra for x in (e if isinstance(e, list) else [e])]
    if mdplus:                                      # its title comes 90 frames later
        cmd = [re.sub(r"(\d+)-(\d+)$", lambda m: f"{int(m[1]) + 90}-{int(m[2]) + 90}", x) if "@" in x
               else re.sub(r"^(\d+):", lambda m: f"{int(m[1]) + 90}:", x) for x in cmd]
    r = subprocess.run(cmd, cwd=ROOT, env=dict(os.environ, SDL_AUDIODRIVER="dummy"), capture_output=True, text=True)
    if r.returncode != 0:
        raise AssertionError(f"coi failed ({r.returncode}): {' '.join(cmd)}\n{r.stdout[-1500:]}{r.stderr[-1500:]}")
    states = [(int(f), int(s, 16)) for f, s in re.findall(r"frame\s+(\d+) \(picture\s+\d+\): GameState \$(\w+)", r.stdout)]
    words = {a.upper(): int(v, 16) for a, v in re.findall(r"RAM \$(\w+) = -?\d+ \(\$(\w+)\)", r.stdout)}
    return states, {name: words[a] for name, a in PEEKS.items()}, r.stdout


def save(saves, slot):
    """A save file's fields, or None."""
    path = os.path.join(saves, f"slot{slot}.save")
    if not os.path.exists(path):
        return None
    d = open(path, "rb").read()
    assert d[:8] == b"COISLOT\0", "magic"
    version, size, crc = struct.unpack_from("<III", d, 8)
    assert version == 2 and size == len(d) - 20 and crc == zlib.crc32(d[20:]), "header"
    _cart, game, time = struct.unpack_from("<QIq", d, 20)
    at, s = 40, {"game": game, "time": time}
    for name, n in FIELDS:
        s[name] = int.from_bytes(d[at:at + n], "big")
        at += n
    s["picture"] = struct.unpack_from("<HH", d, at)
    return s


def raw(saves, slot):
    with open(os.path.join(saves, f"slot{slot}.save"), "rb") as f:
        return f.read()


def check(ok, what):
    if not ok:
        raise AssertionError(what)


def seen(states, state, after=0):
    return next((f for f, s in states if s == state and f >= after), None)


# New game in slot 1: C on the first screen (NEW GAME), C on the slot, Start on the options; Start
# skips the story. In level play from about frame 1706; poking the part's end goes to stage 2.
def new_game(slot=1, at=500):
    downs = press("down", *[at + 40 + 60 * i for i in range(slot - 1)])
    go = at + 40 + 60 * (slot - 1)
    return press("start", *TITLE) + press("c", at) + downs + press("c", go + 40) + press("start", go + 140, go + 300)


NEXT = ["--poke", "1900:FFF412.b=1"]
VALUES = ["--poke", "1800:FFF22E=1230", "--poke", "1800:FFF324=0005", "--poke", "1800:FFF322=0002", "--poke", "1800:FFF320=0007",
          "--poke", "1800:FFF41D.b=0"]


def make(saves, *extra, **kw):
    return run(saves, 2400, new_game(), *(extra or (VALUES, NEXT)), **kw)


def case_new(d):
    states, ram, out = make(d)
    s = save(d, 1)
    check(s and s["stage"] == 2 and s["tries"] == 5 and s["items"] == 7, f"stage 2 saved: {s}")
    check(s["picture"] == (320, 240), "picture")
    check("Saved stage 1 in save slot 1" in out and out.count("Saved stage") == 2, out)
    check(save(d, 2) is None and save(d, 3) is None, "only slot 1")
    check(not os.path.exists(os.path.join(d, "slot1.save.new")), "temporary file left")


def case_new_slot3(d):
    run(d, 2100, new_game(3))
    check(save(d, 1) is None and save(d, 3)["stage"] == 0, "slot 3 at stage 1")


def case_story_not_saved(d):
    run(d, 1500, new_game())
    check(save(d, 1) is None, "nothing before the first stage")


def case_load(d, **kw):
    _, before, _ = make(d, **kw)
    s = raw(d, 1)
    # With a save the cursor starts on LOAD GAME.
    states, ram, _ = run(d, 900, press("start", *TITLE), press("c", 500, 560), **kw)
    check(seen(states, 0x0C) and seen(states, 0x0C) < 680 and not seen(states, 0x28), f"straight to the stage: {states}")
    for name in ("score", "tries", "power", "items", "continues", "stage", "difficulty", "game", "slot", "next"):
        check(before[name] == ram[name], f"{name}: {before[name]} before, {ram[name]} loaded")
    check(raw(d, 1) == s, "loading doesn't write")
    # Goes on saving in the slot.
    run(d, 1400, press("start", *TITLE), press("c", 500, 560), ["--poke", "900:FFF412.b=1"], **kw)
    check(save(d, 1)["stage"] == 3 and save(d, 1)["game"] == struct.unpack_from("<I", s, 28)[0], "stage 3 saved")


def case_load_mdplus(d):
    case_load(d, mdplus=True)


def case_load_start_button(d):
    make(d)
    states, _, _ = run(d, 800, press("start", *TITLE, 500, 560))
    check(seen(states, 0x0C) and not seen(states, 0x28), f"{states}")


def case_overwrite_no(d):
    make(d)
    s = raw(d, 1)
    # NEW GAME (up from LOAD GAME), up to slot 1 (the cursor is on slot 2, the first empty), C,
    # C on NO: back on the slots; then B, B to the title.
    states, _, _ = run(d, 1500, press("start", *TITLE), press("up", 460), press("c", 520), press("up", 570), press("c", 650, 700),
                       press("b", 800, 850), slots=True)
    check(raw(d, 1) == s, "kept")
    check(seen(states, 0x06, 850) and seen(states, 0x12, 850) and seen(states, 0x28) is None, f"title: {states}")


def overwrite(d, *extra, frames=2400):
    return run(d, frames, press("start", *TITLE), press("up", 460), press("c", 520), press("up", 570), press("c", 650),
               press("down", 700), press("c", 780), *extra)


def case_overwrite_yes(d):
    make(d)
    old = save(d, 1)
    s = raw(d, 1)
    states, _, _ = overwrite(d, frames=1000)        # backed out of at the options screen
    check(raw(d, 1) == s and seen(states, 0x08, 780), "kept at the options screen")
    overwrite(d, press("start", 900, 1060), frames=1800)
    check(raw(d, 1) == s, "kept until the first stage")
    overwrite(d, press("start", 900, 1060))
    now = save(d, 1)
    check(now["stage"] == 0 and now["game"] != old["game"], f"replaced: {now}")


# A Hardcore game in slot 1 (no other saves), to stage 2.
def hardcore_game(d, *extra, frames=2550):
    return run(d, frames, press("start", *TITLE), press("c", 500, 600), press("c", 700, 800), press("start", 900, 1060), *extra)


def case_hardcore(d):
    go_on = ["--poke", "2300:FFF412.b=1"]
    hardcore_game(d, go_on)
    s, kept = save(d, 1), raw(d, 1)
    check(s["stage"] == 2 and s["hardcore"] == 1 and s["difficulty"] == 1, f"{s}")
    # Loaded (and left before the first enemy gets there): still Hardcore, the options screen's choice too, and it goes on saving.
    _, ram, _ = run(d, 760, press("start", *TITLE), press("c", 500, 560))
    check(ram["hardcore"] == 0x0101 and ram["tries"] == 1 and ram["power"] == 1 and ram["continues"] >> 8 == 1
          and ram["difficulty"] & 0xFF == 1, f"{ram}")
    check(raw(d, 1) == kept, "loading and leaving keeps it")
    run(d, 900, press("start", *TITLE), press("c", 500, 560), ["--poke", "760:FFF412.b=1"])
    check(save(d, 1)["stage"] == 3 and save(d, 1)["hardcore"] == 1, "stage 3")


def case_hardcore_death(d):
    go_on = ["--poke", "2300:FFF412.b=1"]
    load = press("start", *TITLE) + press("c", 500, 560)
    # Deaths as the game makes them: falling off the stage, a hit by the last power (the first
    # enemy walked into) and a deadly block (the empty block made one).
    for i, die in enumerate((["--poke", "900:FFDC14=0400"], press("right", 900) + ["--press", "right@904-2400"],
                             ["--press", "c@720-760", "--poke", "720:FF1400.b=D"])):
        hardcore_game(d, go_on)
        shutil.copy(os.path.join(d, "slot1.save"), os.path.join(d, "slot2.save"))
        other = raw(d, 2)
        states, ram, out = run(d, 4000, load, die)
        check(seen(states, 0x18) and (i != 2 or seen(states, 0x18) < 1050) and "deleted save slot 1" in out and ram["game"] == 0, f"{i}: {states} {out}")
        check(save(d, 1) is None and raw(d, 2) == other, f"{i}: only its own")
        check(not any(f.startswith("slot1") for f in os.listdir(d)), f"{i}: {os.listdir(d)}")
        os.remove(os.path.join(d, "slot2.save"))
    # Gone before the game over: the port closed soon after the fall.
    hardcore_game(d, go_on)
    states, _, out = run(d, 960, load, ["--poke", "900:FFDC14=0400"])
    check(seen(states, 0x18) is None and save(d, 1) is None, f"at once: {states} {out}")
    # In the first stage, before its picture is taken.
    states, _, out = hardcore_game(d, ["--poke", "2060:FFF324=0000"], frames=2600)
    check("Saved stage 1" in out and save(d, 1) is None, out)


def case_hardcore_choice(d):
    # A Hard game's save loaded after HARDCORE was chosen on the options screen isn't Hardcore.
    make(d)
    _, ram, _ = run(d, 900, press("start", *TITLE), press("c", 500, 560), ["--poke", "480:FFFF28=0101"])
    check(ram["hardcore"] == 0, f"{ram}")
    s = save(d, 1)
    check(s["hardcore"] == 0, f"{s}")


def case_format_1(d):
    # A save from before Hardcore's were: the last byte of the progress isn't there.
    make(d)
    good = raw(d, 1)
    at = 40 + sum(n for _, n in FIELDS) - 1
    body = good[20:at] + good[at + 1:]
    with open(os.path.join(d, "slot1.save"), "wb") as f:
        f.write(good[:8] + struct.pack("<III", 1, len(body), zlib.crc32(body)) + body)
    _, ram, _ = run(d, 900, press("start", *TITLE), press("c", 500, 560))
    check(ram["tries"] == 5 and ram["stage"] == 2 and ram["hardcore"] == 0, f"{ram}")


def case_boss_rush(d):
    make(d)
    s = raw(d, 1)
    states, ram, out = overwrite(d, press("up", 870), press("c", 1040), press("start", 1150), frames=2000)
    check(ram["stage"] == 4 and "Saved" not in out and raw(d, 1) == s, f"{ram} {out}")


def case_no_save(d):
    states, ram, out = run(d, 2100, press("start", *TITLE), press("up", 460, 490), press("c", 560), press("start", 680, 840))
    check(seen(states, 0x28) and seen(states, 0x0E) and not os.listdir(d) and ram["game"] == 0, f"{states}")


def case_back(d):
    # B on the first screen: the title; Start there comes to the first screen again.
    states, ram, _ = run(d, 1400, press("start", *TITLE), press("b", 500), press("start", 900))
    check(seen(states, 0x12, 500) and seen(states, 0x0A, 900) and seen(states, 0x28) is None, f"{states}")
    # B from the new game's slots, then NO SAVE.
    states, _, _ = run(d, 1200, press("start", *TITLE), press("c", 500), press("b", 560), press("up", 620, 650), press("c", 720),
                       press("start", 840))
    check(seen(states, 0x28), f"{states}")


def case_swing(d):
    # Mickey comes to rest after every way between two rows or screens, also pressed half-way.
    def rest(what, *presses):
        _, ram, _ = run(d, 1000, press("start", *TITLE), *presses)
        check(ram["swing"] & 0xFF != 4 and ram["swing_y"] in (ram["swing_to"], ram["swing_y"] if not ram["swing_to"] else -1),
              f"{what}: state {ram['swing'] & 0xFF}, at {ram['swing_y']}, going to {ram['swing_to']}")
    rest("no saves: New Game", press("c", 500))
    rest("no saves: back", press("c", 500), press("b", 600))
    for saved in ((1,), (1, 2), (1, 2, 3), (3,)):
        for i in (1, 2, 3):
            if i in saved and save(d, i) is None:
                run(d, 2100, new_game(i, 460) if not any(save(d, j) for j in (1, 2, 3)) else [])
                if save(d, i) is None:              # (a copy of slot 1's will do)
                    shutil.copy(os.path.join(d, "slot1.save"), os.path.join(d, f"slot{i}.save"))
        if saved == (3,):
            for i in (1, 2):
                os.remove(os.path.join(d, f"slot{i}.save"))
        rest(f"{saved}: Load Game", press("c", 500))
        rest(f"{saved}: Load Game and back", press("c", 500), press("b", 600))
        for ups in (0, 1, 2):
            up = press("up", *[600 + 60 * i for i in range(ups)])
            new = press("up", 460) + press("c", 520) + up
            rest(f"{saved}: New Game, up {ups}", new)
            rest(f"{saved}: New Game, up {ups}, back", new, press("b", 740))
            for answer in (["up"], ["down"], []):
                a = press(answer[0], 780) if answer else []
                rest(f"{saved}: New Game, up {ups}, C, {answer}", new, press("c", 740), a)
                rest(f"{saved}: New Game, up {ups}, C, {answer}, B", new, press("c", 740), a, press("b", 860))
        for f in range(462, 500, 3):
            rest(f"{saved}: up, C after {f - 460}", press("up", 460), press("c", f))
        for f in range(602, 640, 3):
            rest(f"{saved}: back {f - 600} after up", press("up", 460), press("c", 520), press("up", 600), press("b", f))


def case_attract(d):
    make(d)
    s = raw(d, 1)
    _, _, out = run(d, 9000)
    check("Saved" not in out and raw(d, 1) == s, out)
    check(any(st == 0x0E for _, st in run(d, 9000)[0]), "a demo ran")


def case_off(d):
    make(d)
    s = raw(d, 1)
    states, ram, _ = run(d, 2300, press("start", *TITLE), press("start", 500, 660), slots=False)
    check(seen(states, 0x28) and seen(states, 0x28) < 520 and raw(d, 1) == s and ram["game"] == 0, f"{states}")


def case_damaged(d):
    make(d)
    good = raw(d, 1)
    path = os.path.join(d, "slot1.save")
    for what, data in (("a byte changed", good[:60] + bytes([good[60] ^ 1]) + good[61:]), ("cut short", good[:-100]),
                       ("empty", b""), ("a newer format", good[:8] + struct.pack("<I", 3) + good[12:]),
                       ("another ROM", None)):
        if data is None:
            body = bytes([good[20] ^ 1]) + good[21:]
            data = good[:16] + struct.pack("<I", zlib.crc32(body)) + body
        with open(path, "wb") as f:
            f.write(data)
        # Nothing to load: the cursor is on NEW GAME, and down goes to NO SAVE.
        states, _, _ = run(d, 900, press("start", *TITLE), press("down", 480), press("c", 600))
        check(seen(states, 0x08, 600) and raw(d, 1) == data, f"{what}: LOAD GAME can't be chosen")
        # New Game on it asks.
        states, _, _ = run(d, 1000, press("start", *TITLE), press("c", 500), press("up", 540), press("c", 650, 700))
        check(seen(states, 0x08, 600) is None and raw(d, 1) == data, f"{what}: asked, No")


def case_try_lost(d):
    make(d)
    s = raw(d, 1)
    # A lost try, as the game goes back to the level start after one; then a game over, left.
    lost = ["--poke", "900:FFF324=0002", "--poke", "900:FFF40F.b=1"]
    states, ram, out = run(d, 1400, press("start", *TITLE), press("c", 500, 560), lost)
    check(seen(states, 0x0C, 900) and raw(d, 1) == s, f"{states}")
    over = ["--poke", "900:FFF324=0000", "--poke", "900:FFFF40.b=1", "--poke", "900:FFF449.b=1", "--poke", "900:FFF40F.b=1"]
    states, ram, out = run(d, 3500, press("start", *TITLE), press("c", 500, 560), over)
    check(seen(states, 0x18, 900) and seen(states, 0x02, 900) and raw(d, 1) == s, f"{states}")
    states, ram, _ = run(d, 900, press("start", *TITLE), press("c", 500, 560))
    check(ram["tries"] == 5, f"the tries of the stage's start: {ram}")


def case_go_to_stage(d):
    _, _, out = make(d, ["--go-to-stage", "1900:10"], NEXT)
    check(save(d, 1)["stage"] == 0 and out.count("Saved") == 1, "stopped")


def case_library(d):
    # The hub (stage index 21), a door's part and the hub again: each is saved.
    make(d, ["--poke", "1880:FFFF42=000D"], NEXT, ["--poke", "2200:FFFF4B.b=1"])
    check(save(d, 1)["stage"] == 21, f"{save(d, 1)}")
    run(d, 1500, press("start", *TITLE), press("c", 500, 560), ["--poke", "900:FFFF4B.b=1"],
        ["--poke", "900:FFF453.b=1", "--poke", "900:FFF412.b=1"])
    s = save(d, 1)
    check(s["stage"] == 0x12 and s["gem1"] == 1, f"{s}")
    _, ram, _ = run(d, 900, press("start", *TITLE), press("c", 500, 560))
    check(ram["stage"] == 0x12 and ram["gems"] & 0xFF == 1, f"{ram}")


def case_save_state(d):
    state = os.path.join(d, "x.state")
    other = os.path.join(d, "other")
    os.mkdir(other)
    make(d, VALUES, ["--save-state-at", "1850", state])
    _, _, out = run(d, 700, ["--load-state", state], ["--poke", "1900:FFF412.b=1"])
    check(save(d, 1)["stage"] == 2, "the same game's state goes on saving")
    make(other)
    s = raw(other, 1)
    _, ram, out = run(other, 700, ["--load-state", state], ["--poke", "1900:FFF412.b=1"])
    check(raw(other, 1) == s and ram["game"] == 0, "another game's doesn't")


# Rewind (rewind.h): back from stage 2 into stage 1 and on again. Reaching stage 2 again saves it
# again (what the player has then); the frames run again while rewinding save nothing, even
# across stage 1's start.
def case_rewind_to_earlier_stage(d):
    _, _, out = make(d, VALUES, NEXT, ["--rewind-play", "1850", "1950"])
    check("rewind play: frame 1950 back to 1850" in out, out[-1500:])
    saved = re.findall(r"Saved stage (\d+) in save slot 1", out)
    check(saved == ["1", "2", "2"], f"saves {saved}")
    check(save(d, 1)["stage"] == 2, "stage 2 kept")


def case_rewind_across_stage_start(d):
    _, _, out = make(d, VALUES, NEXT, ["--rewind-play", "1730", "1950"])
    check("rewind play: frame 1950 back to 1730" in out, out[-1500:])
    saved = re.findall(r"Saved stage (\d+) in save slot 1", out)
    check(saved == ["1", "2", "2"], f"saves {saved} (none while rebuilding)")
    check(save(d, 1)["stage"] == 2, "stage 2 kept")


def case_rewind_same_stage(d):
    _, _, out = make(d, VALUES, NEXT, ["--rewind-play", "2000", "2100"])
    saved = re.findall(r"Saved stage (\d+) in save slot 1", out)
    check(saved == ["1", "2"], f"saves {saved} (no new save within the stage)")


def case_hard_practice(d):
    for presses, value in ((1, 1), (3, 2)):
        shutil.rmtree(d)
        os.mkdir(d)
        run(d, 2800, press("start", *TITLE), press("c", 500, 600), press("c", *[700 + 100 * i for i in range(presses)]),
            press("start", 1050, 1210), ["--poke", "2300:FFF412.b=1"])
        s = save(d, 1)
        check(s["difficulty"] == value and s["playing"] == value, f"{s}")
        _, ram, _ = run(d, 900, press("start", *TITLE), press("c", 500, 560))
        check(ram["difficulty"] & 0xFF == value, f"{ram}")


def case_interpreter(d):
    make(d, VALUES, NEXT, ["--no-native"])
    check(save(d, 1)["stage"] == 2, "saved")
    states, ram, _ = run(d, 900, press("start", *TITLE), press("c", 500, 560), ["--no-native"])
    check(ram["tries"] == 5, f"{ram}")


def case_wide_off(d):
    make(d, VALUES, NEXT, ["--no-widescreen"])
    states, ram, _ = run(d, 900, press("start", *TITLE), press("c", 500, 560), ["--no-widescreen"])
    check(ram["tries"] == 5 and save(d, 1)["picture"] == (320, 240), f"{ram}")


def case_coop(d):
    make(d, VALUES, NEXT, ["--join2", "1200"])
    check(save(d, 1)["stage"] == 2, "saved")
    states, ram, _ = run(d, 900, press("start", *TITLE), press("c", 500, 560), ["--join2", "700"])
    check(ram["tries"] == 5 and seen(states, 0x0E), f"{ram}")


def one(name):
    d = tempfile.mkdtemp(prefix="coi_slots_")
    try:
        globals()["case_" + name](d)
        return name, None
    except Exception as e:
        return name, f"{type(e).__name__}: {e}"
    finally:
        shutil.rmtree(d, ignore_errors=True)


def main():
    names = args or [n[5:] for n in globals() if n.startswith("case_")]
    failed = 0
    with ThreadPoolExecutor(4) as pool:
        for name, error in pool.map(one, names):
            print(f"{'ok  ' if not error else 'FAIL'} {name}" + (f"\n     {error[:1500]}" if error else ""), flush=True)
            failed += bool(error)
    print(f"{len(names) - failed} of {len(names)} passed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
