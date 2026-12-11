---
title: Time Attack
nav_order: 5.1
---

# Time Attack

Play a stage, a round or the whole game against the clock, with your best times kept and a replay of each best run.

Open it with **TIME ATTACK**, the fourth row of the New Game / Load Game / No Save screen (Start at the title, with [Save Slots](settings.md#game) on), or with **Game > Time Attack** in the menu, which works whatever the game is doing and with Save Slots off. Time Attack has its own menu. Up and down move Mickey between the rows; left and right (or C) change a setting (the rows with `<` and `>`); C or Start picks a row; B goes back.

| Row | What it does |
|---|---|
| RUN | **Stage**: one of the 28 stages. **Round**: a whole level, from its first stage through its boss (The Enchanted Forest, Toyland, The Storm, The Library, The Castle, or Mizrabel alone). **Full game**: stages 1 to 28. |
| STAGE / ROUND | Which one. |
| DIFFICULTY | Normal or Hard. |
| RULES | **Vanilla**: the original game, with widescreen, Smooth Swinging, Easy Bounce and the graphics enhancements off for the run (your upscaler, scanlines, CRT shader and sound settings stay). **Enhanced**: your own settings. Each has its own records. The menu opens on Vanilla when the Quick Settings in use is Vanilla, and on Enhanced for Enhanced or Custom. |
| START | Starts the run. Your best time for the run chosen shows beside it. |
| WATCH BEST RUN | Plays the replay of your best run for the run chosen (greyed out when there is none yet). Start pauses it and plays on, the fast forward button (Y, Backspace or the touch >> button) speeds it up, the Rewind button (Left Trigger, R or the touch button) steps back, and B stops it. |
| BEST TIMES | Your best times for every stage or round, or for the full game round by round, with the difficulty and rules chosen. |

## The run

- The clock counts the game's own frames of level play, from the moment a stage starts until it is cleared: the exit reached, or the boss beaten (Mizrabel: her last hit), as in [Boss Rush](boss-rush.md). Pauses don't count, and neither do the scenes, the score tally and the walks between stages. It shows to 1/100 s in the HUD, in place of the score: the whole run's time so far.
- You have the game's usual tries; losing one restarts the stage as usual, and the time lost counts. There are no continues: a game over ends the run without a record.
- While paused, **A** starts the run again from the beginning and **B** leaves it for Time Attack's menu.
- Rewind, save states, the save slots and co-op are off during a run. Cheats can be on, but a run with a cheat is not recorded: while one is on, the Time Attack menu says so at the bottom (CHEATS ON - TIMES NOT SAVED), until they are all off again.
- A full game run ends at Mizrabel's last hit: the ending isn't played.

## Results and records

After the last clear, the results screen shows each stage's time (each round's in a full game), the total, your best before and how much faster or slower this run was, and NEW RECORD when it beat it. Start goes back to Time Attack's menu.

The best times are kept in `records.dat`, and each best run's replay in `replays/`, in the `saves` folder beside the settings file (Debug > Open Settings Folder). A replay is the game's state when the run began and the buttons pressed each frame after, so it plays the run exactly as it happened. It needs the same ROM, and the MD+ soundtrack on or off as it was.

## How it's made

The port does the timing, the menus and the records (`port/src/time_attack.cpp`), at the top of the game's main loop as Save Slots does, and its screens are drawn the same way as the slot screens. The HUD's clock is 68000 code in `port/src/time_attack.asm`, patched into a separate ROM image that is used only while Time Attack's menu, a run or a replay is on, so the rest of the game runs exactly the code it ran before. Replays use Rewind's input log.

For testing, `--time-attack FRAME:RUN` starts a run at a game frame (RUN is `stage:N`, `round:N` or `full`, then optionally `:hard` and `:enhanced`), `--time-attack-watch FRAME:RUN` plays that run's best replay, and `--time-attack-keep` keeps the records of runs with cheats.
