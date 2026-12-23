# LyricBox — Agent Guide

## Build (Linux)

```sh
sudo apt install qtbase5-dev qt5-qmake build-essential
mkdir build && cd build
qmake ../LyricBox.pro
make -j$(nproc)
```

No post-link step remains (BASS was removed; the FluidSynth backend links against system libraries). The binary is `LyricBox` in the build directory. No tests, linters, or typechecking exist.

## Project structure

| Directory | Purpose |
|-----------|---------|
| `Midi/` | MIDI file parsing, sequencer, player, synthesizer, I/O |
| `BASSFX/` | Audio DSP effects (EQ, reverb, chorus, distortion, echo, compressor, wah) |
| `BASS/` | Unmodified BASS audio SDK binaries (per-platform subdirs) |
| `Widgets/` | Custom Qt widgets (lyrics, background, channel mixer, rhythm, etc.) |
| `Dialogs/` | Settings & config dialogs |
| `FXDialogs/` | Individual effect configuration dialogs |
| `Data/` | Default SQLite database (`Database_Default.db3`) |
| `3rdParty/` | VSTChecker, WinSparkle |
| `languages/` | Qt translation files (`en.ts` / `en.qm`) |

## Key entrypoints

- `main.cpp:28` — application startup, splash screen, database check, soundfont loading
- `MainWindow.cpp` — keyboard shortcuts, playlist, playback, UI frame management
- `SongDatabase` — SQLite-backed song search/insert/update (runs in a worker `QThread`)
- `MidiPlayer` — playback engine (loads `.mid`/`.kar`/`.hnk` files)
- `MidiSynthesizer` — BASS-based audio rendering with SoundFont + VSTi support

## Platform specifics

- **Linux-only** code is in `#ifdef __linux__` blocks (Fusion style, font loading)
- **Windows-only** code is in `#ifdef _WIN32` / `win32 {}` blocks (VST, WinSparkle auto-update, WinExtras)
- **macOS** has no real support (empty `macx {}` block)
- On Linux, the `Style.ini` config file controls Fusion style (default: off)
- Conditional HNK file support is enabled if `$(QTDIR)/Midi/HNKFile.h` exists

## Data paths (Config.h)

| Path | Purpose |
|------|---------|
| `~/.LyricBox/Data/Database.db3` | Song database (SQLite) |
| `~/.LyricBox/Config/LyricBox.conf` | Application settings |
| `~/.LyricBox/Config/SynthMixer.conf` | Synthesizer mixer settings |

## Song database

SQLite with `songs` table: `id`, `name`, `artist`, `keyname`, `tempo`, `songtype`, `lyrics`, `path`. Supports NCN, HNK, and KAR song formats. Error-prone method: `SongDatabase::isNewVersion()` — returns `true` if the DB does not need migration (subtle: the method name is misleading).

## Keyboard shortcuts (non-obvious ones)

| Keys | Action |
|------|--------|
| `Ctrl+M/J/K/L/H/U/I/O/P` | Drum pad hits |
| `Ctrl+Delete` | Delete current search result |
| `Ctrl+S` / `Ctrl+O` | Save / load playlist (`.handypl`) |
| `Ctrl+X` | Clear search box |
| `*` | Toggle vocal track on/off |
| `Esc` | Hide search/playlist/detail frames |

## C++ conventions

- C++11, Qt 5 (`QT += core gui sql widgets`)
- `.pro` file lists all sources explicitly (no wildcards)
- UI files are Qt Designer `.ui` (not code-generated)
- No automated tests or CI

## Build quirks

- The `.qmake.stash` file is locally generated (don't commit, already ignored)
- `Makefile` is in `.gitignore` — always clean build
- On systemd Linux, `DEFINES -= _ATL_XP_TARGETING` etc. are commented out; reactivate only for Windows XP cross-builds
