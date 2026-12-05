# Changelog

All notable changes to Tanzanite. Format: [Keep a Changelog](https://keepachangelog.com/); versions: [Semantic Versioning](https://semver.org/).

## [0.1.0-alpha.1] — unreleased

First public alpha. For bluebox desktop firmware 1.5.2.

### Added

* **Pads view:** a 16-pad clip launcher, recorder and looper inside EDIT, following the blackbox's Pads workflow. Launch modes, quantize, Excl Groups, recording into pads with RecToPlay and Rec Mon, the Waveform screen with Start, Length and fades, Sync and Beat Count, a file browser with folders, Copy and Paste and preview, Quick Load, Pack and Clean, a 12-stream meter.
* Tanzanite's terracotta accent, also on the EQ curve.
* A keyboard with one-shot capitals, caps lock and 16 symbols.

### Changed (from Cobalt 1.2)

* EDIT opens Pads view first.
* Tracks with no input are no longer greyed on the track headers.
* The Tools header shows Tanz a1.

### Included from Cobalt 1.2

FX1 delay modes (Warp, Granular, Tape, Ducked, Reverse), the Gazer reverb, a gate per track, master saturation, compressor and CPU meters, the overdub fix, scenes, Program Change and Bank Select, MIDI Settings, Phones AUTO cue, themes and the patcher.

### Known issues

* **Normalize** in the File menu is off: it could write noise over the file. It returns when fixed.
* New Project and Save As Template are not refused while a pad records.
* A full card or a card read error during a pad recording is not detected.
* Recordings shorter than 0.8 s are not kept.
* Trim and Save keep only the beat count (ACID) data of a file's extra information.
* A loop with no audio before its Start can dip briefly at each restart.
* Cobalt's effects, gate, saturation, scenes and MIDI features are only partly tested on Tanzanite so far.
