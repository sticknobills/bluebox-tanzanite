# Tanzanite manual

For Tanzanite 0.1.0-alpha.1 on the 1010music bluebox desktop, firmware 1.5.2.

This manual covers what Tanzanite adds and changes. For everything the bluebox already does (tracks, mixer, EQ, recording takes, projects), see the official bluebox manual from 1010music.

## Contents

1. Welcome
2. Set up and install
3. Overview: the screens
4. Quick start
5. Pads view
6. Mixer and effects
7. Scenes and MIDI
8. Settings and themes
9. Differences from the stock bluebox and from Cobalt
10. What comes from the blackbox

## 1. Welcome

Tanzanite turns the bluebox desktop into a performance-oriented sampling loopstation. On top of everything the bluebox already does — twelve tracks, a mixer, effects, multitrack recording — it adds a page of 16 pads that record and loop in time, play through the mixer, and follow the tempo.

Tanzanite started from Cobalt 1.2 by sbsmnt, keeping selected Cobalt features and adding its own. More is in development: a DAW-style arranger, Octatrack-style crossfader scenes and new effects.

#### What you need

* A bluebox desktop running, or able to run, official firmware 1.5.2.
* The official 1.5.2 firmware file from 1010music.
* A computer with a modern web browser, to make your Tanzanite file.
* An SD card, backed up.

**This is an alpha.** It is complete enough to play. Some rough edges remain, and known issues are listed in the CHANGELOG. Back up your card before you install, and keep the official firmware file.

## 2. Set up and install

Tanzanite is not a download of firmware. You make your Tanzanite file from your own copy of the official firmware, on the patcher page. No 1010music firmware is distributed.

#### Make the file

1. Download the official desktop **1.5.2** firmware from 1010music. Keep a copy.
2. Open the patcher page. Nothing is uploaded: it works on your file inside your browser.
3. Drop the official BLUEBOX.BIN on the page. Any other version, or a file already patched, is refused.
4. Choose a theme (chapter 8): Tanzanite default or Bluebox default.
5. Press **Verify and prepare download**, and save the new BLUEBOX.BIN.

#### Install it

1. Back up your SD card to your computer.
2. Copy the new BLUEBOX.BIN to the root of the card.
3. Put the card in the bluebox.
4. Hold **A** while you switch the bluebox on. Release it at "Bluebox Installer".
5. When it starts, open **TOOLS**. The middle of the header reads **Tanz a1**; the right of the header still reads 1.5.2.

#### Go back to the official firmware

Install the official 1.5.2 BLUEBOX.BIN the same way. If you no longer have it, open the patcher, tick **Restore the original**, and drop your Tanzanite file: the page rebuilds the exact official file.

Your projects stay on the card either way. A project saved with pads keeps a small pads.txt file that the official firmware ignores.

**Power.** Use the original bluebox power supply. Most bluebox faults reported by users come from too little power.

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
| PROJ, A | The scene page. |
| TOOLS | MIDI Settings; the header shows Tanz a1. |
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

**Messages.** Tanzanite's messages appear in one grey box over the page and close by themselves after 2 seconds. The page stays usable under them.

## 4. Quick start

Record a loop into a pad and play over it.

1. Plug a synth or drum machine into an input, and set a track to that input as on the stock bluebox (say track 3).
2. Set the tempo in PROJ, or send MIDI clock.
3. Press **EDIT**. Pads view opens.
4. Touch an empty pad, then press **A**. The Load and Record screen opens and arms the pad.
5. Set **Track** to 3. Leave Length on Custom and Rec Quant on 1 bar.
6. Press **PLAY**, then **REC**. Recording starts at the next bar.
7. Play a few bars and press **REC** again: the recording ends at the next bar, and the pad loops it at once.
8. Press **B** or **EDIT** to return to the grid.
9. Touch the pad to stop it at the next bar.

## 5. Pads view

Pads view is a 4 × 4 grid of pads for playing and recording loops, as on the 1010music blackbox. Each pad holds one audio file and plays it through one of the bluebox's tracks, so the track's EQ, compressor, gate, effect sends and fader all shape the sound.

Pads view's screens, settings and names follow the blackbox's Pads workflow. For blackbox users, this chapter notes where Pads view differs. It also explains Pads view in full for anyone new to the blackbox workflow.

### 5.1 Open Pads view

* Press **EDIT**. Pads view opens.
* Press **EDIT** again for the bluebox's Edit page (the multitrack recorder). Press **EDIT** once more to return to Pads view.
* In any pad screen, **EDIT** returns to the pads.

