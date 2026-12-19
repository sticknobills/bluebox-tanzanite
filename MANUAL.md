# Tanzanite manual

For Tanzanite 0.1.0-alpha.3 on the 1010music bluebox desktop, firmware 1.5.5.

This manual covers what Tanzanite adds and changes. For everything the bluebox already does (tracks, mixer, EQ, recording takes, projects), see the official bluebox manual from 1010music.

## Contents

1. Welcome
2. Set up and install
3. Overview: the screens
4. Pads view
5. Mixer and effects
6. Crossfader scenes
7. MIDI Settings
8. Global settings
9. Differences from the stock bluebox
10. What comes from the blackbox

## 1. Welcome

Tanzanite turns the bluebox desktop into a performance-oriented sampling loopstation. On top of everything the bluebox already does — twelve tracks, a mixer, effects, multitrack recording — it adds a page of 16 pads that record and loop in time, play through the mixer, and follow the tempo. Crossfader scenes fade the whole mix between two settings, and pads and crossfader can be played from a MIDI controller.

More is in development: a DAW-style arranger and new effects. Tanzanite is built on Cobalt 1.2 by sbsmnt; see [NOTICE](NOTICE.md) for credits.

#### What you need

* A bluebox desktop running, or able to run, official firmware 1.5.5.
* The official 1.5.5 firmware file from 1010music.
* A computer with a modern web browser, to make your Tanzanite file.
* An SD card, backed up.

**This is an alpha.** It is complete enough to play. Some rough edges remain. Back up your card before you install, and keep the official firmware file.

## 2. Set up and install

Tanzanite is not a download of firmware. You make your Tanzanite file from your own copy of the official firmware, on the patcher page. No 1010music firmware is distributed.

#### Make the file

1. Download the official desktop **1.5.5** firmware from 1010music. Keep a copy: you need it to go back.
2. Open the patcher page. Nothing is uploaded: it works on your file inside your browser.
3. Drop the official BLUEBOX.BIN on the page. Any other version, or a file already patched, is refused.
4. Select **Verify and prepare download**, and save the new BLUEBOX.BIN.

#### Install it

1. Back up your SD card to your computer.
2. Copy the new BLUEBOX.BIN to the root of the card.
3. Put the card in the bluebox.
4. Hold **A** while you switch the bluebox on. Release it at "Bluebox Installer".
5. When it starts, open **TOOLS**. The middle of the header reads **Tanz a3**; the right of the header still reads 1.5.5.

#### Go back to the official firmware

Install the official 1.5.5 BLUEBOX.BIN the same way. If you no longer have it, download it again from 1010music.

Your projects stay on the card either way. A project saved with pads keeps a small pads.txt file that the official firmware ignores.

**Power.** Use the original bluebox power supply. Most bluebox faults reported by users come from too little power.

## 3. Overview: the screens

Tanzanite uses the bluebox's buttons and pages. What changes:

| Button or page | In Tanzanite |
| -------------- | ------------------------------------------------------------------------------------------------------------------- |
| EDIT | Opens Pads view first. EDIT again opens the Edit page (takes); again, Pads view. |
| Edit page, B | The stock takes browser, with its file load and MIDI learn buttons. EDIT again no longer opens it. |
| FX1, B | Six delay modes: Delay, Warp, Granular, Tape, Ducked, Reverse. |
| FX2, B | Adds the Gazer reverb. |
| TRACK | Adds the GATE knob. |
| MIXER | Adds the Gate sends row and Gate meters. |
| MAIN, B | Adds master saturation and Phones Src AUTO. |
| PROJ, B | BPM shows the tempo of incoming MIDI clock, with one decimal. |
| PROJ, PROJ again | The Scenes page. |
| A or B, held | Locks controls into scene A or B (chapter 6). |
| TOOLS | MIDI Settings; the header shows Tanz a3. |
| Header bar | Three thin meters right of the clock: streams, compressor, CPU. |

#### Pads view screens

| From | Press or touch | Opens |
|---|---|---|
| The grid, empty pad selected | A | Load and Record |
| Load and Record | A | Pad settings (Main, Pos, Conf) |
| Load and Record | Load | File browser |
| The grid, loaded pad selected | A | Waveform |
| Waveform | A | Pad settings (Main, Pos, Conf) |
| Waveform or pad settings | The file name | File browser |
| The grid | LOAD (right-hand panel) | File browser (Quick Load) |
| Any pad screen | B | Back one screen |
| Any pad screen | EDIT | The grid |

