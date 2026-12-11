---
title: Sound
parent: Technical notes
nav_order: 3
---

# Sound: how the game talks to the Z80

The 68000 does not play music or sound effects itself. At boot it loads a driver into Z80 RAM, and afterwards it only posts small requests into a mailbox there. The PC port can therefore emulate the Z80, the YM2612 and the SN76489, and route the 68000's mailbox writes into the emulated Z80 RAM.

Both sides are disassembled: the 68000 code in `src/`, and the Z80 driver in `src/z80driver.asm` (names in `config/z80.txt`). Statements below come from that code; anything not confirmed is marked as such.

## Loading the driver

`LoadSoundDriver` (`$079EE0`, called once from `GameInit`):

1. Holds the Z80 in reset (`Z80_Reset`) and requests its bus (`Z80_BusReq`), waiting until the request is granted.
2. Copies four blocks from ROM into Z80 RAM:

   | ROM label      | ROM address | Z80 address | Size   | Contents |
   |----------------|-------------|-------------|--------|----------|
   | `Z80Driver`    | `$0784B0`   | `$0000`     | `$EF0` | Driver code and tables (`src/z80driver.asm`) |
   | `Z80Data_0F00` | `$0793A0`   | `$0F00`     | `$880` | Not yet examined (probably music and instrument data) |
   | `Z80Data_1900` | `$079C20`   | `$1900`     | `$2C0` | Not yet examined |
   | `Z80Data_1C00` | `$079F76`   | `$1C00`     | `$00F` | Initial mailbox and driver state |

3. Pulses the reset line and releases the bus, so the Z80 starts running at `$0000`.

## How the driver keeps time

The driver is paced by the **YM2612's timers**, not by the vertical blank interrupt:

- `z80_Init` (`$0053`) sets `Drv_StartDelay` (`$1FFF`) to 3 and waits, with interrupts enabled, until `z80_VBlankIRQ` has counted it down. So the Z80 interrupt must fire once per frame from the start.
- `z80_MainLoop` (`$006F`) then polls the YM2612 status register (`$4000`) forever:
  - **timer B** overflow: check the pause state (`z80_CheckPause`), handle new requests (`z80_ProcessRequests`), then run `$0100`;
  - **timer A** overflow: per-tick work at `$00AD`, then `Drv_TickCounter` (`$1C16`) is counted down; when it reaches zero, the full update `z80_UpdateFrame` (`$00D9`) runs and the counter is reloaded from `Drv_TickPeriod` (`$1C17`). `z80_UpdateFrame` also calls `z80_CheckPause` and `z80_ProcessRequests`.
- `z80_VBlankIRQ` (`$0038`) would also run `z80_UpdateFrame`, but only while `Drv_IrqUpdateOff` (`$1C07`) is 0. The mailbox seed sets it to `$80` and nothing in the traced Z80 or 68000 code clears it, so that path appears unused.

**Port requirement:** the YM2612 emulation must implement timers A and B and their status flags faithfully, or the music will run at the wrong tempo or not at all.

## The mailbox at Z80 `$1C00`

| Z80 address | 68000 name         | Z80 name            | Written by | Meaning |
|-------------|--------------------|---------------------|------------|---------|
| `$1C0C`     | `Z80_MusicRequest` | `Mbox_MusicRequest` | `PlaySound`; data command `$F4` | Music request, IDs `$81`-`$9F` |
| `$1C0A`     | `Z80_SfxRequest`   | `Mbox_SfxRequest`   | `PlaySound`, `UpdateSoundPause` | Sound effects and special commands, IDs `$A0`-`$D3` |
| `$1C13`     | `Z80_Paused`       | `Mbox_Paused`       | `UpdateSoundPause` | 1 while the game is paused |
| `$1C12`     | `Z80_PauseState`   | `Drv_PauseState`    | `UpdateSoundPause`; the driver | Driver pause state (below) |
| `$1C08`     | `Z80_LoopRelease`  | `Mbox_LoopRelease`  | `SetSoundLoopRelease`, code at `$00D920`; the driver clears it | Lets a looping sound finish |

Each 68000 write requests the bus, writes one byte and releases the bus. `PlaySound`, `SetSoundLoopRelease` and the code at `$00D920` also wait for the bus grant and mask interrupts around the access; `UpdateSoundPause` does neither, and waits a few `nop`s after the request instead. None of the traced 68000 code reads the mailbox.

### Music

The game stores an ID in `SoundRequest` (`$FFF40E`) and calls `PlaySound` (`$079F86`), directly (100 call sites) or through the RAM stub `PlaySound_RAM` (`$FFFF8A`, 20 uses). IDs below `$A0` go to `$1C0C`.