### 5.2 The Pads screen

| Part | What it shows |
| ------------------------------ | -------------------------------------------------------------------------------------------- |
| The grid | 16 pads. Pad 1 is bottom left; the numbers run left to right, then upwards. |
| A pad | Its track's name on the top line, its file name below. |
| The selected pad | Filled in the accent colour. |
| The strip along a pad's bottom | White outline: waiting to start. Blue: playing, filling as it plays. Black: waiting to stop. |
| A red outline | The pad is armed to record, or recording. |
| The right-hand panel | The selected pad's level, the clipboard, or ARM and LOAD (5.4). |
| The header bar | The stream meter, left of the compressor and CPU meters (5.12). |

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

### 5.3 Load a pad

1. Select an empty pad.
2. Press **A**. The Load and Record screen opens.
3. Touch **Load**. The file browser opens in the last folder you used, or in the root Samples folder the first time.
4. Turn any knob to choose a file. Touch **Load**.

The pad takes the file, and the Waveform screen opens (5.7). Press **B** or **EDIT** to return to the pads.

**Change a pad's file.** Select the pad, press **A**, then touch the file name in the top bar. The browser opens in that file's folder with the file selected. Choose another and touch **Load**. The pad keeps its settings.

**Quick Load.** To load a file without leaving the grid:

1. Turn the bottom-right knob until the right-hand panel shows **ARM** and **LOAD**.
2. Select a pad, empty or loaded.
3. Touch **LOAD**. The browser opens in the last folder you used.
4. Choose a file and touch **Load**. You return to the pads.

Files must be WAV, 48 kHz, 16-bit or 24-bit. Other files are refused when you load them.

### 5.4 The right-hand panel

Turn the bottom-right knob to switch between three panels.

**Level.** A fader for the selected pad, from −60 dB to +6 dB. Drag it, or turn the top-right knob. The top lights red when the pad's signal reaches full scale. The strip at the bottom shows the pad's channels.

**Clipboard.** Acts on the selected pad:

| Button | Does |
| ------ | ------------------------------------------------------------------------------ |
| CUT | Copies the pad's file and settings, then empties the pad. |
| COPY | Copies the pad's file and settings. |
| PSTE | Writes the copied file and settings into the selected pad, its track included. |
| CLR | Empties the pad and resets its settings. The file stays on the card. |

Select the target pad with the knobs: a touch would also play it.

**ARM and LOAD.** ARM arms the selected pad to record, or disarms it (5.8). LOAD is Quick Load (5.3).

### 5.5 Play pads

As in the blackbox's Clip mode, a pad starts and stops in time with the clock. The **Quant Size** setting chooses the grid: None, 1/16, 1/8, 1/4, 1/2, 1 bar, 2, 4 or 8 bars. A new pad uses 1 bar.

* **Transport running:** touch a pad. It waits (white outline) and starts at the next grid point.
* **Transport stopped:** touch a pad. It waits, and starts when you press **PLAY**. With Quant Size None it plays at once.

**Launch Mode** decides what a touch does:

| Launch Mode | Touch while it plays | Release |
| ----------------- | ----------------------------------- | ----------------------------------------------------------------------- |
| Toggle (new pads) | Stops it at the next grid point. | Nothing. |
| Trigger | Restarts it at the next grid point. | Nothing. |
| Gate | — | Stops it at the next grid point. Releasing before it starts cancels it. |

**Excl Group.** As on the blackbox, pads in the same choke group (A to D) cannot be played together: if two in the same group are launched before a grid point, the one touched last starts. X means no group.

**STOP.** The first STOP cuts every pad at once, including pads waiting to start or stop; nothing stays queued. A second STOP returns the playhead to bar 1, as on the stock bluebox.

### 5.6 Tracks, pads and the signal flow

**Where pads sit.** Pads view sits inside each track's channel, after the track's input gain and before its EQ. A track's audio passes through the pad stage on its way to the rest of the channel:

```
Track input ─> Track gain ─> [ PADS ] ─> Track EQ ─> Compressor, gate ─> FX sends ─> Fader ─> Main mix
```

![Signal flow: input, gain, PADS, EQ, compressor, gate and FX, fader](docs/img/signal-flow.svg)

At the pad stage, the track's live audio is diverted. What continues down the channel is the playing pad, the live input, or both. **Rec Mon** decides how much of the live input passes through while a pad plays or records (5.8). Everything after the pad stage applies to both: EQ, compressor, gate, effect sends and fader.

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