**Messages.** Tanzanite's messages appear in one grey box over the page and close by themselves after 2 seconds. The page stays usable under them.

## 4. Pads view

Pads view is a 4 × 4 grid of pads for playing and recording loops, as on the 1010music blackbox. Each pad holds one audio file and plays it through one of the bluebox's tracks, so the track's EQ, compressor, gate, effect sends and fader all shape the sound.

Pads view's screens, settings and names follow the blackbox's Pads workflow. For blackbox users, this chapter notes where Pads view differs. It also explains Pads view in full for anyone new to the blackbox workflow.

### 4.1 Open Pads view

* Press **EDIT**. Pads view opens.
* Press **EDIT** again for the bluebox's Edit page (the multitrack recorder). Press **EDIT** once more to return to Pads view.
* In any pad screen, **EDIT** returns to the pads.

### 4.2 The Pads screen

| Part | What it shows |
| ------------------------------ | -------------------------------------------------------------------------------------------- |
| The grid | 16 pads. Pad 1 is bottom left; the numbers run left to right, then upwards. |
| A pad | Its track's name on the top line, its file name below. |
| The selected pad | Filled in the accent colour. |
| The strip along a pad's bottom | White outline: waiting to start. Blue: playing, filling as it plays. Black: waiting to stop. |
| A red outline | The pad is armed to record, or recording. |
| The right-hand panel | The selected pad's level, the clipboard, or ARM and LOAD (4.4). |
| The header bar | The stream meter, left of the compressor and CPU meters (4.12). |

#### Knobs on the Pads screen

| Knob         | Does                                                    |
| ------------ | ------------------------------------------------------- |
| Top left     | Moves the selection across the pads.                    |
| Bottom left  | Moves the selection down a column, then on to the next. |
| Top right    | Sets the selected pad's level while it plays.           |
| Bottom right | Switches the right-hand panel.                          |

#### Touch

* Touch a loaded pad to select it and play it.
* Touch an empty pad to select it.

### Quick start

Record a loop into a pad and play over it.

1. Plug a synth or drum machine into an input, and set a track to that input as on the stock bluebox (say track 3).
2. Set the tempo in PROJ, or send MIDI clock.
3. Press **EDIT**. Pads view opens.
4. Touch an empty pad, then press **A**. The Load and Record screen opens and arms the pad.
5. Set **Track** to 3. Leave Length on Custom and Rec Quant on 1 bar.
6. Press **PLAY**, then **REC**. Recording starts at the next bar.
7. Play a few bars and press **REC** again: the recording ends at the next bar, and the pad loops it at once.
8. Press **B** or **EDIT** to return to the grid.
9. Touch the pad to stop it at the next bar.

### 4.3 Load a pad

1. Select an empty pad.
2. Press **A**. The Load and Record screen opens.
3. Touch **Load**. The file browser opens in the last folder you used, or in the root Samples folder the first time.
4. Turn any knob to choose a file. Touch **Load**.

The pad takes the file, and the Waveform screen opens (4.7). Press **B** or **EDIT** to return to the pads.

**Change a pad's file.** Select the pad, press **A**, then touch the file name in the top bar. The browser opens in that file's folder with the file selected. Choose another and touch **Load**. The pad keeps its settings, unless the file holds its own (4.11, Settings in the file).

**Quick Load.** To load a file without leaving the grid:

1. Turn the bottom-right knob until the right-hand panel shows **ARM** and **LOAD**.
2. Select a pad, empty or loaded.
3. Touch **LOAD**. The browser opens in the last folder you used.
4. Choose a file and touch **Load**. You return to the pads.

Files must be WAV, 48 kHz, 16-bit or 24-bit. Other files are refused when you load them.

### 4.4 The right-hand panel

Turn the bottom-right knob to switch between three panels.

**Level.** A fader for the selected pad, from −60 dB to +6 dB. Drag it, or turn the top-right knob. The top lights red when the pad's signal reaches full scale. The strip at the bottom shows the pad's channels.

**Clipboard.** Acts on the selected pad:

| Button | Does |
| ------ | ------------------------------------------------------------------------------ |
| CUT | Copies the pad's file and settings, then empties the pad. |
| COPY | Copies the pad's file and settings. |
| PSTE | Writes the copied file and settings into the selected pad, its track included. |
| CLR | Empties the pad and resets its settings. The file stays on the card. |

Select the target pad with the knobs: a touch would also play it.

**ARM and LOAD.** ARM arms the selected pad to record, or disarms it (4.8). LOAD is Quick Load (4.3).

### 4.5 Play pads

As in the blackbox's Clip mode, a pad starts and stops in time with the clock. The **Quant Size** setting chooses the grid: None, 1/16, 1/8, 1/4, 1/2, 1 bar, 2, 4 or 8 bars. A new pad uses 1 bar.

* **Transport running:** touch a pad. It waits (white outline) and starts at the next grid point.
* **Transport stopped:** touch a pad. It waits, and starts when you press **PLAY**. With Quant Size None it plays at once.

**Launch Mode** decides what a touch does:

| Launch Mode | Touch while it plays | Release |
| ----------------- | ----------------------------------- | ----------------------------------------------------------------------- |
| Toggle (new pads) | Stops it at the next grid point. | Nothing. |
| Trigger | Restarts it at the next grid point. | Nothing. |
| Gate | — | Stops it at the next grid point. Releasing before it starts cancels it. |

**Excl Group.** As on the blackbox, pads in the same choke group (A to D) cannot be played together: if two in the same group are launched before a grid point, the one touched last starts. X means no group.

**STOP.** Playing pads stop at once and wait (white outline). At the next **PLAY** they start from their beginning. Pads that were already waiting go on waiting. A pad that was waiting to stop stops.

* To turn off a waiting pad, touch it. This works in every Launch Mode.
* In an Excl Group, only the pad touched last goes on waiting.
* A MIDI Stop does the same as STOP.
* A second STOP returns the playhead to bar 1, as on the stock bluebox. The pads go on waiting.

*(The blackbox stops every pad and leaves none waiting.)*

### 4.6 Tracks, pads and the signal flow

**Where pads sit.** Pads view sits inside each track's channel, after the track's input gain and before its EQ. A track's audio passes through the pad stage on its way to the rest of the channel:

```
Track input ─> Track gain ─> [ PADS ] ─> Track EQ ─> Compressor, gate ─> FX sends ─> Fader ─> Main mix
```

![Signal flow: input, gain, PADS, EQ, compressor, gate and FX, fader](docs/img/signal-flow.svg)

At the pad stage, the track's live audio is diverted. What continues down the channel is the playing pad, the live input, or both. **Rec Mon** decides how much of the live input passes through while a pad plays or records (4.8). Everything after the pad stage applies to both: EQ, compressor, gate, effect sends and fader.

**Takes or pads.** Each track plays either its takes (the recordings on the Edit page) or its pads, never both.

* Starting a pad switches its track to pads, and the track's takes go silent.
* When the track's last playing pad stops, the track switches to its live input.
* The takes stay off until you return the track to them: on the Edit page, use **ARRANGE**. Tracks rejoin their takes at the next bar. Loading a project also returns every track to its takes.
* On the Edit page, a track playing pads shows a blue tag at the start of its lane.

Any track can hold pads, including a track with no input.

**Mixing the live input against a pad.** On one track, the two sources have separate level controls:

| Source | Level set by |
|---|---|
| The live input | The track's input gain, or the volume on the source itself (synth, drum machine) |
| The playing pad | The pad's Level: the level bar, the top-right knob, or Level on Main |

Ride one against the other to blend or crossfade the live sound and the loop. The track's fader then sets the level of both together.

### 4.7 The Waveform screen

Select a loaded pad and press **A**.

| Part | What it shows |
| -------------------- | ------------------------------------------------------------------------------------------------------ |
| Overview strip (top) | The whole file. A blue frame marks the part shown below. |
| Detail view | The waveform, the playhead (white), and the part that plays, between two markers in the accent colour. |
| Str and Len | Start and Length of the part that plays, in samples. |

**Start and Length** choose the part of the file that plays and loops.

* Top-left knob: Start. Top-right knob: Length.
* One knob step moves a marker one screen pixel. Zoom in for finer steps.