On timer B ticks and in `z80_UpdateFrame`, `z80_ProcessRequests` checks `$1C0C`. A nonzero value goes to `z80_StartMusic` (`$0532`), which subtracts `$81` (ignoring anything lower), resets playback (`$07D5`), clears the mailbox and starts the song from a pointer table. Sound data command `$F4` writes `$1C0C` itself, so a song can queue the next one.

### Sound effects and special commands

IDs `$A0` and up go to `$1C0A`. `z80_PickSound` (`$086D`) moves a request from `$1C0A` or the second slot `$1C0B` into `Drv_PendingSound` (`$1C09`), and `z80_ProcessRequests` dispatches it:

| ID range    | Handler | Notes |
|-------------|---------|-------|
| below `$80` | none    | ignored |
| `$81`-`$9F` | `$0532` | same song start as `$1C0C` |
| `$A0`-`$C6` | `$05F0` | sound effects |
| `$C7`-`$CF` | `$05E7` | a second sound effect handler, not yet examined |
| `$D0`-`$D3` | `z80_SpecialTable` (`$0509`) | special commands; the game uses `$D0` and `$D1` |
| `$D4`-`$D8` | none    | pass the range check but index past the 4-entry table; never used |
| `$D9` and up | none   | ignored |

The game uses IDs `$81`-`$9E` and `$A0`-`$D1`.

### Pausing

`PauseFlag` (`$FFF41D`) bit 0 is toggled when bit 7 of `$FFF309` is set, probably by the Start button. `UpdateSoundPause` (`$009770`) then:

- on pause: requests sound `$C1` through `$1C0A` and sets `$1C13` to 1;
- on unpause: writes `$80` to `$1C12` and sets `$1C13` to 0.

`Drv_PauseState` (`$1C12`) is handled by `z80_CheckPause`, on timer B ticks and in `z80_UpdateFrame`:

| Value | Meaning |
|-------|---------|
| 0     | running |
| 1     | pause requested: run `$082B` once, then set 2 |
| 2     | paused: skip the rest of the update |
| `$80` | resume: set 0 and restore the six channels at `$1C70` (`z80_Resume`) |

The 68000 never writes 1. Sound data command `$FC` (`z80_Cmd_FC`) does: if `$1C13` is clear it writes `$80` (resume); if it is set, it writes 1 (pause), except that operand 5 resumes instead and operand 4 takes a separate path at `$0A2B`. Most likely the pause sound `$C1` contains `$FC`, so the music stops when the pause sound plays; this has not been checked against the sound data.

### Looping sounds

Sound data command `$FD` (`z80_Cmd_FD`) is a conditional jump: unless `$1C08` is set, it jumps back to the address in its operand, like the unconditional jump `$F6`. When `$1C08` is set, it clears it and continues past the operand.

The 68000 uses this through `SetSoundLoopRelease` (`$002412`): it writes 0 just before requesting sound `$B3`, so the sound keeps looping, and 1 when an object flag is set, which lets it play out. The code at `$00D920` also writes 1.

### Music and effects apart (Game > Volume)