### 5.7 The Waveform screen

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

### 5.8 Record into a pad

You can record a track's input straight into a pad. The pad then loops what you recorded, in time.

**Arm a pad**, in either of two ways:

* Select an empty pad and press **A**. Its Load and Record screen arms it while the screen is shown.
* Or from the grid, select a pad, empty or loaded, and touch **ARM** on the right-hand panel. It stays armed until you touch ARM again.

On the grid, an armed pad has a red outline. One pad per track can be armed. Arming a loaded pad records a new file into it when you press REC; the old file stays on the card.

#### Record

1. Press **REC**. Every armed pad, and every track armed in MIXER for a take, starts recording.
2. Recording starts at the next **Rec Quant** point.
3. To end it: with a set Length, it ends by itself. With Length Custom, touch the recording pad, or press **REC** again; it ends at the next Rec Quant point.

While anything waits or records, **REC** ends all of it. Pressed again, REC starts everything armed.

**STOP** during a pad recording ends it at once. The pad keeps what was recorded and does not start. *(The blackbox ends at the next Rec Quant point and starts the pad.)*

**From a stopped transport:** press REC. The bluebox's count-in bar runs; the pad records from bar 1. The count-in is not recorded.

#### Load and Record settings

| Setting | Values | What it does |
| --------- | ----------------------- | ------------------------------------------------------------------- |
| Track | 1–12 | The track whose input the pad records and plays through. |
| Length | Custom, 1/4 to 128 bars | Recording length. Custom: until you end it. |
| Rec Quant | None, 1/16 to 8 bars | The grid the recording starts and ends on. |
| RecToPlay | On, Off | On: the pad plays from the exact sample the recording ends. No gap. |
| Rec Mon | On, Auto, Off | When the track's input is heard over the pad (explained below). |

Top knobs choose a row; bottom knobs change its value. The screen shows the input meters and the status: Waiting to start, Recording: bar:beat, Stopping, Recording complete.

#### Rec Mon

| Rec Mon | The track's input is heard |
| --------------- | ------------------------------------------------------------------------------- |
| On | Always, while the pad plays and records. |
| Auto (new pads) | While the pad waits to record, records, or its Load and Record screen is shown. |
| Off | Never, while the pad plays or records. |

**Monitoring level.** The live input you hear through Rec Mon follows the track's input gain only. The pad's Level does not change it. To hear more or less of the input, adjust the track's gain or the source's volume.

To keep a synth heard while you loop it, set Rec Mon to On. To loop it and then play over the loop, leave it on Auto and leave the Load and Record screen.

**After recording**, the pad's Quant Size is set to its Rec Quant, and its Beat Count to the recording's length in beats.

The track's input decides mono or stereo. The pad records at the track's record point, before or after the fader as set on the bluebox. Delay and reverb sends are not recorded.

Recordings go into the project's Samples folder, named like takes with a P: 03-BASS-P0001.wav.

**Metronome.** With the bluebox's record metronome on, it clicks during a pad recording and its count-in.

### 5.9 Pad settings

Select a pad, press **A** (twice on an empty pad). Touch the page names along the bottom to switch pages.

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
| Beat Count    | Auto, 1–512 beats (5.10).                       |
| Quant Size    | None, 1/16, 1/8, 1/4, 1/2, 1, 2, 4, 8 bars.     |
| Sync          | Slice, 1 bar, 1/2, 1/4, 1/8, 1/16, None (5.10). |
| Start, Length | As on the Waveform screen.                      |

#### Conf

| Setting     | Values                           |
| ----------- | -------------------------------- |
| Launch Mode | Toggle, Trigger, Gate.           |
| Track       | The track the pad plays through. |
| Excl Group  | X, A, B, C, D.                   |
| Rec Mon     | On, Auto, Off.                   |

The grid icon, top left, picks another pad without leaving the page.

### 5.10 Tempo: Sync and Beat Count

Pads stay on the beat when the tempo changes. They are not time-stretched: the file is cut into steps, and each step starts on the beat at normal speed, as on the blackbox.

* **Beat Count** is the loop's length in beats. **Auto** works it out from the file and the tempo. A file saved with a beat count uses it.
* **Sync** is the step size. 1/16 (new pads) keeps a drum loop tight; longer steps keep sustained sounds smooth. **Slice** restarts the whole file on the beat once per loop.
* Sync works only when Quant Size and Sync are both set (not None).
* A tempo change takes effect from the next step. *(The blackbox waits for the loop to restart.)*
* With Sync None, the file plays to its end and restarts, not tied to the beat.