#### Moving around

* Drag the waveform to scroll. It keeps moving after you let go, and slows down.
* Pinch with two fingers to zoom.
* Touch the overview to jump there.
* A few seconds after you stop touching, the view follows the playhead again.

Touching the waveform never moves a marker or plays the pad.

Press **A** for the pad's settings pages. Press **B** to go back.

*Differs from the blackbox:* the blackbox's Clip pads have no Start and Length.

### 4.8 Record into a pad

You can record a track's input straight into a pad. The pad then loops what you recorded, in time.

**Arm a pad**, in either of two ways:

* Select an empty pad and press **A**. Its Load and Record screen arms it while the screen is shown.
* Or from the grid, select a pad, empty or loaded, and touch **ARM** on the right-hand panel. It stays armed until you touch ARM again.

On the grid, an armed pad has a red outline. One pad per track can be armed. Arming a loaded pad records a new file into it when you press REC; the old file stays on the card.

#### Record

1. Press **REC**. Every armed pad, and every track armed in MIXER for a take, starts recording.
2. Recording starts at the next **Rec Quant** point.
3. To end it: with a set Length, it ends by itself. With Length Custom, touch the recording pad, or press **REC** again; it ends at the next Rec Quant point.

While anything waits or records, **REC** ends all of it. Pressed again, REC starts everything armed.

**STOP** during a pad recording ends it at once. The pad keeps what was recorded and does not start. *(The blackbox ends at the next Rec Quant point and starts the pad.)*

**From a stopped transport:** press REC. The bluebox's count-in bar runs; the pad records from bar 1. The count-in is not recorded.

#### Load and Record settings

| Setting | Values | What it does |
| --------- | ----------------------- | ------------------------------------------------------------------- |
| Track | 1–12 | The track whose input the pad records and plays through. |
| Length | Custom, 1/4 to 128 bars | Recording length. Custom: until you end it. |
| Rec Quant | None, 1/16 to 8 bars | The grid the recording starts and ends on. |
| RecToPlay | On, Off | On: the pad plays from the exact sample the recording ends. No gap. |
| Rec Mon | On, Auto, Off | When the track's input is heard over the pad (explained below). |

Top knobs choose a row; bottom knobs change its value. The screen shows the input meters and the status: Waiting to start, Recording: bar:beat, Stopping, Recording complete.

#### Rec Mon

| Rec Mon | The track's input is heard |
| --------------- | ------------------------------------------------------------------------------- |
| On | Always, while the pad plays and records. |
| Auto (new pads) | While the pad waits to record, records, or its Load and Record screen is shown. |
| Off | Never, while the pad plays or records. |

**Monitoring level.** The live input you hear through Rec Mon follows the track's input gain only. The pad's Level does not change it. To hear more or less of the input, adjust the track's gain or the source's volume.

To keep a synth heard while you loop it, set Rec Mon to On. To loop it and then play over the loop, leave it on Auto and leave the Load and Record screen.

**After recording**, the pad's Quant Size is set to its Rec Quant, and its Beat Count to the recording's length in beats.

The track's input decides mono or stereo. The pad records at the track's record point, before or after the fader as set on the bluebox. Delay and reverb sends are not recorded.

Recordings go into the project's Samples folder, named like takes with a P: 03-BASS-P0001.wav.

**Metronome.** With the bluebox's record metronome on, it clicks during a pad recording and its count-in.

### 4.9 Pad settings

Select a pad, press **A** (twice on an empty pad). Touch the page names along the bottom to switch pages.

**Main** — knobs

| Setting | Values |
| -------- | ----------------------------------------------------------------- |
| Level | −60 to +6 dB |
| Fade In | 0 to 9 s. Applies when the pad starts. |
| Fade Out | About 5 ms to 38 s. Applies when the pad stops at its grid point. |

**Pos** — top knobs choose a row, bottom knobs change it

| Setting       | Values                                          |
| ------------- | ----------------------------------------------- |
| Loop Mode     | On: loops. Off: plays once.                     |
| Beat Count    | Auto, 1–512 beats (4.10).                       |
| Quant Size    | None, 1/16, 1/8, 1/4, 1/2, 1, 2, 4, 8 bars.     |
| Sync          | Slice, 1 bar, 1/2, 1/4, 1/8, 1/16, None (4.10). |
| Start, Length | As on the Waveform screen.                      |

