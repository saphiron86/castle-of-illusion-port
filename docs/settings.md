---
title: Settings
nav_order: 3
---

# Settings
{: .no_toc }

F1, or the Back (View) button on a controller, shows or hides a menu bar over the game, which keeps running underneath. Use it with the mouse, with the arrow keys and Enter once it has focus (the game doesn't get those keys while it does), or with a controller: the D-pad or left stick moves, A selects, and B goes back, closing the menu from the top level. While the menu is open, controllers drive only the menu; after it closes, they reach the game again once all their buttons are released. On Android, tap the menu button or press Back. On an Android TV remote held sideways (the way to play when no controller is connected), Back opens and closes the menu, the D-pad moves in it the way the remote is held, and the centre button selects. (Playing with the remote adds a slight input lag: a controller is recommended.) For the first 5 seconds after the port starts, a hint in the top left corner says how to open the menu (the View button while a controller is connected).

1. TOC
{:toc}

## Game

**Reset** (Ctrl+R)
: Restarts the game as if the console were switched off and on, dropping any stage chosen with `--stage` or the Debug menu.

**Time Attack**
: Opens [Time Attack](time-attack.md)'s menu, stopping the game being played. It is also the New Game screen's fourth row when Save Slots is on.

**Save** (F5, or hold View and press LB on a controller)
: Saves the game as it is at that moment to the save slot chosen under Save Slot, replacing what the slot held. A message at the top of the screen says which slot. Off (greyed out) during Boss Rush, a Hardcore game and a Time Attack run, which are meant to be played through.

**Load** (F7, or hold View and press RB)
: Goes back to the game saved in the chosen slot, exactly as it was: the stage, Mickey, the enemies, the music, and in co-op both players. Your Video, Enhancements and cheat settings stay as they are now. A state saved in co-op loaded while you play alone brings Player 2 back out until they press Start to join again; a state saved alone loaded in co-op leaves Player 2 out. A state saved with the MD+ Soundtrack on switches it on again (it needs the same pack), and one saved with it off switches it off. The port refuses a state saved with another ROM or by an incompatible version of the port, and says so; a state saved in co-op usually loads only in the version that saved it. Off during Boss Rush, in a Hardcore game and in a Time Attack run.

**Save Slot**
: Five slots, each shown with the stage and the time it was saved (or Empty). Hovering over a slot (or moving to it with a controller) shows a picture of the game as it was saved: a quarter of the window across in a small window, down to a sixth in a large one. The slot chosen is the one Save and Load use, and it is remembered between runs. The states and their pictures (`slotN.state`, `slotN.ppm`) are kept in a `states` folder beside the settings file (Debug > Open Settings Folder); on Android, in the app's own storage.

On a controller, the View button opens and closes the menu when you let go of it, so that it can also be held for Save (LB) and Load (RB); the menu then stays as it was.

**Save Slots**
: On by default. Start at the title screen then opens a screen with New Game, Load Game, No Save and [Time Attack](time-attack.md), and the port saves your progress by itself in one of three slots. Down and up move, C or Start chooses, and B goes back. Off (as in the Vanilla setting), Start goes to the game's own options screen and nothing is saved. These slots are separate from the five of Save and Load above.
: **New Game** asks which slot to use (and, for one that holds a game, whether you are sure: it is replaced only when the new game's first stage starts), then goes on to the game's options screen. **Load Game** goes straight to the stage the slot holds; it is greyed out while there is nothing to load. **No Save** goes to the options screen, and that game isn't saved.
: A game is saved at the start of every stage: the stage, difficulty, controls, score, power, items, tries, continues and library gems as they were there, so loading always resumes at the stage's start. Losing a try or the whole game saves nothing, so after a game over the slot still holds the last stage you reached. Each slot shows its level, stage, difficulty, the date and time, and a picture from the stage. In co-op, Player 2 rejoins with Start after loading.
: A Hardcore game's save is deleted as soon as its one try is lost. Boss Rush games are never saved: a slot chosen for one keeps what it held. Going to a stage from the Debug menu stops the saving for the rest of that game, and so does loading a save state made in a different one. The saves (`slotN.save`) are kept in a `saves` folder beside the settings file and belong to the ROM they were made with; one that is damaged, from another ROM or from a newer version of the port says so, can't be loaded and is left alone unless you start a new game there.

**Screenshots** (F12, or the Share button on a controller)
: Saves a picture of the game as it is on screen, with widescreen, the upscaler, the CRT shader and a texture pack as they are, but without the menu or messages. A message at the top of the screen says when it is saved. The pictures are PNG files named by the date, time and stage (`coi_YYYY-MM-DD_HH-MM-SS_stageNN.png`), in a `screenshots` folder beside the settings file (Debug > Open Settings Folder); on Android, in `Android/data/<app>/files/screenshots` on the phone's storage, which a file manager or a computer connected by USB can reach. The Share button is the one on Xbox Series, PlayStation 5 (Create) and Switch Pro (Capture) controllers; on Windows the Xbox Game Bar may also react to it. Controls... > Shortcuts changes the key and button.

**Controls...**
: A window for choosing the keys and controller buttons. Select one (with the mouse, a controller or the keyboard) and press the key or button it should be; Escape or the View button cancels, and so does waiting ten seconds. Delete, or Y on a controller, clears the one selected. When the key or button was already another's, the two swap (or the other is left with nothing set, and the window says so).
: **Player 1** and **Player 2** hold the D-pad, A, B, C, Start and co-op's bubble. Player 2's are for two-player co-op: the keyboard's second layout, and the controller Player 2 plays on (joining is Player 2's Start). Every other controller uses Player 1's. The left stick always moves as the D-pad does. The triggers and the right stick can be chosen as buttons too. **Shortcuts** holds the menu (an extra key or button), fast forward, Save, Load, Screenshot and Rewind.
: F1 and the View button (Back on Android) always open the menu and can't be given another use, so the menu can always be reached; View + LB and View + RB always save and load, and the other F-key shortcuts stay as they are. Moving in the menu itself isn't changed, and neither is an Android TV remote. **Reset All to Defaults** puts every key and button back.
: **Touch** (while the on-screen controls are in use): the on-screen controls' size and opacity, and how far the D-pad and A, B and C are moved in from the sides and up from the bottom, and the corner the Rewind button (<<) sits in: bottom right (the default), bottom left, top left or top right. Bottom right, it gives way to the fast forward button during the story scenes. They show behind the window as you change them.

**Volume**
: Master, Music (the game's music and an MD+ soundtrack) and Sound Effects (the game's effects and stage 4's thunder), each from 0 to 100%. At 100% the sound is exactly the game's own.

**Rumble Intensity**
: How strongly the controller rumbles, from 0 (off) to 100%; 70% at first. Letting go of the slider gives a short pulse at the new strength. Greyed out while no controller that can rumble is connected. Quick Settings leaves it alone, so it also stays as it is in Vanilla.
: Mickey's own moments: being hurt, losing a try, bouncing on an enemy, stage 7's springs, landing from a long fall, beating an enemy with a thrown item, stage 12's current, and (lightly) an extra try, a star or a gem. The stage's: the game's own screen shakes, heavy things landing, giant apples and boulders rolling nearby, boss hits and defeats, and stage 4's thunder.
: Only the controller being played with rumbles, not while the keyboard or the touch controls are in use. In co-op, each player feels what happens to their own Mickey, and both feel the stage. The rumble only watches the game: how it plays doesn't change. `--rumble-log FILE` writes every event with its game frame (headless too).

**Stick Deadzone**
: How far a controller's stick must be pushed before it counts, from 10% to 90% of its travel; 40% at first. Lower reacts to a lighter push; higher ignores a worn stick's drift. It is for the left stick, which moves Mickey like the D-pad, and the right stick's directions when they are given a use in Controls. Quick Settings leaves it alone.

**Get the Update** (only when there is one)
: Opens the project's releases page on GitHub in your browser. It appears when the update check has found a release newer than the one you are running, which a message at the top of the screen also announces at start-up.

**Check for Updates**
: On by default. As the port starts, it asks GitHub for the project's newest release, in the background (nothing is sent but the request itself). Switch it off and the port never contacts the internet.

**Exit to desktop** (Alt+F4)
: Closes the port.

## Quick Settings

**Enhanced** (F2)
: Widescreen and every graphics enhancement at its default: Smooth Swinging, Smooth Scrolling, Clean Rock Edges, Smooth Fades, Smooth Water, Smooth Glass, Remove Sprite Limit, Smooth Animation, Weather - Stage 4, Save Slots and Rewind on; Easy Bounce Attack, Upscaler, Scanlines and the CRT shader off; Extra Sound Channels, Clear FM and Clean PSG on, Model 1 Low-Pass off. This is the setting on first launch.

**Vanilla** (F3)
: The original game: 4:3, with all of those enhancements, the Upscaler, Scanlines, the CRT shader and the sound enhancements (Extra Sound Channels, Surround, Clear FM, Clean PSG), Save Slots, Rewind and Easy Bounce Attack off, and Model 1 Low-Pass on, as the original console sounded.

**Custom** (F4)
: Your own choices for those settings, as they were before you last picked Enhanced or Vanilla. Changing any of them yourself switches to Custom. Quick Settings leaves the other Video settings, the rest of Gameplay, MD+ Soundtrack, the controls, the volume, the rumble and the cheats alone.

## Video

**Widescreen**
: Switches between 400 and 320 pixels wide, immediately, even mid-stage. Switching during a stage also updates the camera limits, so the stage plays as if it had started in that mode; the newly shown strips at the sides can show leftover tiles until the view has scrolled across them. `--no-widescreen` starts at the original 320 x 224. How it works: [Widescreen](widescreen.md).

**Fullscreen** (F11 or Alt+Enter)
: Borderless fullscreen at the desktop resolution. Linux starts fullscreen, Windows in a window.

**V-Sync**
: On by default. Each picture is shown in step with the display's refresh, so it never tears. On a display at about 60 Hz the game runs one frame per refresh (the sound is resampled by the tiny speed difference); at other rates game frames are timed as on the console and each refresh shows the latest one. If the driver ignores the request, pictures are still capped near the refresh rate.

**Frame Rate**
: Display (default): pictures follow the display's refresh; at a whole multiple of 60 Hz each game frame is shown for exactly that many refreshes, counted by refresh, not by the clock. 60, 120 or 240: the port times the pictures itself at that multiple of the console's 59.92 a second, whatever the display reports, for variable-refresh (G-Sync, FreeSync) displays; the game runs at exactly the console's speed. Above a display's maximum refresh rate not every picture can be shown; pictures that can't be drawn in time (240 with Smooth Scrolling is a lot of work) are skipped, so the game keeps its speed. `--frame-rate N` for one run.

**High Refresh Interpolation**
: At 120 or 240 pictures a second (Frame Rate, or a display at 120, 180 or 240 Hz with V-Sync), each game frame is shown as evenly spaced moments between the last two game frames instead of repeats: each line's scroll and each sprite (moved with the object that drew it) are placed part of the way along their movement, and with Smooth Scrolling the planes follow its fitted movement. The picture is up to one game frame (17 ms) behind. Off by default; `--interpolate` turns it on for one run.

**Show FPS**
: A counter in the top right: pictures shown per second, and game frames per second when they differ. `--show-fps` shows it for one run.

**Menu Size**
: The size of the menu, its windows (Controls, CRT settings, Achievements) and the notices over the game, achievement notices included. **Auto** (the default) follows the display's own scaling and grows on a big screen: 1.5x from 1620 lines and 2x at 4K, to read from across the room. 100% to 300% set it by hand, as a share of the display's scaling.

**Color Vision Deficiency**
: Off by default. Recolours the game so colours that look alike with a color vision deficiency look apart: **Protanopia** (less sensitive to red), **Deuteranopia** (less sensitive to green) or **Tritanopia** (less sensitive to blue), with a **Strength** of 25, 50, 75 or 100% (100 by default; lower stays closer to the game's own colours). It is daltonization, not a simulation: each colour is worked out as the player would see it, and the difference they would miss is moved into colours they do see (for red and green, mostly towards blue). Greys, black and white stay as they are.
: The game's palette is recoloured where the port turns it into screen colours, so it works the same with both renderers and with every other option: widescreen, the upscalers and the CRT shader, High Refresh Interpolation, Smooth Fades, Smooth Water, Smooth Animation, Weather - Stage 4, co-op, Rewind and screenshots. Save state and save slot pictures keep the colours they were taken in. Texture packs are not recoloured. The menu, the touch controls and the rain drops of Weather - Stage 4 (drawn by the port, not the game) keep their colours.

## Enhancements

### Gameplay

**Easy Bounce Attack**
: Every jump becomes the bounce attack without pressing Down: the port taps Down for one frame after take-off, as a player would. Holding the jump button still decides the height. Off by default; `--easy-bounce` turns it on for one run.

**Rewind** (hold R, or a controller's Left Trigger)
: On by default. While the key or trigger is held, the game steps back in time, one frame at a time at first, then faster; let go and you play on from the moment shown. What came after that moment is forgotten, so you can rewind again from there. The sound fades out while rewinding and comes back with the game as it was at that moment, MD+ music included. Off in Boss Rush, in a Hardcore game and in a Time Attack run (as Save and Load are), and in the Vanilla setting. Changing a setting that rebuilds the game (widescreen, Smooth Swinging, a cheat, loading a state, or Player 2 joining or leaving) starts the record afresh, so Rewind can't go back past it. With Save Slots on, rewinding saves nothing; rewind back into an earlier stage and the slot is saved again when you reach the next stage once more, with what you have then. Controls... > Shortcuts changes the key and button. On Android the touch controls have a Rewind button (<<) to hold, in the corner chosen under Controls... > Touch.

**Rewind Length**
: How far back Rewind can go: 30, 60 (the default) or 120 seconds. The game is kept in memory as it was once a second, with every button press in between: about 4 MB for 60 seconds.

### Audio

**MD+ Soundtrack**
: Plays an MD+ soundtrack pack instead of the game's music; available when a pack is installed, and on by default when one is. Switching it restarts the game. See [MD+ soundtrack packs](mdplus.md). On Android, **Import MD+ Pack...** is here too.

**Extra Sound Channels**
: Every sound effect plays in full, and the music keeps all its notes. In the original the effects share one FM channel and one square-wave channel with the music, so a new effect cuts off the one playing or, if it ranks lower, is never heard, and either way the music loses a part while it plays. With this on, each effect has sound chips of its own. An effect that plays again before it has finished starts over, as in the original. Off: as in the original.

**Surround**
: **Auto** plays in 5.1 or 7.1 when the sound device is set up for it, and in stereo otherwise, following the device when it changes. The music plays from the front speakers as in stereo, with a quieter, slightly delayed copy in the surround speakers and a little of its bass in the subwoofer. The effects play mostly from the centre speaker, and stage 4's thunder from every speaker and the subwoofer. **Off** plays in stereo. **LFE Low-Pass** sets the highest sounds the subwoofer channel gets: 80 Hz (the default) or 120 Hz. The last line shows what is playing. `--surround 6` (5.1), `--surround 8` (7.1) and `--no-surround` for one run.

**Clear FM**
: The FM chip without the "ladder effect": the first consoles' YM2612 distorts quiet sounds a little, which adds a buzzy hiss to soft notes, fades and bass. With this on it sounds as the YM3438 in later consoles does. Off: as the first consoles.

**Clean PSG**
: The square-wave chip (the SN76489: high notes, drums and noise) filtered properly to the output rate, without the faint out-of-tune overtones the simpler mixing lets through.

**Model 1 Low-Pass**
: The authentic Genesis sound: the output filter of the first Mega Drive / Genesis (a first-order low-pass at about 3.4 kHz), which softens the treble for a warmer, slightly muddier sound. Off: the full, unfiltered sound.

The sound enhancements change only what you hear; the game runs the same with them on or off.

### Graphics

**Enhancements**
: A submenu holding the graphics enhancements below, from Smooth Swinging to Weather - Stage 4, with **All On** and **All Off** at the top to switch them all at once (All Off: the picture as in the original; Widescreen and the Upscaler, Scanlines and CRT shader are left alone).

**Smooth Swinging**
: On by default. Vines and ropes swing at 60 frames a second instead of the original 10, with Mickey and the camera moving every frame. The game only has 9 rope poses, stepped every 6 frames; the port builds the poses in between (each rope link moved part of the way) and patches the game to use them, so the swing still takes as long and Mickey's own drawings change when they always did. `--smooth-swing` turns it on for one run.

**Smooth Scrolling**
: On by default. The game scrolls in whole pixels, so at in-between speeds the picture moves unevenly (the foreground 1, 2, 1, 2 pixels a frame while running, the background 1, 1, 1, 0). This draws each line at 4x horizontal resolution and moves each layer by fractions of a pixel to where its recent movement says it should be, so scrolling moves in even steps. Corrections are under a pixel, so starts and stops look as before. Horizontal scrolling only. `--smooth-scroll` and `--no-smooth-scroll` for one run.

**Clean Rock Edges**
: On by default. In the forest stages the rock walls' edge tiles use black for the gaps between stones, so where a rock ends (against the background or the bushes in front) those gaps show as black notches in the original. With this on, black connected to the outer side of a rock edge tile (or within 3 pixels of transparency) takes the colour of what lies beyond it: the background, a bush, or the dark filler beside the rock. `--vanilla-rock-edges` turns it off for one run.

**Smooth Fades**
: On by default. The game fades between screens by stepping each colour one of the console's eight levels at a time, every few frames, so fades show as a handful of jumps. With this on, the colours ease from one step to the next over the time the game takes between steps (so a fade finishes a few frames later than in the original); other palette changes, such as palette cycling and flashes, show at once. `--vanilla-fades` turns it off for one run.

**Smooth Water**
: On by default. The game draws some of its water as a dithered pattern in front of everything but the HUD: a checkerboard of one colour in the tea (stages 20-22), the flooded castle (stages 24-25), the jello pits in Toyland (stages 6-9) and the foam where the cave falls land (stage 10), and streaks with gaps in the waterfalls (stages 11-13). With this on, that water is see-through instead: each of its pixels takes the colour and coverage of the water around it (3 by 3 pixels), laid over what lies beneath with that coverage as its opacity, so a checkerboard becomes an even 50% tint, the foam fades out smoothly and the waterfalls become a see-through sheet. Mickey and the enemies show through it, dimmed, as the dithering suggests.
: The water also moves more smoothly. The big waterfalls of stages 11-13 flow by palette cycling, their colours moving one place every 3 frames; between steps each colour eases towards its next value, so the streaks glide instead of stepping. The small waterfalls in the background of stages 11 and 13 and the trickles down the walls in stages 24-25 cycle a few colours every 16-17 frames; there each step is morphed column by column (the shades slide down to where the next step puts them). The water's surface in stages 24-25 has two animation frames, swapped every 16 frames; the frames in between are morphed column by column too, so the crest rises and falls. The waterspouts in stage 10, which the game animates only by swapping each for its mirror image every few frames (and bobbing it a pixel every 4), are drawn as a smooth loop between the two poses, without the bob; drawing only, the game still moves them as before. The cream at the bottom of stages 15 and 23 has three animation frames, swapped every 12 frames, each its picture moved 48 pixels left; in between, each row is morphed towards the next frame (pixels moving no more than 24 pixels, so its bands sway side to side as their colours blend) and the surface rises and falls in place. The cream stays solid.
: The flood in stage 12 flows by scrolling: it moves left a few pixels every frame, but every 16 frames the game takes it 48 pixels back, as if its waves repeated every 48 pixels (they repeat every 144), so the waves jumped. With this on the jumps are left out and the flood flows steadily; drawing only, the game is unchanged. It stays solid.
: `--vanilla-water` turns Smooth Water off for one run.

**Smooth Glass**
: On by default. The library's glass jars (stages 14 and 16-19) are drawn the same way: their glass is a checkerboard of one colour in the middle and solid at the rim. With this on it is see-through, as Smooth Water does for water, so the wallpaper and anything behind a jar show through it evenly. `--vanilla-glass` turns it off for one run.

**Remove Sprite Limit**
: On by default. The console draws at most 20 sprites on a line and drops the rest, so on busy lines (more of them in the widened view) parts of sprites vanish or flicker. With this on, every sprite on the line is drawn.

**Co-op Dynamic Camera**
: On by default. In two-player co-op the picture zooms in a little while the players are close together and out while they are far apart; only the picture changes. Not on Android.

**Smooth Animation**
: On by default. Many animations the game draws in a few steps move smoothly instead. Drawing only: the game is unchanged. Drawn by the GPU renderer (greyed out without it); without a texture pack (and with no upscaler or CRT shader) the picture is drawn 4 times as tall while one of these shows (2 times on older and lower-end Android devices). `--smooth-animation` turns it on for one run. By stage:
  - Stage 2: the giant apple rolls as one picture, turning smoothly.
  - Stage 5: the boss, the old oak tree, leans back onto its rings and gets up again smoothly and rolls smoothly, and the acorns it drops tumble smoothly in 3D.
  - Stage 6: the jack-in-the-boxes sway on their springs, the pinwheels spin, the bells swing, the white flowers bob, the flower buds open and close and the window shutters swing open.
  - Stage 7: the pinwheels spin, the white flowers bob, the flower buds open and close and the window shutters swing open.
  - Stage 8: the pinwheels spin, the bells swing (upside down too), the flower buds open and close and the window shutters swing open.
  - Stages 16-19 (the Library): the giant apples roll smoothly.
  - Stage 24: the Knights' thrown maces spin, the boulders roll with their travel, and the hanging chains swing when Mickey bumps them, then settle.
  - Stage 26: the gears Mickey stands on, the gears in the background, the big wheels and the big horizontal gears all turn smoothly.
  - Stage 27: the gears and big wheels behind the boss's arena turn smoothly.

**Weather - Stage 4**
: On by default. In stage 4, about ten seconds after night falls, rain starts (fading in), with lightning now and then that lights up the forest, as the final boss's flashes light up its arena, and thunder a second or two after. The rain stops at the rock: none falls in the tunnels and caves, and small splashes (the game's own water splash) play where it lands, on the ground and on the branches. Underground, a flash still lights up the rock. Only the picture and the sound change: the game plays exactly as it does without it. Drawn by the GPU renderer (greyed out without it). `--storm` and `--no-storm` turn it on or off for one run, and `--storm-splash 0.5` makes the splashes half the game's size instead of a quarter.

**Upscaler**
: Off, HQ2x, HQ3x, HQ4x or cleanEdge. HQ2x-4x: Maxim Stepin's hqx filter, which redraws the pixel art at 2, 3 or 4 times the size with smoothed edges and diagonals; the result is then stretched to the window. cleanEdge: torcado's filter, which keeps the art's hard edges and colours and redraws its diagonals and slopes as clean lines, at the window's size (rounded up, up to 6 times); checkerboard and hatched dithering is left as it is. Its Line Width slider (0.45-1.14, default 1.00) makes those lines thinner or bolder, and `--clean-edge-width W` sets it for one run.
: Used only while the CRT shader is off. With Smooth Scrolling on, each layer (planes A and B and the sprites, in front of and behind the others) is enlarged on its own and then moved by its fraction of a pixel, so scrolling stays smooth; sprite outlines are then smoothed against the transparency around them rather than against the scenery. `--hqx N` sets it for one run (5 = cleanEdge) and turns the CRT shader off. On Android, HQ3x and HQ4x aren't offered and cleanEdge turns Smooth Scrolling off.

**Scanlines**
: Off, 25%, 50%, 75% or 100%: dark lines between the game's lines, without the CRT shader's other effects (100% makes them black). Used only while the CRT shader is off. `--scanlines N` sets it for one run and turns the CRT shader off.

**CRT Shader**
: Draws the picture like a CRT television: scanlines, a phosphor mask and a soft glow, blended in linear light. Written for this port after Timothy Lottes' public-domain CRT shader. Off by default; `--crt` turns it on for one run.

**CRT Shader Settings...**
: A window with sliders for scanline and pixel sharpness, glow, brightness, the mask type (slot, aperture grille, stretched VGA, VGA or none), its strength and size, and screen curvature (flat by default), plus a reset button. Changes show at once and are saved.

**Texture Packs (Experimental)**
: Texture pack support is experimental: it is still being worked on, and you may run into bugs.
: A texture pack is the game's art redrawn, at four times the size. Make one from your own ROM: `tools/coi-art-dump` dumps the art as pictures, which you then redraw or run through an upscaler. No game art comes with the port. Put each pack in its own folder in the `texture_packs` folder beside `rom/` (`texture_packs/<pack name>/`).
: **Use a Texture Pack** switches packs on or off; below it, the packs found are listed by folder name, and the one ticked is drawn. A pack loads in the background with a progress bar at the top of the screen; the one in use loads at start-up, before the Sega logo. Packs are drawn by the GPU renderer, and only while the Upscaler is Off and the CRT shader off (the menu says when one of those keeps a pack from showing).
: `--art-pack DIR` draws with the pack in DIR for one run, `--no-art-pack` with none.

## Cheats

**Invincibility**
: Enemies and deadly hazards don't hurt Mickey (no contact, no damage, no hazard death). Falling off the stage still costs a try.

**Infinite Power**
: Hits knock Mickey back but take no power (Game Genie ALKA-AA9Y).

**Infinite Tries**
: Losing a life, falls included, costs no try (ALKT-AA2A, SC8T-AYXR).

**Infinite Items**
: Throwing doesn't use up items (SC6A-AY0L).

**Infinite Continues**
: The continue screen doesn't use up continues.

**Start with Full Power**
: Every life starts with all five power stars, on any difficulty.

**Walk Faster**
: A steady 2.3 pixels a frame instead of 1.4. Based on AMFA-AABN/ADFA-BAVR, which alone makes the speed saw-tooth between the two; the two speed comparisons and the slow-down threshold are raised as well, so Mickey still stops when you let go.

**Moon Jump**
: Holding jump keeps Mickey rising (RHEA-A6ZW, RHEA-A60G). Switches Jump in Midair off.

**Jump in Midair**
: Each press of jump in the air starts a new jump, held for height like a normal one (the first jump too). Unlike the Game Genie version (the moon jump codes plus A1EA-AAF0), which rises only on the frame jump is pressed. Switches Moon Jump off.

## Debug

**Go to stage**
: Starts a new game at the chosen stage straight away, from anywhere (title, attract demo or mid-game), with fresh lives, continues and score; the current stage is ticked. See [Stages](stages.md).

**Open Settings Folder**
: Opens the folder that holds `settings.ini` (and the save states, in `states`, and the save slots, in `saves`) in the file manager.

**Copy System Info**
: Copies the port's version, your system, processor, graphics card, display and controllers, and your settings to the clipboard, to paste into a bug report. Also saved as `system-info.txt` in the settings folder. It holds no names or folder paths (apart from the texture pack's own folder name).

**Copy Crash Report**
: Copies the report of the last crash to the clipboard, to paste into a bug report; greyed out if there is none. After a crash, the next start says so at the top of the screen. The report (`last-crash.txt` in the settings folder) holds where the program crashed, the same information as Copy System Info, and the end of the log. Nothing is ever sent anywhere by itself.

**Show Coordinates**
: Shows the stage (and the game's own index for it, `$FFFF42`), Mickey's position in the level and the camera's in the top right, below the FPS counter when that is on; outside a stage, the `GameState`. Useful when reporting where something happened. `--show-coordinates` shows it for one run.

## Saved settings

Widescreen, Fullscreen, Easy Bounce Attack, the graphics enhancements, V-Sync, Frame Rate, High Refresh Interpolation, MD+ Soundtrack, Extra Sound Channels, Surround, Clear FM, Clean PSG, Model 1 Low-Pass, the volume, the controls (a `key_` or `pad_` line for each one that isn't the default, and the `touch_` lines), Show FPS, Color Vision Deficiency (and its strength), Show Coordinates, the Upscaler (and cleanEdge's Line Width), Scanlines, the CRT shader and its settings, Texture Packs (on or off, and the pack chosen), Quick Settings (and Custom's choices), and the cheats are remembered between runs, one `key = value` line each in `settings.ini`. Delete the file to go back to the defaults.

| Platform | Settings file |
|----------|---------------|
| Windows  | `%APPDATA%\CastleOfIllusion\Port\settings.ini` |
| Linux and Steam Deck | `~/.local/share/CastleOfIllusion/Port/settings.ini` |
| Android  | inside the app's storage |

The same folder holds `log.txt`, the port's messages from the current run (the run before's are in `log-previous.txt`). Your home folder is written as `~` there, so the logs don't show your user name.

## Command-line options

These apply to one run only and don't change the saved settings.

| Option | Effect |
|--------|--------|
| `--no-widescreen` | Start at 320 x 224 |
| `--easy-bounce` | Easy Bounce Attack on |
| `--smooth-swing` | Smooth Swinging on |
| `--smooth-scroll`, `--no-smooth-scroll` | Smooth Scrolling on or off |
| `--vanilla-rock-edges`, `--vanilla-fades`, `--vanilla-water`, `--vanilla-glass` | That enhancement off |
| `--show-fps`, `--show-coordinates` | Show the counter or the coordinates |
| `--interpolate`, `--no-interpolate` | High Refresh Interpolation on or off |
| `--frame-rate N` | Frame Rate 60, 120 or 240 |
| `--mdplus`, `--no-mdplus` | MD+ soundtrack on or off |
| `--extra-sound-channels`, `--no-extra-sound-channels`, `--clear-fm`, `--no-clear-fm`, `--clean-psg`, `--no-clean-psg`, `--model1-low-pass` | That sound enhancement on or off |
| `--master-volume N`, `--music-volume N`, `--effects-volume N` | That volume at N% |
| `--cheat NAME` | A cheat: invincibility, infinite-power, infinite-tries, infinite-items, infinite-continues, full-power, walk-faster, moon-jump, midair-jump (repeat for more) |
| `--crt` | CRT shader on |
| `--color-vision MODE`, `--color-vision-strength N` | Color Vision Deficiency: off, protanopia, deuteranopia or tritanopia, at N% |
| `--art-pack DIR`, `--no-art-pack` | Draw with the texture pack in DIR, or with none |
| `--scanlines N` | Scanlines at N% |
| `--hqx N` | Upscaler: 2-4 for HQ2x-HQ4x, 5 for cleanEdge |
| `--clean-edge-width W` | cleanEdge's Line Width |
| `--save-slots`, `--no-save-slots` | Save Slots on or off (off by itself with `--stage`) |
| `--saves DIR` | Keep the save slots in DIR |
| `--stage N` | Start the first level at stage N ([Stages](stages.md)) |
| `--show-state` | The current `GameState` in the window title |
| `--no-native` | Run the game's code on the interpreter instead of the translator ([Native code](native.md)) |
| `--vdp-threads N` | Threads that help the CPU renderer draw lines (when the GPU renderer isn't drawing): 0 for none; by default one less than the processor's cores, at most 7 |
| `--console` | Windows: also show a terminal with the port's messages |
