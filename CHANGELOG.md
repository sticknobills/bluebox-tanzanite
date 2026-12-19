# Changelog

All notable changes to Tanzanite. Format: [Keep a Changelog](https://keepachangelog.com/); versions: [Semantic Versioning](https://semver.org/).

## [0.1.0-alpha.3] — 2026-12-19

For bluebox desktop firmware **1.5.5**.

### Added

* **Samples remember their settings.** Save, Save As, Trim and Normalize store the pad's Loop Mode, Quant Size, Sync, Beat Count, fades, Start and Length in the WAV file. Loading that file into any pad brings them back. Level, Launch Mode, Track, Excl Group and Rec Mon stay the pad's own.
* **The tempo of incoming MIDI clock** shows as BPM in PROJ, B, with one decimal.

### Changed

* **STOP no longer clears the pads.** Playing pads stop and wait (white outline), and start from their beginning at the next PLAY. Tap a waiting pad to turn it off. A MIDI Stop does the same.
* File actions (Paste, Save, Trim, Normalize) and the waveform picture are much faster.
* A failed file action shows an error number.

### Fixed

* File actions often failed with "File action failed". They now use the card more safely, and try again after a card error.
* After a card error, a pad could play only its first seconds and then stay silent until a restart. The pad now opens its file again by itself.
* A card error at the wrong moment of Save, Trim or Normalize could lose the file.
* A Beat Count saved in a file was not read back when the file was loaded.


## [0.1.0-alpha.2] — 2026-12-17

For bluebox desktop firmware **1.5.5**. The 1.5.2 file is no longer accepted.

### Added

* **Octatrack-style crossfader scenes:** 16 scenes per project that hold only the controls locked in them; a crossfader between scenes A and B; hold A or B to lock controls on the mixer, EQ and effects pages; map the crossfader to a MIDI controller.
* **MIDI control of Pads view:** notes play, record and clear pads as on the blackbox; learn a pad or a pad's level to a note or controller.
* **MIDI Pickup**, and a Learn button in MIDI Settings.
* **Normalize** works and is back in the File menu.

### Changed

* Moved to official firmware 1.5.5, with its recording, card and USB fixes.
* Crossfader scenes replace the 16 mixer snapshots. Scenes saved in alpha 1 load with every control locked. The scene page at PROJ, A and quick save on MAIN are gone; Bank # is in PROJ, B.
* Scenes no longer hold the tempo, the delay mode or the reverb style.
* Sleep is A and B held together. A and B act on release.
* Pads use less CPU.
* Tanzanite uses the stock bluebox colours. The terracotta accent and the theme choice are gone.
* The patcher page is simpler. Restore is removed: keep a copy of the official file to go back.
* Tanzanite is now under the GNU GPL v3.0, as Cobalt and BlueLex are. Tanzanite's own code in alpha 1 was under the MIT licence.
* REC on a pad is refused when less than 256 MB is free on the card.

### Fixed

* **Clean could delete a stock recording in use** if its name held `&` or `'`. If you use alpha 1, update before using Clean.
* Trim could write damaged audio at most Start positions.
* Turning any control crackled while pads played on tracks with no takes.
* A failing USB controller could slow the screen and the pads.

### Known issues

* Learned pads and pad notes are tested in an emulator, not yet with a pad controller on a bluebox.
* One lock-up with a USB MIDI controller was seen during development. Its cause is not known.
* New Project and Save As Template are not refused while a pad records.
* A card read error during a pad recording is not detected. Free space is checked only when REC is pressed.
* Recordings shorter than 0.8 s are not kept.
* Trim and Save keep only the beat count (ACID) data of a file's extra information.
* A loop with no audio before its Start can dip briefly at each restart.

## [0.1.0-alpha.1] — 2026-12-05

First public alpha. For bluebox desktop firmware 1.5.2.

### Added

* **Pads view:** a 16-pad clip launcher, recorder and looper inside EDIT, following the blackbox's Pads workflow. Launch modes, quantize, Excl Groups, recording into pads with RecToPlay and Rec Mon, the Waveform screen with Start, Length and fades, Sync and Beat Count, a file browser with folders, Copy and Paste and preview, Quick Load, Pack and Clean, a 12-stream meter.
* Tanzanite's terracotta accent, also on the EQ curve.
* A keyboard with one-shot capitals, caps lock and 16 symbols.

### Changed (from Cobalt 1.2)

* EDIT opens Pads view first.
* Tracks with no input are no longer greyed on the track headers.
* The Tools header shows Tanz a1.

### Included from Cobalt 1.2

FX1 delay modes (Warp, Granular, Tape, Ducked, Reverse), the Gazer reverb, a gate per track, master saturation, compressor and CPU meters, the overdub fix, scenes, Program Change and Bank Select, MIDI Settings, Phones AUTO cue, themes and the patcher.

### Known issues

* **Normalize** in the File menu is off: it could write noise over the file. It returns when fixed.
* New Project and Save As Template are not refused while a pad records.
* A full card or a card read error during a pad recording is not detected.
* Recordings shorter than 0.8 s are not kept.
* Trim and Save keep only the beat count (ACID) data of a file's extra information.
* A loop with no audio before its Start can dip briefly at each restart.
* Cobalt's effects, gate, saturation, scenes and MIDI features are only partly tested on Tanzanite so far.