The tempo comes from the project's BPM, or from MIDI clock.

### 5.11 The file browser

The browser opens from **Load**, from **LOAD** (Quick Load), and from a pad's file name.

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
| Save        | Writes the pad's Beat Count into its own file.          |
| Save As     | Saves a copy under a new name; asks before overwriting. |
| Trim        | Cuts the file to the pad's Start and Length.            |
| Normalize   | Off in this alpha (see the CHANGELOG).                  |
| Rename      | Renames a file or folder. Pads using the file follow.   |
| Delete      | Deletes a file or folder, after asking.                 |
| To Samples  | Copies the file into the card's Samples folder.         |
| New Folder  | Makes a folder here.                                    |
| Copy, Paste | Copies a file or folder to another folder.              |

Greyed items do not apply to what is selected.

* **Folders:** deleting one asks first, and warns if it holds files other than WAV. Samples, Projects, project folders, their Samples folders and any folder the loaded project uses cannot be deleted.
* **Takes:** a file used by a take cannot be renamed or deleted.
* **Keyboard:** for names. Touch the up arrow for one capital; hold it half a second to lock capitals. The number page has 16 symbols.

#### Card folders

```
Samples/              your sounds, in any folders
Projects/<name>/      the project, its takes as on the stock bluebox
  Samples/            the project's pad recordings and packed files

```

**Pack and Clean**, on the projects page's File menu:

* **Pack** copies every pad file from outside the project into its Samples folder, points the pads at the copies, and saves.
* **Clean** deletes WAV files in the project folder that no pad or take uses.

### 5.12 Streams

The bluebox plays pads and takes from the SD card. Pads view allows **12 streams** at once: a mono file is 1, a stereo file 2. Pads playing or waiting, pads recording and takes playing on the Edit page all count towards this limit. Live inputs do not count.

The **stream meter** in the header fills blue as streams are used and turns orange at 12. A pad start or a REC that would pass 12 is refused: the stream meter flashes red and a message says Stream limit: 12 of 12.

If the card falls behind, a message says why (Card overload, Card read error, Card full). Nothing stops, but new starts and REC are refused until the card catches up.

### 5.13 Pads and projects

* Pads are saved with the project, when you save it. Nothing is saved automatically.
* Loading a project empties the pads and loads its own, stopped.
* A new project starts with no pads.
* A pad whose file is missing shows missing.

## 6. Mixer and effects

From Cobalt by sbsmnt.

#### FX1 delay modes

Open FX1 and press **B** to choose the mode. Each mode shows its own controls; switching modes keeps every mode's settings.

**Delay.** The stock delay, unchanged. New projects start here.

**Warp.** The stock delay with three more controls:

| Control | Does |
| ------- | --------------------------------------------------------------------- |
| Pitch | Shifts each repeat by −12 to +12 semitones, so repeats climb or fall. |
| Drift | Tape-style wow: a slow wobble and a random wander. |
| To Rev | Sends the repeats into the FX2 reverb. |

**Granular.** Records the last 2 seconds and replays them as up to four overlapping grains.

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

**Tape.** A tape echo: each repeat passes through saturation and filters, so repeats get darker and more driven as they fade.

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

A gate on every track: the **GATE** knob on TRACK, or MIXER → Gate. Threshold −96 dB to −12 dB; the lowest setting is off. MIXER → Gate meters show the level the gate listens to, on the fader's scale, so the meter crosses the fader exactly where the gate opens.

#### Master saturation

MAIN → B, after the compressor:

| Control   | Does                                                        |
| --------- | ----------------------------------------------------------- |
| Saturate  | Amount. 0 is off.                                           |
| Sat Mode  | Soft (smooth) or Tape (highs saturate first, warm low end). |
| Tape Tone | Tape only: where the treble rolls off.                      |
| Sat Out   | Output level, −12 to +6 dB, to compare at equal loudness.   |

#### Phones AUTO cue

MAIN → B → **Phones Src** → **AUTO**: the phones play the cue mix while any track is cued, and the main mix otherwise, like PFL on a DJ mixer. A small headphone icon marks each cued track's header. By Milan Wulf.

#### Meters

Three thin bars right of the clock, left to right:

