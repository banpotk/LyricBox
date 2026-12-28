#!/usr/bin/env bash
#
# LyricBox — แพ็ก AppImage สำหรับ arm64 / riscv64 จากไบนารี cross-build
# (./cross/build.sh <arch> ต้องบิลด์ไว้ก่อน)
#
# วิธีทำ (ต่างจาก appimage/build.sh ของ x86_64):
#   linuxdeploy รันบนโฮสต์ x86_64 ตรวจไบนารีต่างสถาปัตย์ไม่ได้ (ldd ใช้ไม่ได้ข้าม arch)
#   จึงจัด AppDir เอง: คัดลอกไลบรารีตาม NEEDED แบบ BFS จาก sysroot + Qt plugins
#   แล้วแพ็กด้วย appimagetool ของโฮสต์คู่กับ runtime ของปลายทาง
#
# runtime:
#   aarch64  — ทางการ (AppImage/type2-runtime continuous)
#   riscv64  — ยังไม่มีทางการ (PR AppImage/type2-runtime#156 ยังไม่ merge)
#              ใช้บิลด์จาก CI ของ fork ผู้ทำ PR (gianlucarenzi/type2-runtime, tag ports-1)
#              ตรวจ SHA256 ก่อนใช้เสมอ; upstream appimagetool ไม่รู้จัก arch riscv64
#              จึงแพ็กด้วย ARCH=x86_64 (ทริคเดียวกับที่ชุมชนใช้) — ตัว runtime คือตัวกำหนด arch จริง
#
# วิธีใช้:
#   ./cross/package-appimage.sh arm64    # -> build-cross/LyricBox-<ver>-aarch64.AppImage
#   ./cross/package-appimage.sh riscv64  # -> build-cross/LyricBox-<ver>-riscv64.AppImage
#   ./cross/package-appimage.sh all
#
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "$HERE/.." && pwd)"
BASE="$REPO/build-cross"
CACHE="${LYRICBOX_APPIMAGE_CACHE:-${XDG_CACHE_HOME:-$HOME/.cache}/lyricbox-appimage}"
VERSION="$(sed -n 's/.*VER_FILEVERSION_STR[[:space:]]*"\([^"\\]*\).*/\1/p' "$REPO/version.h" | head -1)"

URL_RT_AARCH64="https://github.com/AppImage/type2-runtime/releases/download/continuous/runtime-aarch64"
URL_RT_RISCV64="https://github.com/gianlucarenzi/type2-runtime/releases/download/ports-1/runtime-riscv64"
SHA256_RT_RISCV64="8a6daf401dd8ee4b438bd90a27cba13e21cbe172be126003dd969143d459390b"
URL_APPIMAGETOOL="https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-x86_64.AppImage"

log()  { printf '==> %s\n' "$*"; }
warn() { printf 'WARNING: %s\n' "$*" >&2; }
err()  { printf 'ERROR: %s\n' "$*" >&2; exit 1; }

triplet_for() {
    case "$1" in
        arm64)   echo aarch64-linux-gnu ;;
        riscv64) echo riscv64-linux-gnu ;;
        *) err "ไม่รู้จักสถาปัตย์: $1 (ใช้ arm64 หรือ riscv64)" ;;
    esac
}

download() { # <url> <dest>
    curl -fL --retry 3 -o "$2.part" "$1" && mv "$2.part" "$2"
}

ensure_tools() {
    mkdir -p "$CACHE"
    if [ ! -x "$CACHE/appimagetool/usr/bin/appimagetool" ]; then
        log "ดาวน์โหลด appimagetool (โฮสต์ x86_64) ..."
        download "$URL_APPIMAGETOOL" "$CACHE/appimagetool.AppImage"
        chmod +x "$CACHE/appimagetool.AppImage"
        rm -rf "$CACHE/.extract-tmp"
        mkdir -p "$CACHE/.extract-tmp"
        ( cd "$CACHE/.extract-tmp" && "$CACHE/appimagetool.AppImage" --appimage-extract >/dev/null )
        rm -rf "$CACHE/appimagetool"
        mv "$CACHE/.extract-tmp/squashfs-root" "$CACHE/appimagetool"
        rm -rf "$CACHE/.extract-tmp"
    fi
    if [ ! -f "$CACHE/runtime-aarch64" ]; then
        log "ดาวน์โหลด runtime-aarch64 ..."
        download "$URL_RT_AARCH64" "$CACHE/runtime-aarch64"
    fi
    if [ ! -f "$CACHE/runtime-riscv64" ]; then
        log "ดาวน์โหลด runtime-riscv64 (บิลด์ชุมชนจาก PR upstream #156) ..."
        download "$URL_RT_RISCV64" "$CACHE/runtime-riscv64"
    fi
    # ตรวจ integrity ของ runtime จากแหล่งชุมชนทุกครั้ง
    echo "$SHA256_RT_RISCV64  $CACHE/runtime-riscv64" | sha256sum -c - >/dev/null \
        || err "runtime-riscv64 ไม่ตรง SHA256 ที่บันทึกไว้ — ลบ $CACHE/runtime-riscv64 แล้วรันใหม่"
    chmod +x "$CACHE/runtime-aarch64" "$CACHE/runtime-riscv64" || true
}

