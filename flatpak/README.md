# LyricBox — Flatpak packaging

Files in this directory build LyricBox as a Flatpak on Linux.

| File | Purpose |
|------|---------|
| `com.itcountrythai.LyricBox.yml` | Flatpak-builder manifest (runtime, deps, build) |
| `com.itcountrythai.LyricBox.desktop` | Desktop entry |
| `com.itcountrythai.LyricBox.metainfo.xml` | AppStream metadata |
| `build.sh` | Wrapper: installs runtime + builds + installs |

## Prerequisites

```sh
# 1. flatpak (present on most desktops)
flatpak --version

# 2. flatpak-builder  (NOT installed on the dev box — install one of:)
sudo dnf install flatpak-builder                      # Fedora
# or run it as a flatpak:
flatpak install -y flathub org.flatpak.Builder

# 3. Qt6 runtime + SDK (KDE); build.sh installs these for you
flatpak install -y flathub org.kde.Platform//6.10 org.kde.Sdk//6.10
```

## Build

```sh
./flatpak/build.sh
# or manually, from the repo root:
flatpak-builder --user --install --force-clean build-flatpak \
    flatpak/com.itcountrythai.LyricBox.yml
flatpak run com.itcountrythai.LyricBox
```

## What the manifest builds

The KDE runtime provides Qt6, glib, libsndfile, PulseAudio/PipeWire libs. The
audio stack LyricBox needs on top is built as modules:

* `lv2` — LV2 headers and specifications (meson; no example plugins)
* `zix`, `serd`, `sord`, `sratom`, `lilv` — LV2 hosting (meson)
* `fluidsynth` — soundfont MIDI synth (cmake; pulseaudio + pipewire drivers)
* `lyricbox` — the app itself (`qmake6`), installing the binary, desktop
  file, icons (512×512 PNG + SVG) and metainfo.

The manifest source is `type: dir, path: ..`, i.e. it builds the working tree.
For a release, switch it to a `git` source pinned to a tag/commit.

No GitLab account is required. The LV2 dependencies (`zix`, `serd`, `sord`,
`sratom`, `lilv`) use public release archives from
[download.drobilla.net](https://download.drobilla.net/), verified with SHA256.
LV2 uses a checksum-pinned archive from [lv2plug.in](https://lv2plug.in/spec/).
FluidSynth uses its public GitHub repository. `build.sh` disables interactive
Git credential prompts; a source download failure should be checked as a URL
or network issue, not resolved by entering a GitLab username.

## Sandbox notes / known constraints

* **Audio** goes through `--socket=pulseaudio`. FluidSynth is built with the
  pulseaudio and pipewire drivers.
* **Device enumeration** shells out to `pactl` (`MidiSynthesizer::enumerateAudioDevices`).
  `pactl` ships in the freedesktop/KDE runtime; if it is ever absent the device
  list falls back to the default sink only.
* **Files**: soundfonts (`.sf2/.sf3`) and karaoke folders (NCN/HNK/KAR) can live
  anywhere, so the manifest grants `--filesystem=host`. Tighten to
  `--filesystem=home` if you keep everything under `$HOME`.
* **Config/data** stay at `~/.LyricBox` (unchanged from the native build;
  visible to the app through the host filesystem grant).
* **LV2/LADSPA plugins** are optional. To expose the freedesktop plugin sets
  inside the sandbox, install the matching branch, e.g.
  `flatpak install flathub org.freedesktop.LinuxAudio.Plugins.swh//25.08`.
  The extension `version` in the manifest **must match the runtime's freedesktop
  base** (KDE `6.10` → `25.08`, already installed on this box).

## Version / source maintenance

The manifest pins lv2 1.18.10, fluidsynth 2.5.4, serd 0.32.8, sord 0.16.22,
sratom 0.6.22, lilv 0.24.24, and zix 0.6.2. When updating an archive dependency,
update both its archive URL and `sha256` checksum. FluidSynth is
pinned to a Git tag; for Flathub submission, replace the remaining `git`/`dir`
sources with pinned `archive` sources carrying `sha256` checksums.
