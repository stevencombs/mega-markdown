# Changelog

All notable changes to MEGA#Markdown, the native Markdown editor for the MEGA≡65, are recorded here.

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/). Public versions start at the `v0.7-beta` GitHub release.

## [Unreleased]

`v1.0` is focused on current feature stability. No new editor features are planned for this milestone.

### Added

- Beta-tester GitHub issue forms for bug reports and post-`v1.0` feature requests, plus a template chooser that points general questions and roadmap voting to [Discussions](https://github.com/stevencombs/mega-markdown/discussions).

### Fixed

- Quit is File > Quit or CTRL+Q only. ESC and RUN/STOP at the main screen no longer quit or reset. ESC still backs out of menus, dialogs and prompts, and clears a selection. RUN/STOP is not documented as a cancel key, so it does nothing.
- CTRL+Q waits until CTRL and Q are released before the reset, so a held quit key is not left down when BASIC 65 starts.
- Save As > Floppy > N name prompt now restores the SAVE AS status line when ESC cancels it, and returns to the file list. Find, Replace, and Go to line already cancel on ESC.

### Planned for v1.0

- File menu cleanup
- Repeatable Xemu stability testing
- 1351 mouse navigation in the file list and Preferences windows

## [0.7-beta] - 2026-12-24

Initial public beta release of the native MEGA≡65 Markdown editor. Tag: [`v0.7-beta`](https://github.com/stevencombs/mega-markdown/releases/tag/v0.7-beta).

### Added

- `mega-markdown.d81` bootable disk image (`AUTOBOOT.C65` + `MEGA-MARKDOWN`) and standalone `mega-markdown.prg`
- Full-screen Markdown editing with drop-down menus, formatting shortcuts, live Preview (`CTRL+U`), and 40/80-column display
- Unified Open, Save, and Save As dialogs for `.d81` floppy images and SD card files
- Quit with unsaved-changes confirmation, returning to BASIC `READY.`

### Notes

- Target environment: MEGA≡65 hardware or Xemu (`xmega65`) with BASIC 65 V920413 or newer. Real-hardware testing is still underway.
- SD card saves overwrite an existing file only (`SD: OVERWRITE EXISTING FILE ONLY`). Create new files on a `.d81` disk image.
- Quitting from the autoboot `mega-markdown.d81` resets the machine; `AUTOBOOT.C65` then starts the editor again while the disk stays mounted.
- This is beta software and is not yet stable `v1.0`.

[Unreleased]: https://github.com/stevencombs/mega-markdown/compare/v0.7-beta...HEAD
[0.7-beta]: https://github.com/stevencombs/mega-markdown/releases/tag/v0.7-beta
