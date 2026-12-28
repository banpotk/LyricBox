#!/usr/bin/env bash
#
# LyricBox — build a self-contained AppImage.
#
# ผลลัพธ์: LyricBox-<เวอร์ชัน>-x86_64.AppImage ที่ "ไม่ต้องมี libfuse2" ในเครื่องปลายทาง
# (ใช้ type2 runtime แบบ static ที่ฝัง FUSE ไว้ในตัว)
#
# สิ่งที่ทำ:
#   1. ดาวน์โหลด/แคชเครื่องมือ (appimagetool, linuxdeploy, plugin-qt, runtime)
#      ไว้ที่ ${LYRICBOX_APPIMAGE_CACHE:-~/.cache/lyricbox-appimage}
#   2. ติดตั้ง dependency ของเครื่อง (ผ่าน apt หรือ dnf) ถ้ายังไม่มี
#   3. "stage" ห้องสมุด fluidsynth/lilv/lv2 ที่ sandbox ไม่มี
#   4. คอมไพล์ใน Flatpak sandbox org.kde.Sdk 6.10 (มี Qt 6.10)
#   5. ประกอบ AppDir ด้วย linuxdeploy + Qt plugin, แก้ GLIBC/SDL2-compat
#      และเติม platform plugin ที่ขาด แล้วแพ็กด้วย appimagetool
#      --runtime-file (type2 runtime, static)
#
# วิธีใช้:
#   ./appimage/build.sh                 # บิลด์
#   ./appimage/build.sh --smoke-test    # บิลด์ + ลองเรียกใช้แบบ offscreen 12 วิ
#   ./appimage/build.sh --help          # สรุปคำสั่ง
#
# ตัวแปรแวดล้อมที่ปรับได้:
#   LYRICBOX_APPIMAGE_CACHE   ไดเรกทอรีแคชเครื่องมือ (ดีฟอลต์: ~/.cache/lyricbox-appimage)
#
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "$HERE/.." && pwd)"

BUILD_DIR="$REPO/build-appimage"
STAGE="$BUILD_DIR/stage"
APPDIR="$BUILD_DIR/AppDir"
OUT_DIR="$BUILD_DIR"

TOOL_CACHE="${LYRICBOX_APPIMAGE_CACHE:-${XDG_CACHE_HOME:-$HOME/.cache}/lyricbox-appimage}"
SANDBOX="org.kde.Sdk/x86_64/6.10"

URL_APPIMAGETOOL="https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-x86_64.AppImage"
URL_LINUXDEPLOY="https://github.com/linuxdeploy/linuxdeploy/releases/download/1-alpha-20251107-1/linuxdeploy-x86_64.AppImage"
URL_PLUGIN_QT="https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/1-alpha-20250213-1/linuxdeploy-plugin-qt-x86_64.AppImage"
URL_RUNTIME="https://github.com/AppImage/type2-runtime/releases/download/continuous/runtime-x86_64"

log()  { printf '==> %s\n' "$*"; }
warn() { printf 'WARNING: %s\n' "$*" >&2; }
err()  { printf 'ERROR: %s\n' "$*" >&2; exit 1; }

usage() {
    sed -n '3,24p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
    exit 0
}

SMOKE_TEST=0
for arg in "$@"; do
    case "$arg" in
        --help|-h)      usage ;;
        --smoke-test)   SMOKE_TEST=1 ;;
        *) err "ไม่รู้จักตัวเลือก: $arg (ดู --help)" ;;
    esac
done