* **Streams:** how many of the 12 card streams are in use (Pads view, 5.12).
* **Compressor:** the master compressor's gain reduction. Half height is 10 dB, full height 40 dB. A matching strip runs along MAIN → B → Thresh, with marks at 5, 10 and 20 dB.
* **CPU:** green to 70 %, amber to 90 %, red above. A white mark shows the recent peak.

#### Overdub fix

Long overdubs no longer stop with an error because the card falls behind. The audio is unchanged.

## 7. Scenes and MIDI

From Cobalt by sbsmnt.

#### Scenes

A scene is a snapshot of the mixer (levels, pregain, pan, sends, mute, solo, compressor, EQ, gate), the master and aux buses, every FX1 and FX2 setting including the effect type, and the tempo. Each project holds 16. Recalling a scene changes only what differs, so playback and recording carry on.

* **Scene page:** in PROJ, select a project and press **A**. Choose **Load Scene** or **Save Scene** and a number, then press **Select**. Press **A** to leave.
* **Quick save:** hold **A** for 2 seconds on MAIN to save the next empty scene.
* **Bank #:** on the scene page, give the project a number (1–128) for MIDI Bank Select. A number another project has is refused.

#### MIDI

* **Program Change** recalls a scene: program 0 (PC 1 on gear that counts from 1) is scene 1.
* **Bank Select** loads the project with that Bank #.
* **TOOLS → MIDI Settings** (touch it, or press B on it):

| Setting | Does |
| ----------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| Bank CC | Bank Select on CC 0 or CC 32. |
| PC Ch | Which channel's Program Change recalls scenes: All, None or 1–16. |
| MIDI Out | Default (stock), USB Thru (passes USB MIDI to the MIDI out) or All Thru (also MIDI in). Clock and transport are never passed on. |
| Map CC Sync | Sends your mapped controls' values to the controller after a project load or scene recall, so LED rings and motor faders follow: Off, USB, USB+MIDI Out, MIDI Out. |
| Clock Src | Which input's clock is followed when more than one sends it: MIDI In first, or USB first. |

The PROJ list marks the loaded project with *.

## 8. Settings and themes

**Colours.** Tanzanite's accent is terracotta. On the patcher page, choose Tanzanite default, or Bluebox default for the stock bluebox colours. Custom colours are coming in a later release.

**Tools page.** The middle of the header shows the Tanzanite version.

**Settings Tanzanite saves.** Pads are saved in the project (pads.txt in the project folder). Scenes and Bank # are saved in the project file. MIDI Settings are saved with the bluebox's settings.

## 9. Differences from the stock bluebox and from Cobalt

#### From the stock bluebox

| Area | Stock | Tanzanite |
| ------------ | ------------------------------------------- | --------------------------------------------------------------------------- |
| EDIT | Opens the Edit page; EDIT again or B opens the takes browser | Opens Pads view; EDIT again the Edit page; B there opens the takes browser |
| Tracks | Play their takes | Play their takes or their pads (5.6) |
| Effects | Delay and reverb | Six delay modes, Gazer reverb, a gate per track, master saturation |
| Header | Clock | Stream, compressor and CPU meters |
| Scenes, MIDI | — | 16 scenes per project; Program Change, Bank Select, MIDI thru, clock source |
| Colours | Pink accent | Terracotta accent; the stock colours remain an option |
| Overdubs | May stop on long takes | Fixed |
| Card folders | Projects | Adds Samples/ and each project's Samples/ |

#### From Cobalt 1.2

| Area | Cobalt | Tanzanite |
| --------------- | ------------------------------- | -------------------------------------------------------------- |
| Accent | Violet | Terracotta; the EQ curve follows it |
| Track headers | Tracks with no input are greyed | Not greyed: a track playing pads or takes must not look unused |
| Tools header | Cblt 1.2 | Tanz a1 |
| Everything else | — | As Cobalt 1.2 |

Tanzanite does not include Cobalt 1.3's features. Some may be added later, one at a time.

## 10. What comes from the blackbox

Pads view follows the 1010music blackbox's Pads workflow: the 4 × 4 grid, the Load and Record screen, the Waveform screen, the settings and their names, launch modes, quantize, RecToPlay, Rec Mon, Sync and Beat Count, the clipboard, the file browser and the File menu.

It was written from a description of how the blackbox behaves, not from its code. No blackbox code is copied.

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
| Pink | Terracotta | Tanzanite's colour |
| Sample, Slicer, multi-sample, granular pad modes | Clip mode only | Later |