Music and effects share the chips' channels: the game's effects play on FM channel 3 and PSG channel 3, on the music's own. But at any moment a channel is played by one or the other, and the driver keeps a separate track for each: its effect tracks are at Z80 `$1E20` (8 of `$30` bytes: two for the `$C7`-`$CF` effects, then FM 3-6 and PSG 1-3). Bit 7 of a track's first byte is set while it plays, and the second byte is its channel. So the port mixes each channel at the volume of whichever is playing on it (`Sound::update_owners` in `sound.cpp`; PSG 3's noise goes with it). An FM channel stays the effect's until the music keys a note on there, so a fading note keeps its volume. The driver runs as it always does, and with everything at 100% the samples are mixed exactly as without it. The other ways effects and music affect each other are the game's: an effect still takes its channel from the music while it plays.

### Dropped effects, and Extra Sound Channels

Every effect plays on FM channel 3, PSG channel 3 or both, and the driver has one effect track for each channel. A request is accepted only if its priority (a byte for each ID at ROM `$07003E`, index ID - `$81`) is at least that of the last effect accepted, which holds until an effect track ends; otherwise `z80_PickSound` throws it away. An accepted effect replaces the one on its channel. The music's track on that channel goes on silently until the effect ends. The mailbox `$1C0A` holds one request, so one could also be overwritten before the Z80 reads it.

With **Extra Sound Channels** on (`effect_voices.cpp`), the port takes the 68000's writes of effects (`$A0`-`$C6` and `$C8`-`$CF`, except `$C1`) to `$1C0A`, and they never reach the main driver. Each starts a voice: a Z80, a YM2612 and a PSG running a copy of the driver, booted and idle just before a timer B tick, so every effect starts about 2 ms after its request. Of a voice's YM2612 only FM 3 is computed, and a voice costs nothing while it has no effect.

- **Voices don't run out.** They are made as needed. An effect asked for again while it plays restarts on a new voice and the old one fades out over 5 ms, as the original restarts it, so there is at most one voice for each effect and the few fading out.
- **The same loudness.** A voice's FM 3 and PSG go through the same conversion as the main chips and are added to them before the output filters. Only when voices play and the sum passes 32000 of 32767 does a limiter turn the whole mix down, recovering over 150 ms.
- **The pause sound `$C1` stays with the main driver.** Its data silences the music before its first note and pauses the driver after its last (commands `$FC`), so it takes nothing from the music. The voices stand still while the game is paused and then go on where they were.
- **Music and the commands `$D0`-`$D3` go to the main driver.** When it resets its playback because new music starts, effects that end by themselves ring out; when it does for another reason (`$D1`, or a fade's end) the voices fade out.
- **Looping effects** (`$B3` and `$C8`, command `$FD`) get `Mbox_LoopRelease` as the main driver does. One nobody releases ends with new music (with MD+, with a new track), a stop, a reset, or when the game leaves the state it started in.
- **An effect's end.** The driver lets its last note go and the voice stops when it has died away. The one effect that leaves a note held fades out over 50 ms; on the console the music's next note there ends it.
- **The game runs the same.** The 68000 never reads Z80 RAM. Save states hold the voices that are playing; a state from before has none.

### Surround

With **Surround** on Auto and a sound device of 6 or 8 channels, the output is mixed for the speakers (`surround.cpp`). The sound code then also gives the music and the effects apart (`Sound::parts`): each FM and PSG channel goes to whichever of the two is playing on it, as for Game > Volume, and the voices of Extra Sound Channels are effects. Each of the two has its own output filters (DC block, Model 1 Low-Pass). The chips run the same, and in stereo nothing is mixed differently. The MD+ stream has a mixer of its own.

| Speaker | Music and MD+ | Effects | Thunder |
|---|---|---|---|
| Front left, right | as in stereo | 0.39 of those on both sides; those panned to it, 0.78 | 0.7 of their side |
| Centre | - | 0.96 of those on both sides | 0.7 of the mean |
| Surrounds (5.1) | 0.6, 12 ms later | - | 0.7 of their side |
| Sides, backs (7.1) | 0.6, 10 ms later; 0.5, 15 ms later | - | 0.7 of their side |
| LFE, below 80 or 120 Hz (24 dB an octave) | 0.15 of the mean | - | 0.9 of the mean |

The effects play a little quieter than in stereo (0.78, about -2 dB: with speakers around them they sounded louder), three quarters of their power from the centre. Four effects (`$A8`, `$C0`, `$C3`, `$C4`) are panned to one side for part of their length; those parts stay there. If a speaker of the game's mix would pass 32000 of 32767, all of them dip together and recover over 150 ms. SDL reports the device's speakers on Windows and Linux; on Android it only opens stereo by default, so the port asks Android whether an HDMI output takes 6 or 8 channels and opens those (`android_audio.cpp`). The sound then goes out as multichannel PCM; a TV between the box and the receiver may mix it down to stereo (many only pass surround on to eARC when it is Dolby or DTS), and then Surround is best Off.

## Other Z80 bus requests

Most `Z80_BusReq` writes in the game (over 70) are not mailbox traffic. VInt and the VDP helpers request the bus around DMA transfers and release it afterwards, which keeps the Z80 off the bus during DMA on the real console. In the port these requests only need to be accepted; the emulated Z80 can keep running.

## What the port needs

- A Z80 core with 8 KB of RAM, loaded as above when the game calls `LoadSoundDriver`.
- YM2612 emulation **with timers A and B and their status flags**, and SN76489 emulation, at Z80 addresses `$4000`-`$4003` and `$7F11`.
- The Z80 interrupt raised once per frame (needed at least for the start-up delay).
- 68000 writes to `$A00000`-`$A01FFF` going to the emulated Z80 RAM. `Z80_BusReq` bit 0 should read 0 once the bus is granted, and `Z80_Reset` should hold and release the Z80.
- About 59,700 Z80 cycles per frame (3.58 MHz / 60); the driver's tempo comes from the YM2612 timers, so audio stays correct as long as the YM2612 is clocked consistently with the Z80.
- The driver also writes the 68000 bank register (`$6000`) to read data from 68000 ROM. The traced code does this; which data it reads has not been examined yet.

## Open questions

- What the `$C7`-`$CF` handler (`$05E7`) and the special commands `$D0`-`$D3` do.
- What the Z80 reads through the bank register, and what `Z80Data_0F00` and `Z80Data_1900` contain.
- The remaining 15% of `Z80Driver` that the tracer has not reached as code.