# Qt SQLite driver ไม่ได้อยู่ใน closure ของ qt6-base-dev (เป็น Recommends แยกแพ็กเกจ)
ensure_sqlite_plugin() { # <arch> <sysroot> <triplet>
    local arch="$1" sysroot="$2" triplet="$3"
    local plug="$sysroot/usr/lib/$triplet/qt6/plugins/sqldrivers/libqsqlite.so"
    [ -f "$plug" ] && return 0
    log "ไม่มี Qt SQLite plugin ใน sysroot — ดาวน์โหลด libqt6sql6-sqlite:$arch ..."
    local tmp; tmp="$(mktemp -d)"
    if ( cd "$tmp" && apt-get download "libqt6sql6-sqlite:$arch" >/dev/null 2>&1 ); then
        dpkg-deb -x "$tmp"/*.deb "$sysroot/"
        fix_linker_scripts "$sysroot" "$triplet"
        [ -f "$plug" ] || warn "ยังไม่มี libqsqlite.so หลังแตกแพ็กเกจ — ฐานข้อมูลเพลงจะไม่ทำงานใน AppImage นี้"
    else
        warn "โหลด libqt6sql6-sqlite:$arch ไม่ได้ (ต้องมีดัชนี ports ของ $arch จาก ./cross/build.sh setup) — ไม่มีไดรเวอร์ SQLite ใน AppImage นี้"
    fi
    rm -rf "$tmp"
}

# แก้ absolute path ใน linker script ของ sysroot ให้ชี้เข้า sysroot (เลียนแบบ cross/build.sh)
fix_linker_scripts() {
    local sysroot="$1" triplet="$2" f
    for f in "$sysroot"/usr/lib/$triplet/*.so; do
        [ -f "$f" ] || continue
        grep -q "OUTPUT_FORMAT" "$f" 2>/dev/null || continue
        grep -qE "(^|[^A-Za-z0-9_/.-])/(usr/lib/$triplet|lib)/" "$f" || continue
        sed -i "s|(/lib/|($sysroot/lib/|g; s| /lib/| $sysroot/lib/|g; s|/usr/lib/$triplet/|$sysroot/usr/lib/$triplet/|g" "$f"
    done
}

needed_libs() { # <file> -> NEEDED sonames
    readelf -d "$1" 2>/dev/null | awk '/\(NEEDED\)/ {gsub(/[\[\]]/,"",$NF); print $NF}' || true
}

# คัดลอกไลบรารีตาม NEEDED แบบ BFS จาก sysroot ลง dest (ข้าม base glibc set)
stage_libs() { # <sysroot> <triplet> <destdir> <seed files...>
    local sysroot="$1" triplet="$2" dest="$3"; shift 3
    local base=" libc.so.6 libm.so.6 libdl.so.2 libpthread.so.0 librt.so.1 libgcc_s.so.1 ld-linux-aarch64.so.1 ld-linux-riscv64-lp64d.so.1 "
    local queue_file; queue_file="$(mktemp)"
    local seen_file; seen_file="$(mktemp)"
    printf '%s\n' "$@" > "$queue_file"
    local missing="" f need cand
    while [ -s "$queue_file" ]; do
        f="$(head -n1 "$queue_file")"; tail -n +2 "$queue_file" > "$queue_file.next"; mv "$queue_file.next" "$queue_file"
        for need in $(needed_libs "$f"); do
            case "$base" in *" $need "*) continue ;; esac
            grep -qxF "$need" "$seen_file" && continue
            echo "$need" >> "$seen_file"
            cand=""
            for d in "$sysroot/usr/lib/$triplet" "$sysroot/lib/$triplet" "$sysroot/usr/lib" "$sysroot/lib"; do
                [ -e "$d/$need" ] && { cand="$d/$need"; break; }
            done
            # บางไลบรารีอยู่โฟลเดอร์ย่อย (เช่น libproxy/libpxbackend-1.0.so)
            [ -n "$cand" ] || cand="$(find "$sysroot/usr/lib/$triplet" -maxdepth 2 -name "$need" 2>/dev/null | head -n1)"
            if [ -n "$cand" ]; then
                cp -L "$cand" "$dest/"
                echo "$dest/$need" >> "$queue_file"
            else
                missing="$missing $need"
            fi
        done
    done
    rm -f "$queue_file" "$seen_file"
    [ -n "$missing" ] && warn "หาไลบรารีใน sysroot ไม่พบ (อาจเปิดโปรแกรมไม่ติด):$missing"
    return 0
}

assemble() { # <arch>
    local arch="$1"
    local triplet; triplet="$(triplet_for "$arch")"
    local ai_arch="$arch"; [ "$arch" = arm64 ] && ai_arch=aarch64
    local sysroot="$BASE/sysroot-$arch"
    local bin="$BASE/$arch/LyricBox"
    [ -x "$bin" ] || err "ไม่พบไบนารี $bin — รัน ./cross/build.sh $arch ก่อน"
    [ -d "$sysroot" ] || err "ไม่พบ sysroot $sysroot — รัน ./cross/build.sh $arch ก่อน"

    ensure_sqlite_plugin "$arch" "$sysroot" "$triplet"

    local appdir="$BASE/$arch/AppDir"
    local out="$BASE/LyricBox-${VERSION}-${ai_arch}.AppImage"
    rm -rf "$appdir"
    mkdir -p "$appdir/usr/bin" "$appdir/usr/lib" "$appdir/usr/plugins"
    cp "$bin" "$appdir/usr/bin/LyricBox"

    # Qt plugins จาก sysroot (เฉพาะหมวดที่แอปใช้/จำเป็น)
    local srcplug="$sysroot/usr/lib/$triplet/qt6/plugins" cat
    for cat in platforms platformthemes imageformats sqldrivers iconengines tls \
               xcbglintegrations wayland-shell-integration wayland-decoration-client \
               platforminputcontexts generic egldeviceintegrations networkinformation printsupport; do
        [ -d "$srcplug/$cat" ] && cp -a "$srcplug/$cat" "$appdir/usr/plugins/"
    done

    # ไลบรารีตาม NEEDED ของตัวโปรแกรม + ปลั๊กอินทั้งหมด
    local seeds=("$appdir/usr/bin/LyricBox")
    local pf
    while IFS= read -r pf; do seeds+=("$pf"); done <<EOF
$(find "$appdir/usr/plugins" -name '*.so*' -type f 2>/dev/null)
EOF
    stage_libs "$sysroot" "$triplet" "$appdir/usr/lib" "${seeds[@]}"

    # strip ด้วย strip ข้ามสถาปัตย์ของเป้าหมายถ้ามี
    if command -v "$triplet-strip" >/dev/null 2>&1; then
        "$triplet-strip" --strip-unneeded "$appdir/usr/bin/LyricBox" "$appdir/usr/lib"/*.so* "$appdir/usr/plugins"/*/*.so* 2>/dev/null || true
    fi

    # ไอคอน + desktop entry + AppRun (เหมือน appimage/build.sh)
    [ -f "$REPO/Icons/App/icon.svg" ] && cp "$REPO/Icons/App/icon.svg" "$appdir/com.itcountrythai.LyricBox.svg"
    [ -f "$REPO/Icons/App/icon.png" ] && cp "$REPO/Icons/App/icon.png" "$appdir/com.itcountrythai.LyricBox.png"
    cat > "$appdir/com.itcountrythai.LyricBox.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=LyricBox
GenericName=Karaoke MIDI Player
Comment=Thai karaoke MIDI player (NCN/EMK/HNK) with a software synth
Exec=LyricBox
Icon=com.itcountrythai.LyricBox
Terminal=false
Categories=AudioVideo;Audio;Player;Music;
Keywords=karaoke;midi;ncn;emk;hnk;soundfont;thai;
StartupNotify=true
StartupWMClass=com.itcountrythai.LyricBox
EOF
    cat > "$appdir/AppRun" <<'EOF'
#!/bin/sh
SELF_DIR=$(dirname "$(readlink -f "$0")")
export LD_LIBRARY_PATH="$SELF_DIR/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export QT_PLUGIN_PATH="$SELF_DIR/usr/plugins${QT_PLUGIN_PATH:+:$QT_PLUGIN_PATH}"
exec "$SELF_DIR/usr/bin/LyricBox" "$@"
EOF
    chmod +x "$appdir/AppRun"

    local runtime="$CACHE/runtime-$ai_arch"
    log "แพ็ก AppImage ($ai_arch) ..."
    # PATH ต้องมี usr/bin ของ appimagetool เอง (มี desktop-file-validate/mksquashfs ติดมาด้วย เหมือน appimage/build.sh)
    if [ "$ai_arch" = riscv64 ]; then
        # appimagetool ทางการไม่รู้จัก arch riscv64: บอกว่าเป็น x86_64 ส่วน runtime ที่ฝังคือ riscv64 จริง
        PATH="$CACHE/appimagetool/usr/bin:$PATH" ARCH=x86_64 "$CACHE/appimagetool/usr/bin/appimagetool" \
            --runtime-file "$runtime" "$appdir" "$out" \
            || err "appimagetool ล้มเหลว ($arch)"
    else
        PATH="$CACHE/appimagetool/usr/bin:$PATH" "$CACHE/appimagetool/usr/bin/appimagetool" \
            --runtime-file "$runtime" "$appdir" "$out" \
            || err "appimagetool ล้มเหลว ($arch)"
    fi
    chmod +x "$out"
    log "เสร็จ: $out ($(du -h "$out" | cut -f1))"
}

ensure_tools
case "${1:-all}" in
    arm64)   assemble arm64 ;;
    riscv64) assemble riscv64 ;;
    all)     assemble arm64; assemble riscv64 ;;
    *) err "ใช้: $0 arm64|riscv64|all" ;;
esac