#### Conf

| Setting     | Values                           |
| ----------- | -------------------------------- |
| Launch Mode | Toggle, Trigger, Gate.           |
| Track       | The track the pad plays through. |
| Excl Group  | X, A, B, C, D.                   |
| Rec Mon     | On, Auto, Off.                   |

The grid icon, top left, picks another pad without leaving the page.

### 4.10 Tempo: Sync and Beat Count

Pads stay on the beat when the tempo changes. They are not time-stretched: the file is cut into steps, and each step starts on the beat at normal speed, as on the blackbox.

* **Beat Count** is the loop's length in beats. **Auto** works it out from the file and the tempo. A file saved with a beat count uses it.
* **Sync** is the step size. 1/16 (new pads) keeps a drum loop tight; longer steps keep sustained sounds smooth. **Slice** restarts the whole file on the beat once per loop.
* Sync works only when Quant Size and Sync are both set (not None).
* A tempo change takes effect from the next step. *(The blackbox waits for the loop to restart.)*
* With Sync None, the file plays to its end and restarts, not tied to the beat.

The tempo comes from the project's BPM, or from MIDI clock. While MIDI clock comes in, BPM in **PROJ, B** shows the clock's tempo with one decimal. Your own BPM setting stays as it is, and shows again when the clock ends.

### 4.11 The file browser

The browser opens from **Load**, from **LOAD** (Quick Load), and from a pad's file name.

| Button | Does |
| ------ | ------------------------------------------------------------------------------------------------------------------------- |
| ← | Back. |
| ^ | Up one folder. |
| File | The File menu. |
| Play | Plays the selected file once on the CUE output (phones with Phones Src CUE or AUTO). Only while nothing plays or records. |
| Load | Opens a folder, or loads a file into the selected pad. |

Any knob moves the selection. Folders come first, then files A to Z.

#### File menu

| Item        | Does                                                    |
| ----------- | ------------------------------------------------------- |
| Save        | Writes the pad's settings into its own file.            |
| Save As     | Saves a copy under a new name, with the pad's settings; asks before overwriting. |
| Trim        | Cuts the file to the pad's Start and Length.            |
| Normalize   | Raises the whole file so its loudest peak is at −1 dB.  |
| Rename      | Renames a file or folder. Pads using the file follow.   |
| Delete      | Deletes a file or folder, after asking.                 |
| To Samples  | Copies the file into the card's Samples folder.         |
| New Folder  | Makes a folder here.                                    |
| Copy, Paste | Copies a file or folder to another folder.              |

Greyed items do not apply to what is selected.

**Settings in the file.** Save, Save As, Trim and Normalize store these pad settings in the WAV file: Loop Mode, Quant Size, Sync, Beat Count, Fade In, Fade Out, Start and Length. After Trim, Start and Length are the whole new file.

* Loading the file into any pad brings these settings back. A file without them changes none of the pad's settings, except that Start and Length go back to the whole file.
* Level, Launch Mode, Track, Excl Group and Rec Mon stay the pad's own.
* A project keeps its own pad settings: loading a project does not read them from the files. Nor does pasting a pad.
* Save As stores the pad's settings only for the selected pad's own file. Any other file is copied as it is.

**If a file action fails**, the message shows an error number. Number 1 is a card error: try again, and check the card if it comes back. Please include the number when you report a problem.

* **Folders:** deleting one asks first, and warns if it holds files other than WAV. Samples, Projects, project folders, their Samples folders and any folder the loaded project uses cannot be deleted.
* **Takes:** a file used by a take cannot be renamed or deleted.
* **Keyboard:** for names. Touch the up arrow for one capital; hold it half a second to lock capitals. The number page has 16 symbols.

#### Card folders

```
Samples/              your sounds, in any folders
Projects/<name>/      the project, its takes as on the stock bluebox
  Samples/            the project's pad recordings and packed files

```

**Pack and Clean**, on the projects page's File menu:

* **Pack** copies every pad file from outside the project into its Samples folder, points the pads at the copies, and saves.
* **Clean** deletes WAV files in the project folder that no pad or take uses.

### 4.12 Streams