# ---------------------------------------------------------------------------
# 0) เวอร์ชันจาก version.h (มี git tag อยู่ก็ใช้ tag แทน)
# ---------------------------------------------------------------------------
VERSION="$(sed -n 's/.*VER_FILEVERSION_STR[[:space:]]*"\([^"\\]*\).*/\1/p' "$REPO/version.h" 2>/dev/null | head -1)"
[ -n "$VERSION" ] || VERSION="$(cd "$REPO" && git describe --tags --always 2>/dev/null || date +%Y%m%d)"
OUT_APPIMAGE="$OUT_DIR/LyricBox-${VERSION}-x86_64.AppImage"

# ---------------------------------------------------------------------------
# 1) เครื่องมือ: ดาวน์โหลด + แต่ม่า (ไม่ต้องใช้ FUSE ตอนแตก)
# ---------------------------------------------------------------------------
download() { # <url> <dest>
    local url="$1" dest="$2"
    if command -v curl >/dev/null 2>&1; then
        curl -fL --retry 3 -o "$dest.part" "$url" || { rm -f "$dest.part"; return 1; }
    elif command -v wget >/dev/null 2>&1; then
        wget -q -O "$dest.part" "$url" || { rm -f "$dest.part"; return 1; }
    else
        err "ต้องติดตั้ง curl หรือ wget เพื่อดาวน์โหลดเครื่องมือ"
    fi
    mv "$dest.part" "$dest"
}

extract_appimage() { # <AppImage> <dest-dir>
    local ai="$1" dest="$2"
    rm -rf "$dest" "$TOOL_CACHE/.extract-tmp"
    mkdir -p "$TOOL_CACHE/.extract-tmp"
    ( cd "$TOOL_CACHE/.extract-tmp" && "$ai" --appimage-extract >/dev/null ) \
        || err "แตก $ai ไม่สำเร็จ"
    mv "$TOOL_CACHE/.extract-tmp/squashfs-root" "$dest"
    rm -rf "$TOOL_CACHE/.extract-tmp"
}

setup_tools() {
    mkdir -p "$TOOL_CACHE"

    if [ ! -x "$TOOL_CACHE/appimagetool/usr/bin/appimagetool" ]; then
        log "ดาวน์โหลด appimagetool ..."
        download "$URL_APPIMAGETOOL" "$TOOL_CACHE/appimagetool.AppImage"
        chmod +x "$TOOL_CACHE/appimagetool.AppImage"
        extract_appimage "$TOOL_CACHE/appimagetool.AppImage" "$TOOL_CACHE/appimagetool"
    fi

    if [ ! -x "$TOOL_CACHE/linuxdeploy/usr/bin/linuxdeploy" ]; then
        log "ดาวน์โหลด linuxdeploy ..."
        download "$URL_LINUXDEPLOY" "$TOOL_CACHE/linuxdeploy.AppImage"
        chmod +x "$TOOL_CACHE/linuxdeploy.AppImage"
        extract_appimage "$TOOL_CACHE/linuxdeploy.AppImage" "$TOOL_CACHE/linuxdeploy"
    fi

    # strip ที่มากับ linuxdeploy เป็น binutils 2.35 (ปี 2020) ไม่รู้จัก section .relr.dyn
    # ในไลบรารีรุ่นใหม่จากเครื่องโฮสต์ ทำให้ขั้นแพ็กด้วย linuxdeploy ล้มเหลว
    # แทนที่ด้วย wrapper ไปยัง strip ของระบบ (ใน sandbox คือ strip ของ KDE SDK ซึ่งใหม่พอ)
    if [ -x "$TOOL_CACHE/linuxdeploy/usr/bin/linuxdeploy" ]; then
        printf '#!/bin/sh\nexec /usr/bin/strip "$@"\n' > "$TOOL_CACHE/linuxdeploy/usr/bin/strip"
        chmod +x "$TOOL_CACHE/linuxdeploy/usr/bin/strip"
    fi

    if [ ! -x "$TOOL_CACHE/plugin-qt/usr/bin/linuxdeploy-plugin-qt" ]; then
        log "ดาวน์โหลด linuxdeploy-plugin-qt ..."
        download "$URL_PLUGIN_QT" "$TOOL_CACHE/plugin-qt.AppImage"
        chmod +x "$TOOL_CACHE/plugin-qt.AppImage"
        extract_appimage "$TOOL_CACHE/plugin-qt.AppImage" "$TOOL_CACHE/plugin-qt"
    fi

    if [ ! -x "$TOOL_CACHE/runtime-x86_64" ]; then
        log "ดาวน์โหลด type2 runtime (ตัวที่ช่วยให้ไม่ต้องมี libfuse2) ..."
        download "$URL_RUNTIME" "$TOOL_CACHE/runtime-x86_64"
        chmod +x "$TOOL_CACHE/runtime-x86_64"
    fi
}

# ---------------------------------------------------------------------------
# 2) ตรวจสอบ/ติดตั้ง dependency บนเครื่อง (เฉพาะส่วนที่ sandbox ไม่มี)
# ---------------------------------------------------------------------------
ensure_deps() {
    # ต้องมีตัวคอมไพล์ (cc/gcc) ด้วย: ใช้สร้าง stub libSDL2 ทดแทน sdl2-compat
    if pkg-config --exists fluidsynth lilv-0 alsa 2>/dev/null \
       && { command -v cc >/dev/null 2>&1 || command -v gcc >/dev/null 2>&1; }; then
        return 0
    fi

    log "ติดตั้ง dependency สำหรับบิลด์ (fluidsynth, lilv, lv2, alsa) ..."
    local SUDO=""
    [ "$(id -u)" -ne 0 ] && command -v sudo >/dev/null 2>&1 && SUDO="sudo"

    if command -v apt-get >/dev/null 2>&1; then
        $SUDO apt-get install -y \
            pkg-config gcc libfluidsynth-dev liblilv-dev lv2-dev \
            libasound2-dev libinstpatch-dev \
        || { $SUDO apt-get update && $SUDO apt-get install -y \
                pkg-config gcc libfluidsynth-dev liblilv-dev lv2-dev \
                libasound2-dev libinstpatch-dev; }
    elif command -v dnf >/dev/null 2>&1; then
        $SUDO dnf install -y \
            pkgconf-pkg-config gcc fluidsynth-devel lilv-devel lv2-devel \
            alsa-lib-devel libinstpatch-devel
    else
        err "ติดตั้ง dependency อัตโนมัติไม่ได้ (ไม่มี apt-get หรือ dnf)
  ติดตั้งเองแล้วรันใหม่: fluidsynth, lilv, lv2, alsa-lib (พัฒนา/เดฟ)"
    fi

    pkg-config --exists fluidsynth lilv-0 alsa 2>/dev/null \
        || err "ยังหาห้องสมุดไม่พอหลังติดตั้ง — รัน 'pkg-config --exists fluidsynth lilv-0 alsa' เพื่อตรวจ"
}

# ---------------------------------------------------------------------------
# 3) stage ห้องสมุด/เฮดเดอร์ ที่ใน sandbox ไม่มี ให้ sandbox ใช้ได้
#    (สูตรที่ผ่านการทดลองแล้ว: แคชเฉพาะ fluidsynth/lilv ล้วน ๆ
#     ห้าม stage libsndfile/FLAC/alsa — sandbox มีในตัวแล้ว)
# ---------------------------------------------------------------------------
stage_deps() {
    rm -rf "$STAGE"
    mkdir -p "$STAGE/usr/include" "$STAGE/usr/lib/pkgconfig"

    # ถ้ามี FluidSynth 2.6.4 ที่บิลด์ไว้ใน tool cache ให้ใช้ก่อนไลบรารีของโฮสต์ (2.3.4)
    if [ -f "$TOOL_CACHE/fluidsynth-2.6.4/lib/pkgconfig/fluidsynth.pc" ]; then
        export PKG_CONFIG_PATH="$TOOL_CACHE/fluidsynth-2.6.4/lib/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
        log "ใช้ FluidSynth จาก tool cache: $TOOL_CACHE/fluidsynth-2.6.4"
    fi

    # include/lib แยกตามแพ็กเกจ: prefix แยก (เช่น FluidSynth 2.6.4 ใน cache) ไม่มี
    # เฮดเดอร์/ไลบรารีของ lilv ฯลฯ ปนอยู่ — ห้ามสมมติว่าโฟลเดอร์เดียวกัน
    local inc lib lilvinc lv2inc ipinc
    inc="$(pkg-config --variable=includedir fluidsynth 2>/dev/null || true)"
    lib="$(pkg-config --variable=libdir fluidsynth 2>/dev/null || true)"
    [ -n "$inc" ] && [ -d "$inc" ] || inc=/usr/include
    [ -n "$lib" ] && [ -d "$lib" ] || { [ -d /usr/lib64 ] && lib=/usr/lib64 || lib=/usr/lib/x86_64-linux-gnu; }
    lilvinc="$(pkg-config --variable=includedir lilv-0 2>/dev/null || true)"; [ -d "$lilvinc/lilv-0" ] || lilvinc="$inc"
    lv2inc="$(pkg-config --variable=includedir lv2 2>/dev/null || true)"; [ -d "$lv2inc/lv2" ] || lv2inc="$inc"
    ipinc="$(pkg-config --variable=includedir libinstpatch-1.0 2>/dev/null || true)"; [ -d "$ipinc/libinstpatch-2" ] || ipinc="$inc"

    # เฮดเดอร์
    cp -a "$inc/fluidsynth" "$inc/fluidsynth.h" "$STAGE/usr/include/" 2>/dev/null \
        || warn "ไม่พบเฮดเดอร์ fluidsynth ใน $inc"
    cp -a "$lilvinc/lilv-0" "$STAGE/usr/include/" 2>/dev/null || true
    cp -a "$lv2inc/lv2" "$lv2inc/lv2.h" "$STAGE/usr/include/" 2>/dev/null || true
    cp -a "$ipinc/libinstpatch-2" "$STAGE/usr/include/" 2>/dev/null || true

    # ห้องสมุด (ตาม soname จริง; ลิงก์ .so สำหรับลิงเกอร์) — ค้นจาก libdir ของทุกแพ็กเกจ + ไดเรกทอรีระบบ
    local l d found
    local libdirs="$lib"
    for p in lilv-0 serd-0 sord-0 sratom-0 zix-0 libinstpatch-1.0; do
        d="$(pkg-config --variable=libdir "$p" 2>/dev/null || true)"
        [ -n "$d" ] && [ -d "$d" ] && libdirs="$libdirs $d"
    done
    libdirs="$libdirs /usr/lib/x86_64-linux-gnu /usr/lib64 /usr/lib"
    for l in libfluidsynth.so.3 liblilv-0.so.0 libinstpatch-1.0.so.2 \
             libserd-0.so.0 libsord-0.so.0 libsratom-0.so.0 libzix-0.so.0; do
        found=""
        for d in $libdirs; do
            [ -e "$d/$l" ] && { found="$d/$l"; break; }
        done
        if [ -n "$found" ]; then
            cp -L "$found" "$STAGE/usr/lib/"
        else
            warn "ไม่พบ $l ในไดเรกทอรีไลบรารีที่ค้น (ถ้าบิลด์พัง ให้ตรวจแพ็กเกจพัฒนา)"
        fi
    done
    ln -sf libfluidsynth.so.3 "$STAGE/usr/lib/libfluidsynth.so"
    ln -sf liblilv-0.so.0     "$STAGE/usr/lib/liblilv-0.so"

    # ไฟล์ .pc: เขียนใหม่ทั้งไฟล์ (prefix ชี้เข้า stage, ตัด private ทิ้ง)
    cat > "$STAGE/usr/lib/pkgconfig/fluidsynth.pc" <<EOF
prefix=$STAGE/usr
exec_prefix=\${prefix}
libdir=\${exec_prefix}/lib
includedir=\${prefix}/include

Name: FluidSynth
Description: Software SoundFont synth
Version: $(pkg-config --modversion fluidsynth 2>/dev/null || echo 2.3.4)
Libs: -L\${libdir} -lfluidsynth
Cflags: -I\${includedir}
EOF

    cat > "$STAGE/usr/lib/pkgconfig/lilv-0.pc" <<EOF
prefix=$STAGE/usr
includedir=\${prefix}/include
libdir=\${exec_prefix}/lib

Name: Lilv
Description: Library for hosting LV2 plugins
Version: 0.24.22
Requires: lv2 >=  1.18.2
Libs: -L\${libdir} -llilv-0
Cflags: -I\${includedir}/lilv-0
EOF

    cat > "$STAGE/usr/lib/pkgconfig/lv2.pc" <<EOF
prefix=$STAGE/usr
includedir=\${prefix}/include

lv2dir=/usr/lib/lv2
plugindir=/usr/lib/lv2

Name: LV2
Description: Plugin standard for audio systems
Version: 1.18.10
Cflags: -I\${includedir}
EOF

    cat > "$STAGE/usr/lib/pkgconfig/libinstpatch-1.0.pc" <<EOF
prefix=$STAGE/usr
exec_prefix=\${prefix}
libdir=\${exec_prefix}/lib
includedir=\${prefix}/include/libinstpatch-2

Name: libInstPatch
Description: MIDI instrument patch library
Version: 1.1.6
Requires: glib-2.0 gobject-2.0 gthread-2.0 sndfile
Libs: -L\${libdir} -linstpatch-1.0
Cflags: -I\${includedir}
EOF

    cat > "$STAGE/usr/lib/pkgconfig/serd-0.pc" <<EOF
prefix=$STAGE/usr
includedir=\${prefix}/include
libdir=\${exec_prefix}/lib

Name: Serd
Description: Lightweight C library for working with RDF data
Version: 0.32.2
Libs: -L\${libdir} -lserd-0
Cflags: -I\${includedir}/serd-0
EOF

    cat > "$STAGE/usr/lib/pkgconfig/sord-0.pc" <<EOF
prefix=$STAGE/usr
includedir=\${prefix}/include
libdir=\${exec_prefix}/lib

Name: Sord
Description: Lightweight C library for storing RDF in memory
Version: 0.16.16
Requires: serd-0 >=  0.30.10
Libs: -L\${libdir} -lsord-0
Cflags: -I\${includedir}/sord-0
EOF

    cat > "$STAGE/usr/lib/pkgconfig/sratom-0.pc" <<EOF
prefix=$STAGE/usr
includedir=\${prefix}/include
libdir=\${exec_prefix}/lib

Name: Sratom
Description: Small library for serializing LV2 atoms
Version: 0.6.16
Requires: serd-0 >=  0.30.10, sord-0 >=  0.16.16, lv2 >=  1.18.4
Libs: -L\${libdir} -lsratom-0
Cflags: -I\${includedir}/sratom-0
EOF

    cat > "$STAGE/usr/lib/pkgconfig/zix-0.pc" <<EOF
prefix=$STAGE/usr
includedir=\${prefix}/include
libdir=\${exec_prefix}/lib

Name: Zix
Description: Lightweight C library of portability wrappers and data structures
Version: 0.4.2
Libs: -L\${libdir} -lzix-0
Cflags: -I\${includedir}/zix-0
EOF
}

# ---------------------------------------------------------------------------
# 4) คอมไพล์ใน sandbox
# ---------------------------------------------------------------------------
build_app() {
    command -v flatpak >/dev/null 2>&1 || err "ไม่พบ flatpak (จำเป็นสำหรับบิลด์ใน sandbox)"
    if ! flatpak info "$SANDBOX" >/dev/null 2>&1; then
        log "ติดตั้ง $SANDBOX ..."
        flatpak remote-add --user --if-not-exists flathub \
            https://flathub.org/repo/flathub.flatpakrepo
        flatpak install -y --user "$SANDBOX" \
            || err "ติดตั้ง $SANDBOX ไม่สำเร็จ — ลอง: flatpak install -y --user $SANDBOX"
    fi

    mkdir -p "$BUILD_DIR/build"
    rm -f "$BUILD_DIR/build/Makefile" "$BUILD_DIR/build/.qmake.stash"
    local JOBS; JOBS="$(nproc 2>/dev/null || echo 4)"

    log "คอมไพล์ใน $SANDBOX (ด้วย -j$JOBS) ..."
    flatpak run --command=bash \
        --filesystem="$REPO":rw \
        --filesystem="$TOOL_CACHE":ro \
        --filesystem="$STAGE":ro \
        --env="PKG_CONFIG_PATH=$STAGE/usr/lib/pkgconfig" \
        --env="LD_LIBRARY_PATH=$STAGE/usr/lib" \
        "$SANDBOX" -c "
            set -e
            cd '$BUILD_DIR/build'
            qmake6 '$REPO/LyricBox.pro'
            make -j$JOBS
        " || err "คอมไพล์ไม่สำเร็จ"

    [ -x "$BUILD_DIR/build/LyricBox" ] || err "ไม่พบไฟล์บิลด์ $BUILD_DIR/build/LyricBox"
}

# ---------------------------------------------------------------------------
# 4b) แก้ไลบรารีในแพ็กเกจที่บังคับ GLIBC ใหม่กว่าเครื่องที่บิลด์
#     (เช่น libtinfow จาก sandbox ขอ GLIBC_2.42 แต่เครื่องนี้ 2.39)
#     วิธีแก้: แทนที่ด้วยสำเนาชื่อเดียวกันจากเครื่องนี้ หรือถ้าไม่มี
#     ให้แทนที่ "ตัวที่มันถูกต้องการ" แล้วลบมันทิ้ง แล้วเติม dependency
#     ที่ขาดจากเครื่องนี้ให้ครบ
# ---------------------------------------------------------------------------
find_host_lib() { # <soname> -> echo path (หรือว่างถ้าไม่มี)
    local soname="$1" d
    # multiarch (Ubuntu/Debian) ก่อน แล้วค่อย lib64/lib (Fedora ฯลฯ)
    for d in /usr/lib/x86_64-linux-gnu /lib/x86_64-linux-gnu \
             /usr/lib64 /lib64 /usr/lib /lib; do
        if [ -e "$d/$soname" ]; then readlink -f "$d/$soname"; return 0; fi
    done
    return 1
}

needed_libs() { # <file> -> รายชื่อ NEEDED soname
    # || true จำเป็น: บางไฟล์ไม่ใช่ ELF/ไม่มีข้อมูล → readelf ล้มเหลว →
    # ถ้าไม่กัน จะโดน pipefail + set -e ตัดสคริปต์ทิ้งเงียบๆ
    readelf -d "$1" 2>/dev/null | awk '/\(NEEDED\)/ {gsub(/[\[\]]/,"",$NF); print $NF}' || true
}

max_glibc() { # <file> -> เวอร์ชัน GLIBC สูงสุดที่ไฟล์นี้ขอ (ว่างถ้าไม่มีข้อมูล)
    # || true จำเป็น: .so บางตัว (เช่น libicudata) ไม่มีข้อมูลเวอร์ชัน
    # GLIBC → grep ออก 1 → โดน pipefail+set -e ตัดสคริปต์ทิ้ง
    readelf -V "$1" 2>/dev/null | grep -o 'GLIBC_[0-9.]*' | sed 's/GLIBC_//' | sort -V | tail -1 || true
}

glibc_gt() { # <a> <b> -> จริงถ้า a ใหม่กว่า b
    [ "$1" != "$2" ] && [ "$(printf '%s\n%s\n' "$1" "$2" | sort -V | tail -1)" = "$1" ]
}

list_bundle_libs() { find "$APPDIR/usr" -type f -name '*.so*' 2>/dev/null; }

fix_glibc_deps() {
    local libdir="$APPDIR/usr/lib"
    GLIBC_BASE="$(ldd --version 2>/dev/null | head -1 | awk '{print $NF}' | tr -cd '0-9.' || true)"
    [ -n "$GLIBC_BASE" ] || GLIBC_BASE="2.39"

    # เตือนถ้าตัวโปรแกรมหลักเองขอ GLIBC เกินเกณฑ์ (แทนไม่ได้ — ต้องบิลด์บนเครื่องเก่ากว่า)
    local binmax
    binmax="$(max_glibc "$libdir/../bin/LyricBox" 2>/dev/null || true)"
    if [ -n "$binmax" ] && glibc_gt "$binmax" "$GLIBC_BASE"; then
        warn "ตัวโปรแกรม LyricBox เองขอ GLIBC_$binmax > $GLIBC_BASE — อาจรันบนเครื่อง glibc เก่าไม่ได้"
    fi

    # เก็บไฟล์ .so ที่ขอ GLIBC เกินเกณฑ์
    # (ใช้ temp file แทน process substitution < <(...) — บางสภาพแวดล้อม
    #  เช่น distrobox ที่ /proc เพี้ยน จะเปิด /dev/fd/<n> ไม่ได้)
    local files=() f base maxv _list
    _list="$(mktemp)"
    list_bundle_libs > "$_list"
    while IFS= read -r f; do
        maxv="$(max_glibc "$f")"
        [ -n "$maxv" ] || continue
        if glibc_gt "$maxv" "$GLIBC_BASE"; then
            files+=("$f")
        fi
    done < "$_list"
    rm -f "$_list"
    [ ${#files[@]} -eq 0 ] && return 0

    warn "พบไลบรารีที่ขอ GLIBC > $GLIBC_BASE: $(for f in "${files[@]}"; do basename "$f"; done | tr '\n' ' ')- จะแทนที่ด้วยเวอร์ชันจากเครื่องนี้"

    local replaced=() cand dcand dep changed
    for f in "${files[@]}"; do
        base="$(basename "$f")"
        cand="$(find_host_lib "$base" || true)"
        if [ -n "$cand" ]; then
            rm -f "$f"; cp -L "$cand" "$f"
            log "  แทนที่: $base"
            replaced+=("$f")
            continue
        fi
        # ไม่มีชื่อเดียวกันในเครื่อง: ลองแทนที่ตัวที่มันถูกต้องการ (เช่น
        # libtinfow <- libncursesw <- libreadline; แทน ncursesw ด้วยสำเนา
        # ของเครื่องที่ขอ libtinfo แทน tinfow ได้)
        changed=0
        local _list2
        _list2="$(mktemp)"
        list_bundle_libs > "$_list2"
        while IFS= read -r dep; do
            [ "$dep" = "$f" ] && continue
            if needed_libs "$dep" | grep -qxF "$base"; then
                dcand="$(find_host_lib "$(basename "$dep")" || true)"
                if [ -n "$dcand" ]; then
                    rm -f "$dep"; cp -L "$dcand" "$dep"
                    log "  แทนที่ผ่านตัวถูกต้องการ: $(basename "$dep")"
                    replaced+=("$dep"); changed=1
                fi
            fi
        done < "$_list2"
        rm -f "$_list2"
        rm -f "$f"
        if [ "$changed" -eq 1 ]; then
            log "  ลบ: $base (ตัวแทนที่ขอ GLIBC เก่ากว่าเข้ามาแล้ว)"
        else
            warn "  ลบ: $base (ไม่มีในเครื่องและไม่มีตัวถูกต้องการที่แทนได้ — ถ้าจริง ๆ ต้องใช้ จะเจอตอนรัน)"
        fi
    done

    # เติม dependency ที่ขาด (BFS จากไลบรารีที่แทน/เพิ่ม)
    local queue=() q f2 need cand2
    [ ${#replaced[@]} -gt 0 ] && queue=("${replaced[@]}")
    while [ ${#queue[@]} -gt 0 ]; do
        f2="${queue[0]}"; queue=("${queue[@]:1}")
        [ -f "$f2" ] || continue
        local _needlist
        _needlist="$(mktemp)"
        needed_libs "$f2" > "$_needlist"
        while IFS= read -r need; do
            [ -n "$need" ] || continue
            case "$need" in
                libc.so.6|libm.so.6|libdl.so.2|libpthread.so.0|librt.so.1|libgcc_s.so.1|ld-linux-x86-64.so.2) continue ;;
            esac
            if [ ! -e "$libdir/$need" ]; then
                cand2="$(find_host_lib "$need" || true)"
                if [ -n "$cand2" ]; then
                    cp -L "$cand2" "$libdir/$need"
                    log "  เพิ่ม dependency: $need (สำหรับ $(basename "$f2"))"
                    queue+=("$libdir/$need")
                else
                    warn "  เติม dependency $need (สำหรับ $(basename "$f2")) ไม่ได้ — ไม่มีในเครื่องนี้"
                fi
            fi
        done < "$_needlist"
        rm -f "$_needlist"
    done
}

# ---------------------------------------------------------------------------
# 4c) แก้ libSDL2 แบบ sdl2-compat ที่ linuxdeploy ดึงมาจาก sandbox
#     sdl2-compat ไม่ใช่ SDL2 จริง: มันเป็น shim ที่ต้อง dlopen libSDL3.so.0
#     ตอนรัน ถ้าหา SDL3 ไม่เจอจะพิมพ์ "Failed loading SDL3 library." แล้ว
#     abort ทันทีที่เปิดโปรแกรม (fluidsynth มี BIND_NOW เลยโหลดตั้งแต่แรก)
#     แต่ LyricBox ไม่ได้ใช้ไดรเวอร์ "sdl2" ของ fluidsynth เลย
#     (ใช้ pulseaudio/pipewire/alsa เท่านั้น ดู FluidSynthEngine.cpp)
#     fluidsynth อ้างฟังก์ชัน SDL แค่ไม่กี่ตัวเพื่อไดรเวอร์ sdl2 เท่านั้น
#     วิธีแก้: สร้าง stub libSDL2-2.0.so.0 ที่มีเฉพาะฟังก์ชันที่ถูกอ้างถึง
#     (คืนค่า 0 = "ไม่มีอุปกรณ์/ไม่ได้ init" ตามแบบ SDL2 จริง) มาแทนที่
#     ถ้าไดรเวอร์ sdl2 ไม่ถูกเลือกใช้ stub นี้จะไม่ถูกเรียกเลย
# ---------------------------------------------------------------------------
fix_sdl2_compat() {
    local lib="$APPDIR/usr/lib/libSDL2-2.0.so.0"
    [ -f "$lib" ] || return 0
    # ไม่ใช่ compat (เป็น SDL2 จริง) ก็ปล่อยไว้ตามเดิม
    if ! grep -a -q 'sdl2-compat' "$lib" && ! grep -a -q 'libSDL3\.so\.0' "$lib"; then
        return 0
    fi

    log "พบ libSDL2 แบบ sdl2-compat (ต้องพึ่ง libSDL3 ที่ไม่มีในแพ็กเกจ) — จะแทนด้วย stub"

    # รวบรวมฟังก์ชัน SDL_* ที่ไลบรารีในแพ็กเกจอ้างถึงจริง (UND dynamic symbol)
    local syms="" f s _slist
    _slist="$(mktemp)"
    list_bundle_libs > "$_slist"
    while IFS= read -r f; do
        for s in $(readelf --dyn-syms -W "$f" 2>/dev/null \
                   | awk '$7 == "UND" && $8 ~ /^SDL_/ { sub(/@.*/, "", $8); print $8 }' \
                   | sort -u || true); do
            syms="$syms $s"
        done
    done < "$_slist"
    rm -f "$_slist"
    if [ -n "$syms" ]; then
        syms="$(printf '%s\n' $syms | sort -u | tr '\n' ' ')"
    fi
    log "  ฟังก์ชัน SDL ที่ต้องมีใน stub: ${syms:-ไม่มี}"

    local tmp compiler
    tmp="$(mktemp -d)"
    cat > "$tmp/sdl2stub.c" <<'EOF'
/* stub libSDL2: ฟังก์ชันคืน 0/ค่าว่าง = ไม่มีอุปกรณ์ (พฤติกรรม SDL2 จริง
   ตอนยังไม่ init) — LyricBox ไม่เคยเลือกใช้ไดรเวอร์ sdl2 ของ fluidsynth */
EOF
    for s in $syms; do
        case "$s" in
            SDL_WasInit)              echo 'unsigned int SDL_WasInit(unsigned int flags) { (void)flags; return 0; }' >> "$tmp/sdl2stub.c" ;;
            SDL_GetNumAudioDevices)   echo 'int SDL_GetNumAudioDevices(int iscapture) { (void)iscapture; return 0; }' >> "$tmp/sdl2stub.c" ;;
            SDL_GetAudioDeviceName)   echo 'const char *SDL_GetAudioDeviceName(int index, int iscapture) { (void)index; (void)iscapture; return 0; }' >> "$tmp/sdl2stub.c" ;;
            SDL_OpenAudioDevice)      echo 'unsigned int SDL_OpenAudioDevice(const char *device, int iscapture, const void *desired, void *obtained) { (void)device; (void)iscapture; (void)desired; (void)obtained; return 0; }' >> "$tmp/sdl2stub.c" ;;
            SDL_PauseAudioDevice)     echo 'void SDL_PauseAudioDevice(unsigned int dev, int pause_on) { (void)dev; (void)pause_on; }' >> "$tmp/sdl2stub.c" ;;
            SDL_CloseAudioDevice)     echo 'void SDL_CloseAudioDevice(unsigned int dev) { (void)dev; }' >> "$tmp/sdl2stub.c" ;;
            *) warn "  ไม่รู้จัก signature ของ $s — สร้างแบบคืนค่า 0 อย่างเดียว"
               echo "long $s(void) { return 0; }" >> "$tmp/sdl2stub.c" ;;
        esac
    done

    compiler="$(command -v cc || command -v gcc || true)"
    if [ -n "$compiler" ]; then
        "$compiler" -shared -fPIC -Wl,-soname,libSDL2-2.0.so.0 \
            -o "$tmp/libSDL2-2.0.so.0" "$tmp/sdl2stub.c" \
            || { rm -rf "$tmp"; err "คอมไพล์ stub libSDL2 ไม่สำเร็จ"; }
        # ตรวจว่า stub มีครบทุกฟังก์ชันที่ต้องใช้ก่อนแทนที่
        local missing=""
        for s in $syms; do
            readelf --dyn-syms -W "$tmp/libSDL2-2.0.so.0" 2>/dev/null \
                | awk -v sym="$s" '$8 == sym { found=1 } END { exit(found ? 0 : 1) }' \
                || missing="$missing $s"
        done
        [ -z "$missing" ] || { rm -rf "$tmp"; err "stub libSDL2 ขาดฟังก์ชัน: $missing"; }
        rm -f "$lib"; cp "$tmp/libSDL2-2.0.so.0" "$lib"
        log "  แทนที่ libSDL2-2.0.so.0 ด้วย stub แล้ว"
    else
        # ไม่มีตัวคอมไพล์: ลองใช้ SDL2 จริงจากเครื่องนี้ (ถ้าไม่ใช่ compat เหมือนกัน)
        local cand
        cand="$(find_host_lib libSDL2-2.0.so.0 || true)"
        if [ -n "$cand" ] && ! grep -a -q 'sdl2-compat' "$cand"; then
            rm -f "$lib"; cp -L "$cand" "$lib"
            warn "  ไม่มี cc/gcc — แทน libSDL2 ด้วยสำเนาจริงจากเครื่องนี้แทน: $cand"
        else
            rm -rf "$tmp"
            err "ต้องมีตัวคอมไพล์ (cc/gcc) เพื่อสร้าง stub libSDL2 — ติดตั้ง gcc แล้วรันใหม่"
        fi
    fi
    rm -rf "$tmp"
}

