# LyricBox — Agent Guide

Thai karaoke app (Qt 6 / C++17), Linux-only. No Windows/macOS blocks remain in the sources.

## Build

Canonical builds run inside the Flatpak sandbox `org.kde.Sdk/x86_64/6.10` (Qt 6.10) — not a local Qt5/qtbase5 build:

```sh
./appimage/build.sh              # AppImage → build-appimage/LyricBox-<ver>-x86_64.AppImage
./appimage/build.sh --smoke-test # build + 12 s offscreen run; SUCCESS = exit 124 (timeout kills the app)
./flatpak/build.sh               # flatpak-builder → local install (needs flatpak-builder)
```

- `LyricBox.pro`: explicit source list (no wildcards), C++17, `core gui sql widgets`, `PKGCONFIG += alsa fluidsynth lilv-0`, `DEFINES += RTMIDI_API_ALSA`. HNK/EMK/SMD/MKK are `exists()`-guarded blocks; EMK/SMD/MKK add `-lz`.
- Version lives in `version.h` (`VER_FILEVERSION_STR` = "1.0.2"). Bump both when releasing.
- AppImage uses a static type2 runtime via `appimagetool --runtime-file` → no `libfuse2` needed on target.
- **Do not cross-compile during development** (`./cross/build.sh` arm64/riscv64, `./cross/package-appimage.sh`): only build cross-arch binaries when explicitly asked to bump the version / cut a release. Native x86_64 builds are fine.

## Project layout

| Path | Purpose |
|------|---------|
| `Midi/` | Parsers (`MidiFile`, `HNKFile`, `EMKFile`, `SMDFile`, `MKKFile`), sequencer/player, `FluidSynthEngine`, LADSPA/LV2 effect hosts, `rtmidi/` (ALSA only) |
| `Widgets/`, `Dialogs/`, `FXDialogs/` | Qt widgets and dialogs (lyrics, channel mixer, settings, per-effect config) |
| `Data/Database_Default.db3` | Initial song database, copied on first run |
| `appimage/`, `flatpak/` | Packaging scripts/manifests |
| `languages/` | `en.ts` / `en.qm` (regenerate with `lrelease`) |
| `Icons/` | Active icons. `Icons/Instruments-backup-original/` is a backup — don't edit by mistake |

`Midi/_BK_MidiPlayer.*` is a legacy backup; ignore it.

## Key entrypoints

- `main.cpp` — splash, one-time `~/.HandyKaraoke` → `~/.LyricBox` data migration, one-time theme migration from legacy `Style.ini` into `LyricBox.conf` (main.cpp:69–83), soundfont loading.
- `MainWindow.cpp` — shortcuts, playlist, frame visibility, `sendDrumPads` (note-on in `keyPressEvent`, note-off in `keyReleaseEvent`).
- `SongDatabase` — SQLite search/insert in a worker `QThread`.
- `MidiPlayer` / `MidiSynthesizer` — playback via FluidSynth. Instrument hosting is effects-only (no VSTi/LV2 instruments).

## Data paths (Config.h)

| Path | Purpose |
|------|---------|
| `~/.LyricBox/Data/Database.db3` | Song database |
| `~/.LyricBox/Config/LyricBox.conf` | Settings, theme (`Theme`/`Fusion`; explicit Light/Dark forces Fusion) |
| `~/.LyricBox/Config/SynthMixer.conf` | Synthesizer mixer |

## Song database quirks

- `SongDatabase::isNewVersion()` returns **true when no migration is needed** (`miscellaneous` table exists) — misleading name; read the code, not the name.
- Per-type song folders: NCN → `NCNPath/Song`, HNK → `HNKPath`, KAR → `KARPath`; EMK/SMD/MKK use their own paths and fall back to `HNKPath` when empty. Types stay distinct even when sharing a folder.
- Import loads existing IDs into RAM once, dedupes by uppercase song ID within a type, inserts only new songs in one final transaction.

## Song formats

- HNK: `HNKF` magic, big-endian sizes, sections MIDI→CUR→LYR. CUR = 16-bit ticks scaled by `resolution / 24`. Odd CUR sizes are fine — read complete byte pairs only; never reject odd size (`MainWindow.cpp` play path, `Utils.cpp::readCurFile`, `SongDatabase.cpp` indexing).
- **HNK/EMK/SMD/MKK sources are git-ignored** (`.gitignore` lists `Midi/*File.*` for those formats). They exist on disk here and `.pro` compiles them via `exists()`, but a fresh clone has only NCN/KAR support until those files are added.

## Keyboard shortcuts (verified)

| Keys | Action |
|------|--------|
| `Ctrl+S` / `Ctrl+O` | Save / load playlist (`.handypl`) — only when the playlist frame is visible |
| `Ctrl+M/J/K/L/H/U/I/O/P` etc. | Drum pad hits (fall through to `sendDrumPads` when playlist is hidden) |
| `Ctrl+Delete` | Delete current search result |
| `*` | Toggle vocal track |
| `Esc` | Hide medley / search frames (context-dependent) |

## Conventions

- `.pro` lists every source explicitly — add new files there.
- UI is Qt Designer `.ui`, not code-generated.
- No tests, linters, or CI. Verify changes by building (`./appimage/build.sh --smoke-test`).
- User-facing reports in Thai.

## Git

- `origin` → `https://git.itcountrythai.com/itcountry/LyricBox`; `github` → fork `banpotk/LyricBox` (upstream `pie62/HandyKaraoke`, default `master`).
- Ref `replace-root` holds a commit whose tree equals `main`'s tree, parented on `github/master` — push with `git push github replace-root:master` once credentials exist (no force-push without explicit need).