The bluebox plays pads and takes from the SD card. Pads view allows **12 streams** at once: a mono file is 1, a stereo file 2. Pads playing or waiting, pads recording and takes playing on the Edit page all count towards this limit. Live inputs do not count.

The **stream meter** in the header fills blue as streams are used and turns orange at 12. A pad start or a REC that would pass 12 is refused: the stream meter flashes red and a message says Stream limit: 12 of 12.

If the card falls behind, a message says why (Card overload, Card read error, Card full). Nothing stops, but new starts and REC are refused until the card catches up.

REC on a pad is refused when less than 256 MB is free on the card (Card almost full).

### 4.13 Pads and projects

* Pads are saved with the project, when you save it. Nothing is saved automatically.
* Loading a project empties the pads and loads its own, stopped.
* A new project starts with no pads.
* A pad whose file is missing shows missing.

## 5. Mixer and effects

#### FX1 delay modes

Open FX1 and press **B** to choose the mode. Each mode shows its own controls; switching modes keeps every mode's settings.

**Delay.** The stock delay, unchanged. New projects start here.

**Warp.** The stock delay with three more controls:

| Control | Does |
| ------- | --------------------------------------------------------------------- |
| Pitch | Shifts each repeat by −12 to +12 semitones, so repeats climb or fall. |
| Drift | Tape-style wow: a slow wobble and a random wander. |
| To Rev | Sends the repeats into the FX2 reverb. |

**Granular.** Records the last 2 seconds and replays them as up to four overlapping grains.

| Control  | Does                                                 |
| -------- | ---------------------------------------------------- |
| Position | How far back grains start: 0 % newest, 100 % oldest. |
| Size ms  | Grain length, 20–250 ms.                             |
| Density  | Overlapping grains, 1–4.                             |
| Pitch    | −12 to +12 semitones.                                |
| Jitter   | Randomises each grain's start.                       |
| Feedback | Feeds grains back, up to 95 %, for evolving clouds.  |
| To Rev   | Send to the FX2 reverb.                              |
| Freeze   | Stops recording; grains play from what is held.      |
| Reverse  | Grains play backwards.                               |

**Tape.** A tape echo: each repeat passes through saturation and filters, so repeats get darker and more driven as they fade.

| Control     | Does                                 |
| ----------- | ------------------------------------ |
| Time, FEEDB | As on Delay.                         |
| Drift       | Wow and flutter.                     |
| Drive       | Saturation of each repeat.           |
| Lo C        | Low cut in the loop (20 Hz is off).  |
| Hi C        | High cut in the loop, 500 Hz–16 kHz. |
| To Rev      | Send to the FX2 reverb.              |
| WILD        | A less polite, more unstable echo.   |

**Ducked.** Repeats duck while you play and swell back in the gaps.

| Control | Does |
| ------------- | ------------------------------------------------------------ |
| Duck | How far the repeats are turned down while the input is loud. |
| Release ms | How fast they return, 20–2000 ms. |
| Pitch, To Rev | As on Warp. |

**Reverse.** Plays the input backwards in overlapping segments.

| Control    | Does                                                      |
| ---------- | --------------------------------------------------------- |
| Segment ms | Slice length, 40–600 ms, or a note division with BEAT on. |
| Feedback   | Repeated reverse echoes.                                  |
| Tone       | Low-pass, 200 Hz to 10 kHz.                               |
| Pitch      | −12 to +12 semitones.                                     |
| To Rev     | Send to the FX2 reverb.                                   |

#### FX2 Gazer reverb

FX2 → B → **Gazer**: a large, modulated reverb with a fuzz stage in front.

| Control | Does |
| ------------------- | ------------------------------------------------------------- |
| Saturate | Fuzz before the reverb, clean at 0. The level stays constant. |
| Size | Room size and decay, about 3 s to 40 s. |
| Diffusion | How smooth the sound is going in. |
| Mod Depth, Rate mHz | Pitch shimmer of the tail, and its speed. |
| Hi C, Lo C | High and low cut going in. |

#### Noise gate

A gate on every track: the **GATE** knob on TRACK, or MIXER → Gate. Threshold −96 dB to −12 dB; the lowest setting is off. MIXER → Gate meters show the level the gate listens to, on the fader's scale, so the meter crosses the fader exactly where the gate opens.

#### Master saturation

