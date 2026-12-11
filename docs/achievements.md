---
title: Achievements
nav_order: 5.3
---

# Achievements

21 achievements to earn as you play, from Bronze to Platinum, three of them secret. They are the port's own: the original game has none.

Open the list with **Achievements** in the menu (F1, Back/View on a controller, or the touch menu button). It shows how many you have unlocked and the percentage, then each tier with its achievements, Unlocked or Locked. Each has a small square icon drawn from your ROM's own graphics, so no game art comes with the port. Secret achievements show as ??? until they are unlocked. Scroll it with the mouse wheel, by dragging, or with Up and Down (D-pad, left stick, arrow keys, a TV remote's D-pad). The window's close button, B on a controller, Esc, or a TV remote's Back closes it.

When you earn one, a notice slides in from the right edge of the screen with a chime from the game's own sounds.

## The list

| Achievement | Tier | How |
|---|---|---|
| First Steps | Bronze | Complete the first stage. |
| Rainbow Gem | Bronze | Collect your first gem. |
| Forest Cleared | Bronze | Defeat the Old Oak Tree. |
| Toyland Cleared | Bronze | Defeat Jack-in-the-Box. |
| Well Stocked | Bronze | Carry 30 apples or marbles. |
| Two of a Kind | Bronze | Finish a stage in [co-op](coop.md). |
| ??? | Bronze | *Secret.* |
| Storm Weathered | Silver | Defeat the Storm Men. |
| Sweet Victory | Silver | Defeat the Licorice Dragon. |
| Clock Stopper | Silver | Defeat the Oaf. |
| Not a Scratch | Silver | Defeat a boss without losing power. |
| Treasure Hunter | Silver | Score 300,000 points in one game. |
| Rush Survivor | Silver | Finish [Boss Rush](boss-rush.md). |
| Castle of Illusion | Gold | Defeat Mizrabel. |
| The Hard Way | Gold | Defeat Mizrabel on Hard. |
| Iron Mouse | Gold | Finish the game from stage 1 without losing a try, on your own. |
| Against the Clock | Gold | Finish a Full game run in [Time Attack](time-attack.md). |
| Hardcore Legend | Gold | Finish the game on [Hardcore](hardcore.md). |
| ??? | Gold | *Secret.* |
| ??? | Gold | *Secret.* |
| Master of Illusion | Platinum | Earn every other achievement, the secret ones included. |

The three secret achievements are left for you to find: their names and how to earn them stay hidden, in the game too, until they are unlocked.

## What counts

- Any difficulty counts, unless an achievement asks for Hard or Hardcore.
- A game with a cheat on, or started with Debug > Go to stage, unlocks nothing from then until you are back at the title screen.
- Rewind and save states can block some achievements.
- Time Attack runs count; watching a replay doesn't.

## Where they are kept

Your achievements are kept in `achievements.dat`, in the `saves` folder beside the settings file (Debug > Open Settings Folder), with the unlock time of each. Copy it along with your saves to keep them on another computer. The file isn't meant to be edited: one that has been changed or damaged is set aside as `achievements.dat.invalid`, and the list starts again empty.

## How it's made

The port watches the game's RAM after each frame (`port/src/achievements.cpp`): the stage, the score, items, power, tries and the bosses' state. Nothing is patched into the game, so the game runs exactly as it did before. The icons are decoded from the ROM's own sprite and tile graphics the first time they are needed.

For testing, `--achievements-test` lets cheats and Go to stage unlock achievements, and `--achievements-print` lists the ones unlocked at the start and the end of a run.
