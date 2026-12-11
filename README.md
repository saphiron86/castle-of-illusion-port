# Castle of Illusion: PC port

> **AI disclosure:** This project was made with extensive use of AI. Most of the code, tools and documentation were written by Claude, Anthropic's AI coding assistant, under my direction: I chose the features, play-tested every change and decided what went in. Expect the kinds of mistakes AI-written code can contain, and please report any you find in [Issues](https://github.com/saphiron86/castle-of-illusion-port/issues).

An unofficial PC (Windows, Linux and Steam Deck) and Android port of the US Sega Genesis release of *Castle of Illusion Starring Mickey Mouse* (1990), with widescreen, smoother motion and modern display options.

**No game data is included.** This repository and the release downloads contain no ROM, graphics, sound, level data or game code. The port runs the game from your own dump of the cartridge.

**Documentation:** every setting, co-op, Boss Rush, MD+ packs, building from source and the technical notes are on the [project site](https://saphiron86.github.io/castle-of-illusion-port/).

## Features

- **Widescreen:** 400 x 224 (16:9) in every stage and the story scenes, switchable at any time, with the camera, object ranges and sprite clipping adjusted to the wider view.
- **Smoother motion:** Smooth Scrolling (sub-pixel scrolling), Smooth Swinging (ropes and vines at 60 frames a second), Smooth Fades, and High Refresh Interpolation for 120 and 240 Hz displays.
- **Cleaner pictures:** Smooth Water and Smooth Glass (see-through water and jars instead of dithering), Clean Rock Edges and Remove Sprite Limit.
- **Display options:** HQ2x-HQ4x and cleanEdge upscalers, scanlines, and a CRT shader with adjustable mask, glow and curvature.
- **Exact gameplay:** the game's own code runs, translated to native code as it starts, frame for frame as on the console. Every enhancement can be switched off (F3 gives the original game).
- **Two-player co-op:** a second player drops in at any time during a level and plays a second Mickey on the same screen (Windows and Linux).
- **Save slots:** three slots that save your progress by themselves at each stage, with New Game and Load Game screens (F3's Vanilla setting leaves them out).
- **Save states and Rewind:** five save states to go back to at any moment, and Rewind (hold R or Left Trigger) to step back up to two minutes and play on.
- **Boss Rush:** the six boss fights back to back, timed to 1/100 s, from the game's options screen.
- **Time Attack:** a stage, a round or the whole game against the clock, with per-stage splits, best times and a replay of each best run.
- **Achievements:** 21 achievements from Bronze to Platinum, three of them secret, with icons drawn from your ROM ([list](https://saphiron86.github.io/castle-of-illusion-port/achievements.html)).
- **Hardcore:** Hard with 1 power at every level, one try for the whole game and no continues.
- **Sound options:** every sound effect on a channel of its own so nothing cuts the music short, cleaner FM and square-wave chips, 5.1 and 7.1 surround, and volume sliders.
- **MD+ soundtrack packs:** play a fan-made CD-quality soundtrack in place of the game's music.
- **Texture packs (experimental):** draw the game with redrawn art at four times the size, made from your own ROM with the included art dump tool. Still being worked on: you may run into bugs.
- **Cheats:** invincibility, infinite power, tries, items and continues, faster walking, moon jump and more.
- **Controllers and touch:** remappable keyboard and controller buttons, any SDL-supported controller, the Steam Deck's controls, and on-screen controls on Android.
- **Controller rumble**, with an intensity slider (Windows, Linux and Android).
- **Color Vision Deficiency settings:** recolour the game for protanopia, deuteranopia or tritanopia.
- **Screenshots:** F12 or the Share button saves a PNG.
- **Story fast forward:** hold Backspace (Y on a controller) to run story scenes at four times their speed.

## How to play

You need your own dump of the US release: a 524,288-byte (512 KB) `.bin`, `.gen` or `.md` file (or an `.smd` copier dump of it), SHA-1 `4ac3687634a5acc55ac7f156c6de9749158713e4`. Download the latest release from the [Releases](https://github.com/saphiron86/castle-of-illusion-port/releases) page.

### Windows

1. Unzip `coi-port-windows.zip` anywhere.
2. Put your ROM in the `rom` folder beside `coi.exe`.
3. Start `coi.exe`.

### Linux and Steam Deck

64-bit Linux with glibc 2.29 or later (SteamOS, Bazzite, Ubuntu 20.04 and newer, and most other current distributions) and OpenGL 3.3.

1. Unpack `coi-port-linux.tar.gz` anywhere (on a Steam Deck, in Desktop Mode).
2. Put your ROM in the `rom` folder beside `coi`.
3. Start `coi`. It starts fullscreen; F11 switches to a window.

On a Steam Deck, add `coi` to Steam with Games > Add a Non-Steam Game to My Library... in Desktop Mode to play it in Game Mode.

### Android

Android 7.0 or later, on a 64-bit phone with OpenGL ES 3.0.

1. Download `coi-port-android.apk` on the phone and open it (Android asks you to allow installs from your browser or file manager first).
2. On first start, pick your ROM with the file picker. It is copied into the app, so it is asked for only once.
3. Play with the on-screen controls or a USB or Bluetooth controller. The menu button, or Back, opens the menu.

On an Android TV such as the NVIDIA Shield, you can also play with the remote while no controller is connected: hold it sideways, D-pad on the left (see the controls below). Connecting a controller switches to it at once, and the remote is back in play once it disconnects. The remote adds a slight input lag, so a controller is recommended.

### Controls

| Genesis | Keyboard | Controller (Xbox layout) |
|---------|----------|--------------------------|
| D-pad   | arrows   | D-pad or left stick      |
| A       | Z        | X                        |
| B       | X        | A                        |
| C       | C        | B                        |
| Start   | Enter    | Menu                     |
| Fast forward (story scenes) | Backspace (hold) | Y (hold) |
| Port menu | F1     | Back (View)              |
| Save / load state (Game menu) | F5 / F7 | View + LB / View + RB |
| Screenshot | F12 | Share |
| Rewind (Enhancements > Gameplay) | R (hold) | Left Trigger (hold) |

These are the defaults: Game > Controls... in the menu changes the keys and buttons, for each player in co-op, and the on-screen controls' size, opacity and place. F1 and the View button always open the menu.

With the NVIDIA Shield's remote, held sideways with its top to the left: the D-pad moves (turned a quarter turn), the centre button is Start, Back opens the menu, and the three buttons after Back along the same edge (fast forward, play/pause and rewind) are A, B and C.

The menu holds every setting; F2 picks the Enhanced settings (the default), F3 the original game (Vanilla) and F4 your own choices. Settings are remembered between runs. See [Settings](https://saphiron86.github.io/castle-of-illusion-port/settings.html) for what each one does.

## Legal

This is a fan project. It is not affiliated with, endorsed or sponsored by Disney or Sega. *Castle of Illusion*, Mickey Mouse, Sega and Genesis are trademarks of their respective owners, used here only to name the game this port runs. You must supply your own copy of the game; please do not ask for, or share, ROMs.

The project's own code is under the MIT License ([LICENSE](LICENSE)). Third-party libraries and their licences are listed in [THIRD_PARTY_NOTICES.txt](THIRD_PARTY_NOTICES.txt) and on the [Credits](https://saphiron86.github.io/castle-of-illusion-port/credits.html) page.
