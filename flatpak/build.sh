#!/usr/bin/env bash
# Convenience wrapper to build + install the LyricBox Flatpak locally.
# Run from anywhere; paths are resolved relative to this script.
set -euo pipefail

# Sources are public; fail clearly instead of asking for Git credentials.
export GIT_TERMINAL_PROMPT=0

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "$HERE/.." && pwd)"
MANIFEST="$HERE/com.itcountrythai.LyricBox.yml"
RUNTIME_VER="6.10"

command -v flatpak >/dev/null || { echo "ERROR: flatpak not installed"; exit 1; }
if ! command -v flatpak-builder >/dev/null; then
    echo "ERROR: flatpak-builder not installed."
    echo "  Fedora:  sudo dnf install flatpak-builder"
    echo "  or:      flatpak install -y flathub org.flatpak.Builder && \\"
    echo "           alias flatpak-builder='flatpak run org.flatpak.Builder'"
    exit 1
fi

# Ensure flathub remote + the Qt6 runtime/sdk are present.
flatpak remote-add --user --if-not-exists flathub \
    https://flathub.org/repo/flathub.flatpakrepo
flatpak install -y --user flathub \
    "org.kde.Platform//${RUNTIME_VER}" "org.kde.Sdk//${RUNTIME_VER}"

cd "$REPO"
flatpak-builder --user --install --force-clean \
    "$REPO/build-flatpak" "$MANIFEST"

echo
echo "Done. Run with:  flatpak run com.itcountrythai.LyricBox"
