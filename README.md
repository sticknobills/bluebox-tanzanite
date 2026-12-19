# Tanzanite for 1010music bluebox

**Firmware for the 1010music bluebox desktop mixer-recorder that turns it into a performance-oriented sampling loopstation.**

`0.1.0-alpha.3` · for bluebox desktop firmware 1.5.5

Tanzanite adds a blackbox-style 16-pad clip launcher, Octatrack-style crossfader scenes, and a reworked file browser. Features in development include a DAW-style arranger, new effects, and more.

> Tanzanite is unofficial. It is not made, endorsed or supported by 1010music. Back up your SD card before installing. See [NOTICE](NOTICE.md).

**Open the patcher: [sticknobills.github.io/bluebox-tanzanite](https://sticknobills.github.io/bluebox-tanzanite/)**

## Features

**Pads view**

* 16 pads on a page inside EDIT, laid out and played as on the blackbox.
* Up to 12 simultaneous streams from or recordings to the card (6 stereo or 12 mono samples). Limit shared with stock multitrack recorder.
* Pad launching, recording and playback follow the blackbox's Clip mode.
* Launch modes Toggle, Trigger and Gate; launch timing from None to 8 bars.
* Pads are assigned to tracks — recording input on a pad is the track's assigned input and gain. Rec Quant, RecToPlay, input monitoring, count-in and metronome all apply.
* Playing pads return to their assigned track: the track's EQ, compressor, gate, sends and fader all apply as on stock bluebox.
* A Waveform screen with Start, Length, Fade In and Fade Out.
* Sync and Beat Count: as in the blackbox's Clip mode, loops stay on the beat when the tempo changes.
* Each track plays either its recordings on the Edit page or its pads; one button returns tracks to the Edit page.
* A file browser with subfolders, Copy and Paste, Rename, Delete, improved keyboard and preview on the CUE/Phones output.
* Quick Load provides easy access to the file browser directly from Pads view.
* Samples remember their settings: Save stores the loop, sync, fades, Start and Length in the WAV file (new).
* STOP makes playing pads wait for the next PLAY (new).
* Pads are saved with the project.

**Crossfader scenes**

* Load a scene to either the A or B positions.
* On the mixer, EQ and effects page, hold A or B and turn a control to lock it to that value.
* The crossfader moves every locked control between scene A and scene B.
* 16 scenes per project, each holding controls locked to it.
* Learn the crossfader to a MIDI controller; load scenes by Program Change.

**Effects and mixer** (from Cobalt by sbsmnt)

* Five new FX1 delay modes: Warp, Granular, Tape, Ducked and Reverse.
* Gazer, a new FX2 reverb.
* A noise gate on every track.
* Master saturation (Soft and Tape).
* Compressor gain-reduction and CPU meters in the header.
* Phones AUTO cue: the phones follow the cue mix while a track is cued.
* A fix for long overdubs falling behind.

**MIDI**

* Play, record and clear pads from notes, or learn any pad and its level to a controller.
* Pickup: a controller moves a control only once it reaches its value.
* PROJ, B shows the tempo of incoming MIDI clock (new).
* Bank Select loads projects; mapped controllers stay in sync. (from Cobalt by sbsmnt)
* MIDI Out thru and a choice of clock source. (from Cobalt by sbsmnt)

Full guide: [MANUAL](MANUAL.md). Changes per release: [CHANGELOG](CHANGELOG.md).

## Install

1. Download the official desktop **1.5.5** firmware from 1010music.
2. Open the [patcher page](https://sticknobills.github.io/bluebox-tanzanite/). Nothing is uploaded: the page works on your file inside your browser.
3. Drop the official BLUEBOX.BIN on the page. Any other file is refused.
4. Select **Verify and prepare download**.
5. Keep a copy of the official file, and back up your SD card. Copy the new BLUEBOX.BIN to the root of the card.
6. Hold **A** while you switch the bluebox on, and release it at "Bluebox Installer".
7. Open TOOLS: the middle of the header reads **Tanz a3**.

**To go back:** install the official 1.5.5 file the same way.

## Status

This is an alpha. Features are complete enough to play, and some rough edges remain.

## Alpha testing

Tanzanite is in alpha as of December 2026. Alpha testers are welcome to play with it, push it to its limits and report what breaks.

* **Report a problem** in [GitHub Issues](https://github.com/sticknobills/bluebox-tanzanite/issues). Mention the version visible in the TOOLS header (for example Tanz a3), what you pressed, what you expected and what happened. A project or file that shows the problem helps most.
* **Ideas and requests** are welcome in Issues too.
* Back up your SD card before every install, and keep the official 1.5.5 firmware.

## Roadmap

In development, in no fixed order and with no dates:

* A DAW-style arranger on the Edit page: regions, loop ranges and pad launches recorded into the arrangement.
* New effects: a modulation bus, per-track saturation and a DJ filter EQ mode.
* Per-track compressor.
* Fixes from alpha testing.

## Credits

Tanzanite is built on the work of others. [Cobalt](https://github.com/sbsmnt/bluebox-cobalt-mod) by [sbsmnt](https://github.com/sbsmnt) was a starting point; parts of Cobalt come from [BlueLex](https://github.com/lexnels/bluelex-bluebox-euro) by lexnels; Phones AUTO cue is by [Milan Wulf](https://github.com/milanwulf). Pads view follows the blackbox's design and was written from a behaviour description, without copying blackbox code. Full credits and notices: [NOTICE](NOTICE.md).

## Licence

Tanzanite is free software under the [GNU General Public License v3.0](LICENSE). 1010music's firmware is not covered and is never distributed here.