MAIN → B, after the compressor:

| Control   | Does                                                        |
| --------- | ----------------------------------------------------------- |
| Saturate  | Amount. 0 is off.                                           |
| Sat Mode  | Soft (smooth) or Tape (highs saturate first, warm low end). |
| Tape Tone | Tape only: where the treble rolls off.                      |
| Sat Out   | Output level, −12 to +6 dB, to compare at equal loudness.   |

#### Phones AUTO cue

MAIN → B → **Phones Src** → **AUTO**: the phones play the cue mix while any track is cued, and the main mix otherwise, like PFL on a DJ mixer. A small headphone icon marks each cued track's header. By Milan Wulf.

#### Meters

Three thin bars right of the clock, left to right:

* **Streams:** how many of the 12 card streams are in use (Pads view, 4.12).
* **Compressor:** the master compressor's gain reduction. Half height is 10 dB, full height 40 dB. A matching strip runs along MAIN → B → Thresh, with marks at 5, 10 and 20 dB.
* **CPU:** green to 70 %, amber to 90 %, red above. A white mark shows the recent peak.

#### Overdub fix

Long overdubs no longer stop with an error because the card falls behind. The audio is unchanged.

## 6. Crossfader scenes

#### What a scene is

A scene holds only the controls you lock in it, as on the Elektron Octatrack. Two scenes are loaded at a time, A and B, and the crossfader moves the mix between them:

* A control locked in both A and B fades from one value to the other.
* A control locked in one of them fades between its normal value and the lock.
* A control locked in neither never moves.

On/off controls and lists (mute, solo, EQ filter type) switch at the middle of the fader. Each project holds 16 scenes. Scenes do not hold the tempo, the delay mode or the reverb style.

#### Quick start

1. Press **PROJ**, then **PROJ** again. The Scenes page opens.
2. Select pad 1 and press **A**. Select pad 2 and press **B**. Both are now blank scenes, on side A and side B.
3. Go to any mixer, EQ or effects page. Hold **B** and turn the controls you want to change. Release B.
4. Return to the Scenes page and move the crossfader from A to B.

#### The Scenes page

| Part | What it does |
|---|---|
| 16 pads | Pad 1 is bottom left. Grey: holds a scene. Dark: empty. A or B: loaded on that side. |
| A, B (buttons) | Put the selected scene on side A or B. An empty pad becomes a blank scene. Press the same letter again to empty the side. |
| Crossfader (right column) | B at the top, A at the bottom. Drag it, or turn the top-right knob. |
| Left knobs | Move the selection. |
| Bottom-right knob | Switches the right column between the crossfader and the clipboard. |
| CUT, COPY, PSTE, CLR | Act on the selected scene. |

Press **PROJ** to go back to the projects.

#### Lock controls into a scene

* Hold **A** or **B** and turn a control. It is locked into the scene on that side. If no scene is loaded there, the first empty pad becomes one.
* Hold the button for 1 second to see the locks. Every control a scene can hold has a teal outline; locked controls show **A**, **B** or **BA**.
* Touch an outlined on/off button to switch and lock it.
* **Remove a lock:** hold the scene's button and hold a finger on the locked control for more than half a second, or turn the control back to its normal value.

A short press of A or B keeps its usual job. A control turned with no button held changes its normal value; the locks stay.

**Sleep** is now A and B held together.

## 7. MIDI Settings

Open **TOOLS → MIDI Settings** with a touch, A or B. B or TOOLS goes back.

| Setting | Does |
|---|---|
| Learn (top right) | Turns the bluebox's MIDI learn mode on or off. |
| Pads Ch | The channel for pad notes: None (default), All or 1–16. |
| Pad Record | On: notes can also record into pads and clear them. Default Off. |
| MIDI Pickup | Jump: a controller moves its control at once. Pickup: only after it reaches the control's current value. |
| Bank CC | Bank Select on CC 0 or CC 32. |
| PC Ch | The channel for Program Change and Bank Select: All, None or 1–16. |
| MIDIStopRcv | The stock setting. |
| MIDI Out | Default (stock), USB Thru (passes USB MIDI to the MIDI out) or All Thru (also MIDI in). Clock and transport are never passed on. |
| Map CC Sync | Sends your mapped controls' values to the controller after a project load or scene change, so LED rings and motor faders follow: Off, USB, USB+MIDI Out, MIDI Out. |
| Clock Src | Which input's clock is followed when more than one sends it: MIDI In first, or USB first. |