# ---------------------------------------------------------------------------
# 4d) เติม Qt platform/decoration plugin ที่ linuxdeploy-plugin-qt ไม่ได้ดึงมา
#     (ปกติได้มาแค่ libqxcb.so) — libqoffscreen.so จำเป็นสำหรับรันแบบ
#     headless/สโมกเทสต์, libqwayland.so สำหรับเดสก์ท็อป Wayland ล้วน,
#     wayland-shell-integration เพื่อให้หน้าต่าง Wayland เปิดสำเร็จ และ
#     wayland-decoration-client (libadwaita/libbradient) เพื่อวาดขอบหน้าต่าง
#     (title bar) ให้บน Wayland — ไม่มีปลั๊กอินกลุ่มนี้ Qt จะพิมพ์
#     "No decoration plugins available. Running with no decorations."
#     แล้วหน้าต่างจะไม่มีปุ่มปิด/ย่อ/ขยายเลย
# ---------------------------------------------------------------------------
copy_qt_plugins() {
    local dest="$APPDIR/usr/plugins/platforms"
    mkdir -p "$dest"
    flatpak run --command=bash \
        --filesystem="$REPO":rw \
        "$SANDBOX" -c "
            for p in libqoffscreen.so libqwayland.so; do
                for d in /usr/lib/plugins/platforms \
                         /usr/lib/qt6/plugins/platforms \
                         /usr/lib64/plugins/platforms \
                         /usr/lib/x86_64-linux-gnu/qt6/plugins/platforms; do
                    if [ -f \"\$d/\$p\" ]; then
                        cp \"\$d/\$p\" '$dest/' && echo \"เติม \$p จาก \$d\"
                        break
                    fi
                done
            done
        " || warn "เติม Qt platform plugin ไม่สำเร็จ (offscreen/wayland อาจหายไป)"
    [ -f "$dest/libqoffscreen.so" ] \
        || warn "ไม่พบ libqoffscreen.so ใน sandbox — สโมกเทสต์แบบ offscreen อาจไม่ผ่าน"
    [ -f "$dest/libqwayland.so" ] \
        || warn "ไม่พบ libqwayland.so ใน sandbox — บน Wayland ล้วนอาจต้องพึ่ง XWayland"

    # platformtheme แบบ xdgdesktopportal: ทำให้ QFileDialog ใช้ไดอะล็อกเปิดไฟล์/
    # เลือกโฟลเดอร์ของระบบผู้ใช้ (GNOME/KDE ผ่าน xdg-desktop-portal) แทนของ Qt เอง
    # (main.cpp ตั้ง QT_QPA_PLATFORMTHEME=xdgdesktopportal ให้เมื่อมี D-Bus session)
    local tdest="$APPDIR/usr/plugins/platformthemes"
    if [ ! -f "$tdest/libqxdgdesktopportal.so" ]; then
        mkdir -p "$tdest"
        flatpak run --command=bash \
            --filesystem="$REPO":rw \
            "$SANDBOX" -c "
                for d in /usr/lib/plugins/platformthemes \
                         /usr/lib/qt6/plugins/platformthemes \
                         /usr/lib64/plugins/platformthemes \
                         /usr/lib/x86_64-linux-gnu/qt6/plugins/platformthemes; do
                    if [ -f \"\$d/libqxdgdesktopportal.so\" ]; then
                        cp \"\$d/libqxdgdesktopportal.so\" '$tdest/' && echo \"เติม libqxdgdesktopportal.so จาก \$d\"
                        break
                    fi
                done
            " || warn "เติม libqxdgdesktopportal.so ไม่สำเร็จ (ไดอะล็อกไฟล์จะใช้ของ Qt เอง)"
    fi
    [ -f "$tdest/libqxdgdesktopportal.so" ] \
        || warn "ไม่พบ libqxdgdesktopportal.so — ไดอะล็อกเปิดไฟล์/โฟลเดอร์จะไม่เป็นของระบบผู้ใช้"

    # shell-integration ของ Wayland (xdg-shell ฯลฯ): ไม่มีตัวนี้ Qt จะโหลด
    # แพลตฟอร์ม wayland ไม่สำเร็จแล้วตกไปใช้ xcb/XWayland แทน
    local sdest="$APPDIR/usr/plugins/wayland-shell-integration"
    mkdir -p "$sdest"
    flatpak run --command=bash \
        --filesystem="$REPO":rw \
        "$SANDBOX" -c "
            for d in /usr/lib/plugins/wayland-shell-integration \
                     /usr/lib/qt6/plugins/wayland-shell-integration \
                     /usr/lib64/plugins/wayland-shell-integration \
                     /usr/lib/x86_64-linux-gnu/qt6/plugins/wayland-shell-integration; do
                if [ -d \"\$d\" ]; then
                    cp \"\$d\"/*.so '$sdest/' 2>/dev/null && echo \"เติม wayland-shell-integration จาก \$d\"
                    break
                fi
            done
            # ไลบรารีที่ libwl-shell-plugin.so ต้องใช้ (linuxdeploy ไม่รู้จักเพราะไม่เคยเห็นตัวปลั๊กอิน)
            for d in /usr/lib/x86_64-linux-gnu /usr/lib64 /usr/lib; do
                if [ -e \"\$d/libQt6WlShellIntegration.so.6\" ]; then
                    cp -L \"\$d/libQt6WlShellIntegration.so.6\" '$APPDIR/usr/lib/'
                    break
                fi
            done
        " || warn "เติม wayland-shell-integration ไม่สำเร็จ (Wayland อาจตกไปใช้ XWayland)"

    # decoration-client ของ Wayland (libadwaita/libbradient): ตัวที่วาดขอบหน้าต่าง
    local ddest="$APPDIR/usr/plugins/wayland-decoration-client"
    mkdir -p "$ddest"
    flatpak run --command=bash \
        --filesystem="$REPO":rw \
        "$SANDBOX" -c "
            for d in /usr/lib/plugins/wayland-decoration-client \
                     /usr/lib/qt6/plugins/wayland-decoration-client \
                     /usr/lib64/plugins/wayland-decoration-client \
                     /usr/lib/x86_64-linux-gnu/qt6/plugins/wayland-decoration-client; do
                if [ -d \"\$d\" ]; then
                    cp \"\$d\"/*.so '$ddest/' 2>/dev/null && echo \"เติม wayland-decoration-client จาก \$d\"
                    break
                fi
            done
        " || warn "เติม wayland-decoration-client ไม่สำเร็จ (หน้าต่าง Wayland อาจไม่มีขอบหน้าต่าง)"
    if [ -z "$(ls "$ddest"/*.so 2>/dev/null || true)" ]; then
        warn "ไม่พบปลั๊กอิน wayland-decoration-client ใน sandbox — หน้าต่างบน Wayland จะไม่มี title bar"
    fi
}

# ---------------------------------------------------------------------------
# 5) ประกอบ AppDir + แพ็กเป็น AppImage
# ---------------------------------------------------------------------------
assemble_and_package() {
    rm -rf "$APPDIR"
    mkdir -p "$APPDIR/usr/bin"
    cp "$BUILD_DIR/build/LyricBox" "$APPDIR/usr/bin/LyricBox"

    # linuxdeploy (ใน sandbox) ดึงไลบรารี + ปลั๊กอิน Qt มาไว้ใน AppDir
    log "รวมไลบรารี/ปลั๊กอิน Qt ด้วย linuxdeploy ..."
    flatpak run --command=bash \
        --filesystem="$REPO":rw \
        --filesystem="$TOOL_CACHE":ro \
        --filesystem="$STAGE":ro \
        --env="LD_LIBRARY_PATH=$STAGE/usr/lib" \
        "$SANDBOX" -c "
            set -e
            export PATH='$TOOL_CACHE/linuxdeploy/usr/bin:$TOOL_CACHE/plugin-qt/usr/bin:'\"\$PATH\"
            linuxdeploy --appdir '$APPDIR' \
                --executable '$APPDIR/usr/bin/LyricBox' \
                --plugin qt
        " || err "linuxdeploy ล้มเหลว"

    # เติม Qt plugin ที่ linuxdeploy ข้ามไป (platform/shell-integration/decoration)
    copy_qt_plugins

    # แทนไลบรารีที่ขอ GLIBC ใหม่กว่าเครื่องนี้ (เช่น tinfow ของ sandbox)
    fix_glibc_deps

    # แทน libSDL2 แบบ sdl2-compat ด้วย stub (ไม่งั้นเปิดโปรแกรมแล้ว abort)
    fix_sdl2_compat

    # ไอคอน + desktop entry + AppRun
    # เก็บทั้ง SVG (คมตอนขยาย) และ PNG (appimagetool ต้องใช้ PNG ที่ชื่อตรงกับ
    # Icon= ใน .desktop เพื่อสร้าง .DirIcon ไม่งั้นมันเตือน/อาจปฏิเสธในอนาคต)
    # ชื่อไฟล์ .desktop/ไอคอนใช้แบบ reverse-DNS ให้ตรงกับ app_id ที่โปรแกรมตั้ง
    # (com.itcountrythai.LyricBox) ไม่งั้น GNOME หาไอคอน/ชื่อแอปจากหน้าต่างไม่เจอ
    if [ -f "$REPO/Icons/App/icon.svg" ]; then
        cp "$REPO/Icons/App/icon.svg" "$APPDIR/com.itcountrythai.LyricBox.svg"
    fi
    if [ -f "$REPO/Icons/App/icon.png" ]; then
        cp "$REPO/Icons/App/icon.png" "$APPDIR/com.itcountrythai.LyricBox.png"
    fi

    cat > "$APPDIR/com.itcountrythai.LyricBox.desktop" <<EOF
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

    cat > "$APPDIR/AppRun" <<'EOF'
#!/bin/sh
SELF_DIR=$(dirname "$(readlink -f "$0")")
export LD_LIBRARY_PATH="$SELF_DIR/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export QT_PLUGIN_PATH="$SELF_DIR/usr/plugins${QT_PLUGIN_PATH:+:$QT_PLUGIN_PATH}"
exec "$SELF_DIR/usr/bin/LyricBox" "$@"
EOF
    chmod +x "$APPDIR/AppRun"

    # แพ็กด้วย type2 runtime (static) => ไม่ต้องมี libfuse2 บนเครื่องปลายทาง
    log "แพ็กเป็น AppImage ..."
    PATH="$TOOL_CACHE/appimagetool/usr/bin:$PATH" \
        "$TOOL_CACHE/appimagetool/usr/bin/appimagetool" \
        --runtime-file "$TOOL_CACHE/runtime-x86_64" \
        "$APPDIR" "$OUT_APPIMAGE" || err "appimagetool ล้มเหลว"

    chmod +x "$OUT_APPIMAGE"
    log "เสร็จ: $OUT_APPIMAGE ($(du -h "$OUT_APPIMAGE" | cut -f1))"
    echo
    echo "เรียกใช้:  $OUT_APPIMAGE"
    echo "(ไม่ต้องติดตั้ง libfuse2 — runtime แบบ static ฝังไว้ในไฟล์แล้ว)"
}

smoke_test() {
    log "สโมกเทสต์: เรียกใช้แบบ offscreen 12 วินาที ..."
    local cfg="$HOME/.LyricBox/Config" bak rc=0 out
    bak="$(mktemp -d)"
    out="$(mktemp)"
    [ -d "$cfg" ] && cp -a "$cfg/." "$bak/" 2>/dev/null || true
    QT_QPA_PLATFORM=offscreen timeout 12 "$OUT_APPIMAGE" >"$out" 2>&1 || rc=$?
    if [ -d "$bak" ]; then
        rm -rf "$cfg" && mkdir -p "$cfg" && cp -a "$bak/." "$cfg/" 2>/dev/null || true
        rm -rf "$bak"
    fi
    # 124 = timeout ตัดทั้งที่แอปยังรันอยู่ = ผ่าน; อื่นๆ = แอปล้มเหลว
    if [ "$rc" -eq 124 ]; then
        rm -f "$out"
        log "สโมกเทสต์ผ่าน (แอปยังรันอยู่จนถูกหยุดด้วย timeout)"
    else
        # แสดงผลลัพธ์ตอนพังให้เห็นสาเหตุ แทนที่จะกลืนทิ้ง
        warn "เอาต์พุตของแอปตอนสโมกเทสต์:"
        sed -n '1,40p' "$out" >&2 || true
        rm -f "$out"
        err "สโมกเทสต์ล้มเหลว: แอปออกด้วยรหัส $rc (ควรเป็น 124 = ยังรันอยู่)"
    fi
}

# ---------------------------------------------------------------------------
setup_tools
ensure_deps
stage_deps
build_app
assemble_and_package
[ "$SMOKE_TEST" -eq 1 ] && smoke_test