#### Learn a controller

1. Turn on **Learn** in MIDI Settings, or in the takes browser (Edit page, B).
2. Open the page with the control, and touch it.
3. Move a controller, or play a note for a pad.
4. Turn Learn off.

As well as the stock controls, you can learn:

* **The crossfader:** a controller (CC).
* **A pad:** a note or a controller button.
* **The pad level bar:** a controller, for the level of the pad selected while learning.

To remove one, hold a finger on it for more than half a second while Learn is on. One note or controller drives one control.

#### Play pads with notes

Set **Pads Ch** to your controller's channel. The notes follow the blackbox:

| Note | Does |
|---|---|
| 36–51 | Play pads 1–16, with each pad's Launch Mode and Quant Size. |
| 100, 101 | Select the previous or next pad. |
| 102 | Play the selected pad. |

With **Pad Record** On:

| Note | Does |
|---|---|
| 68–83 | Record into pad 1–16, if it is empty. The same note again ends the recording. |
| 84–99 | Clear pad 1–16. |
| 103 | Record into the selected pad. |
| 104 | Clear the selected pad. |

#### Program Change and Bank Select

* **Program Change** loads a scene on the side the crossfader is furthest from. Program 0 (PC 1 on gear that counts from 1) is scene 1.
* **Bank Select** loads the project with that Bank #. Set **Bank #** (1–128) in PROJ, B. A number another project has is refused.

The PROJ list marks the loaded project with *.

## 8. Global settings

**Colours.** Tanzanite uses the stock bluebox colours.

**Tools page.** The middle of the header shows the Tanzanite version.

**Settings Tanzanite saves.** Pads are saved in the project (pads.txt in the project folder). Scenes, the crossfader and learned pads are saved in the project file. Bank # and MIDI Settings are saved with the bluebox's settings.

## 9. Differences from the stock bluebox

| Area | Stock | Tanzanite |
| ------------ | ------------------------------------------- | --------------------------------------------------------------------------- |
| EDIT | Opens the Edit page; EDIT again or B opens the takes browser | Opens Pads view; EDIT again the Edit page; B there opens the takes browser |
| Tracks | Play their takes | Play their takes or their pads (4.6) |
| Effects | Delay and reverb | Six delay modes, Gazer reverb, a gate per track, master saturation |
| Header | Clock | Stream, compressor and CPU meters |
| PROJ again | Nothing | Opens the Scenes page |
| A and B | Act when pressed | Act when released; held, they lock controls into a scene. Sleep is A and B held together (stock: B held) |
| MIDI | Learn for mixer controls | Adds crossfader and pad learn, pad notes, Pickup, Program Change, Bank Select, MIDI thru, clock source |
| BPM with MIDI clock | Shows the setting | Shows the clock's tempo |
| Overdubs | May stop on long takes | Fixed |
| Card folders | Projects | Adds Samples/ and each project's Samples/ |

## 10. What comes from the blackbox

Pads view follows the 1010music blackbox's Pads workflow: the 4 × 4 grid, the Load and Record screen, the Waveform screen, the settings and their names, launch modes, quantize, RecToPlay, Rec Mon, Sync and Beat Count, the clipboard, the file browser and the File menu.

It was written from a description of how the blackbox behaves, not from its code. No blackbox code is copied.

#### Where Pads view differs, and why

| Blackbox | Pads view | Why |
| ----------------------------------------------------------- | ---------------------------------------- | -------------------------------- |
| PADS button, BACK, INFO | EDIT, B, A | The bluebox's buttons |
| Pads on one output | Each pad plays through a track | The bluebox is a mixer |
| One input to record | Any armed pads and tracks record at once | Twelve tracks, six stereo inputs |
| Velocity bar | Level bar, plus ARM and LOAD | Level is what a mix needs |
| Clip pads have no Start or Length | Start and Length | To choose the part that loops |
| Fades shown in % | Fades shown in time | Clearer |
| Tempo change waits for the loop | Applies from the next step | Sounded better |
| Sample, Slicer, multi-sample, granular pad modes | Clip mode only | Later |
