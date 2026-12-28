#!/usr/bin/env bash
#
# LyricBox — สภาพแวดล้อม cross-build สำหรับ ARM64 และ RISC-V 64 บนเครื่อง x86_64
#
# หลักการ (ไม่ต้องใช้ qemu/binfmt เลย):
#   1. โหลดแพ็กเกจ .deb ของสถาปัตย์เป้าหมายจาก Ubuntu ports (noble) ด้วย apt
#      โหมด download-only แล้วแตกไฟล์ลง sysroot แยกต่อสถาปัตย์ใน build-cross/
#   2. รัน qmake6 ของโฮสต์ด้วย qt.conf ที่ชี้ Prefix ไป sysroot ของเป้าหมาย
#      ส่วน moc/uic/rcc เป็นของสถาปัตย์เป้าหมาย รันผ่าน qemu ทีละคำสั่งด้วย
#      wrapper script (โค้ดที่สร้างต้องตรงเวอร์ชัน Qt ของ sysroot)
#   3. คอมไพล์ด้วย g++ แบบ cross ของ Ubuntu (aarch64-linux-gnu-g++ / riscv64-linux-gnu-g++)
#      โดยให้ไดเรกทอรี lib ของ sysroot อยู่หน้าใน -L path และแก้ absolute path ใน
#      linker script ของ sysroot (เช่น libc.so) ให้ชี้เข้า sysroot
#      (sysroot ใช้ glibc ใหม่กว่าของ cross toolchain บนโฮสต์ ถ้าให้ toolchain มาก่อน
#       จะเจอ undefined reference ถึงสัญลักษณ์ GLIBC_ ใหม่กว่า)
#   สำหรับ riscv64 ที่ไม่มี mkspecs spec ให้ สร้าง spec จาก linux-aarch64-gnu-g++
#   ของ sysroot โดยเปลี่ยนชื่อคอมไพเลอร์เป็น riscv64-*
#
# วิธีนี้ใช้แทนการ chroot+qemu เดิม เพราะใน distrobox/container ลงทะเบียน
# binfmt_misc ไม่ได้ และ proot พังกับ /proc symlink loop ของ container
#
# วิธีใช้:
#   ./cross/build.sh arm64        # เตรียม sysroot + บิลด์ LyricBox สำหรับ ARM64
#   ./cross/build.sh riscv64      # เตรียม sysroot + บิลด์ LyricBox สำหรับ RISC-V 64
#   ./cross/build.sh all          # ทั้งสองสถาปัตย์
#   ./cross/build.sh setup arm64  # เตรียม sysroot อย่างเดียว (ไม่บิลด์)
#
# ตัวแปรแวดล้อม:
#   UBUNTU_RELEASE   รุ่น Ubuntu ของ sysroot (ดีฟอลต์: resolute = 26.04, Qt 6.10
#                    ตรงกับ SDK ที่ใช้บิลด์ x86_64 — noble มี Qt 6.4 ซึ่งเก่าเกินไป
#                    สำหรับโค้ดปัจจุบันที่ใช้ API ใหม่ เช่น QStyleHints::colorSchemeChanged)
#   CROSS_JOBS       จำนวน job ของ make (ดีฟอลต์: nproc)
#
# ผลลัพธ์: build-cross/<arch>/LyricBox (ไบนารีเนทีฟของสถาปัตย์นั้น ๆ)
# หมายเหตุ: บิลด์ "ตัวโปรแกรม" ตรง ๆ ยังไม่แพ็กเป็น AppImage/Flatpak ของสถาปัตย์นั้น
#           (ต้องใช้ linuxdeploy/flatpak-builder ของสถาปัตย์เป้าหมายอีกชั้น)
#           และถ้าไฟล์ HNK/EMK/SMD/MKK ไม่อยู่ใน Midi/ จะได้บิลด์แบบ NCN/KAR อย่างเดียว
#           เหมือนบิลด์ x86_64 ปกติ
#
set -euo pipefail

# จัด PATH ให้ไดเรกทอรีระบบอยู่ก่อน: บางสภาพแวดล้อมมีไฟล์ชื่อ env ฯลฯ ที่ไม่ใช่โปรแกรมจริงคั่นอยู่
export PATH="/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin"

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "$HERE/.." && pwd)"
RELEASE="${UBUNTU_RELEASE:-resolute}"
PORTS="http://ports.ubuntu.com/ubuntu-ports"
BASE="$REPO/build-cross"
JOBS="${CROSS_JOBS:-$(nproc)}"
HOST_TRIPLET="$(dpkg-architecture -qDEB_HOST_MULTIARCH)"

# แพ็กเกจสำหรับบิลด์ของสถาปัตย์เป้าหมาย (ตรงกับ LyricBox.pro: Qt6, ALSA, FluidSynth, lilv, zlib)
TARGET_PACKAGES="qt6-base-dev libqt6sql6-sqlite libasound2-dev libfluidsynth-dev liblilv-dev zlib1g-dev"

log() { printf '\n==> %s\n' "$*"; }
err() { printf 'ERROR: %s\n' "$*" >&2; exit 1; }

triplet_for() {
    case "$1" in
        arm64)   echo aarch64-linux-gnu ;;
        riscv64) echo riscv64-linux-gnu ;;
        *) err "ไม่รู้จักสถาปัตย์: $1 (ใช้ arm64 หรือ riscv64)" ;;
    esac
}

spec_for() {
    case "$1" in
        arm64)   echo linux-aarch64-gnu-g++ ;;
        riscv64) echo linux-riscv64-gnu-g++ ;;
        *) err "ไม่รู้จักสถาปัตย์: $1 (ใช้ arm64 หรือ riscv64)" ;;
    esac
}

check_host_tools() {
    local missing=()
    command -v qmake6 >/dev/null || missing+=("qt6-base-dev")
    [ -x /usr/lib/qt6/libexec/moc ] || missing+=("qt6-tools-dev-tools")
    command -v aarch64-linux-gnu-g++ >/dev/null || missing+=("g++-aarch64-linux-gnu")
    command -v riscv64-linux-gnu-g++ >/dev/null || missing+=("g++-riscv64-linux-gnu")
    if [ "${#missing[@]}" -gt 0 ]; then
        log "ติดตั้งเครื่องมือโฮสต์: ${missing[*]}"
        sudo apt-get update -qq || true
        sudo apt-get install -y "${missing[@]}"
    fi
    sudo -n true 2>/dev/null || err "ต้องใช้ sudo แบบไม่มีรหัสผ่าน (apt multiarch/download) — ตั้ง sudoers หรือรันสคริปต์นี้ด้วย sudo"
}

# แก้ absolute path ใน linker script ของ sysroot (เช่น libc.so ที่อ้าง /lib/...)
# ให้ชี้เข้า sysroot — จำเป็นเมื่อ sysroot ใช้ glibc ใหม่กว่า cross toolchain ของโฮสต์
# (ไม่งั้น linker หยิบ libc เก่าของโฮสต์แล้วเจอ undefined reference ถึง GLIBC_ ใหม่กว่า)
# เรียกซ้ำได้: เช็กจากรูปแบบเดิมก่อนแก้
fix_linker_scripts() {
    local sysroot="$1" triplet="$2" f
    for f in "$sysroot"/usr/lib/$triplet/*.so; do
        [ -f "$f" ] || continue
        grep -q "OUTPUT_FORMAT" "$f" 2>/dev/null || continue
        # ต้องมี /lib/ หรือ /usr/lib/<triplet>/ ที่ไม่ได้อยู่หลัง path ของ sysroot แล้วเท่านั้น
        grep -qE "(^|[^A-Za-z0-9_/.-])/(usr/lib/$triplet|lib)/" "$f" || continue
        sed -i "s|(/lib/|($sysroot/lib/|g; s| /lib/| $sysroot/lib/|g; s|/usr/lib/$triplet/|$sysroot/usr/lib/$triplet/|g" "$f"
    done
}

setup_sysroot() {
    local arch="$1"
    local triplet; triplet="$(triplet_for "$arch")"
    local sysroot="$BASE/sysroot-$arch"
    local debs="$BASE/debs-$arch"
    local marker="$sysroot/.lyricbox-cross-ready"

    if [ -f "$marker" ]; then
        log "sysroot $arch มีอยู่แล้ว ($sysroot) — ข้ามขั้นสร้าง (ลบโฟลเดอร์นี้เพื่อสร้างใหม่)"
        return
    fi

    log "เปิด multiarch + เพิ่มแหล่ง ports ($RELEASE) สำหรับ $arch ..."
    sudo dpkg --add-architecture "$arch"
    printf 'deb [arch=%s] %s %s main universe\ndeb [arch=%s] %s %s-updates main universe\ndeb [arch=%s] %s %s-security main universe\n' \
        "$arch" "$PORTS" "$RELEASE" "$arch" "$PORTS" "$RELEASE" "$arch" "$PORTS" "$RELEASE" \
        | sudo tee "/etc/apt/sources.list.d/ports-$arch.list" >/dev/null
    # best-effort: บาง index ต่างสถาปัตย์บน archive.ubuntu.com ไม่มีจริง (404) ไม่ใช่เรื่องผิด
    sudo apt-get update -qq 2>/dev/null || true

    log "ดาวน์โหลดแพ็กเกจ $arch (คำนวณ closure จาก indexes ของระบบ) ..."
    # หมายเหตุ: ใช้ apt install --download-only ตรง ๆ ไม่ได้ เพราะ resolver ของโฮสต์
    # ติดข้อจำกัด multiarch M-A:same (libc6 คนละเวอร์ชันข้ามสถาปัตย์ลงร่วมกันไม่ได้)
    # และ dependency บางตัว (cross-exe-wrapper ผ่าน fluidsynth) ต้องการ virtual
    # native-architecture/qemu ที่ไม่มี candidate วิธีที่เวิร์กคือคำนวณรายชื่อแพ็กเกจ
    # ด้วย apt-cache depends --recurse แล้ว apt-get download ทีละตัว (ไม่ผ่าน resolver)
    rm -rf "$debs"
    mkdir -p "$debs"
    local pkgs=()
    for p in $TARGET_PACKAGES; do pkgs+=("$p:$arch"); done
    # ชื่อแพ็กเกจทั้งหมดใน closure (หัวข้อ stanza ที่ไม่ขึ้นต้นด้วยช่องว่าง ไม่ใช่ virtual <...>)
    apt-cache depends --recurse --no-recommends --no-suggests --no-conflicts \
        --no-breaks --no-replaces --no-enhances "${pkgs[@]}" 2>/dev/null \
        | grep -vE "^ |^<" | sed "s/:$arch\$//" | grep -v ":" | sort -u > "$debs/.names"
    # แยกกลุ่ม :$arch กับ :all ด้วย apt-cache policy เรียกครั้งเดียวทุกแพ็กเกจ
    python3 - "$arch" "$debs" <<'PYEOF'
import subprocess, sys
arch, debs = sys.argv[1], sys.argv[2]
names = [l.strip() for l in open(f"{debs}/.names") if l.strip()]
out = subprocess.run(["apt-cache", "policy"] + [f"{n}:{arch}" for n in names],
                     capture_output=True, text=True).stdout
cand = {}
cur = None
for line in out.splitlines():
    if line and not line[0].isspace() and line.endswith(":"):
        cur = line[:-1].rsplit(":", 1)[0]
    elif cur and "Candidate:" in line:
        cand[cur] = line.split("Candidate:", 1)[1].strip()
with open(f"{debs}/.arch-list", "w") as fa, open(f"{debs}/.all-list", "w") as fl:
    for n in names:
        c = cand.get(n, "(none)")
        (fa if c != "(none)" else fl).write((n if c == "(none)" else f"{n}:{arch}") + "\n")
PYEOF
    # แพ็กเกจ :all ให้ตัด suffix :$arch ออกเมื่อโหลด (โหลดด้วยชื่อเปล่า)
    sed -i "s/:$arch\$//" "$debs/.all-list"
    local batch_rc=0
    (cd "$debs" && apt-get download $(cat .arch-list .all-list | tr '\n' ' ') >/dev/null 2>&1) || batch_rc=$?
    if [ "$batch_rc" -ne 0 ]; then
        log "โหลดแบบกลุ่มไม่สำเร็จ (rc=$batch_rc) — วนโหลดทีละตัวให้ครบ"
        while read -r p; do
            [ -n "$p" ] || continue
            (cd "$debs" && apt-get download "$p" >/dev/null 2>&1) || true
        done < "$debs/.arch-list"
        while read -r p; do
            [ -n "$p" ] || continue
            (cd "$debs" && apt-get download "$p" >/dev/null 2>&1) || true
        done < "$debs/.all-list"
    fi
    rm -f "$debs/.names" "$debs/.arch-list" "$debs/.all-list"
    ls "$debs"/*.deb >/dev/null 2>&1 || err "ดาวน์โหลดแพ็กเกจ $arch ไม่สำเร็จ (ไม่มีไฟล์ .deb เลย)"

    log "แตกไฟล์ .deb ลง sysroot $arch ..."
    rm -rf "$sysroot"
    mkdir -p "$sysroot"
    local f
    for f in "$debs"/*.deb; do dpkg-deb -x "$f" "$sysroot/"; done

    # merged-usr: หลายจุดใน sysroot อ้าง /lib/... ของสถาปัตย์เป้าหมาย
    [ -e "$sysroot/lib" ] || ln -s usr/lib "$sysroot/lib"

    # libpulse.so (ใน sysroot) ต้องการ libpulsecommon-* ซึ่งอยู่ใต้ pulseaudio/ —
    # linker หาไม่เจอจาก -L ปกติ ให้ลิงก์ขึ้นมาไว้บนสุดของ lib dir
    local pc
    for pc in "$sysroot"/usr/lib/$triplet/pulseaudio/libpulsecommon-*.so; do
        [ -e "$pc" ] && ln -sf "pulseaudio/$(basename "$pc")" "$sysroot/usr/lib/$triplet/"
    done
    fix_linker_scripts "$sysroot" "$triplet"

    # riscv64 ไม่มี mkspecs spec ของตัวเอง: คัดลอกของ aarch64 แล้วเปลี่ยนชื่อคอมไพเลอร์
    local mkspecs="$sysroot/usr/lib/$triplet/qt6/mkspecs"
    if [ "$arch" = "riscv64" ] && [ ! -d "$mkspecs/linux-riscv64-gnu-g++" ]; then
        cp -r "$mkspecs/linux-aarch64-gnu-g++" "$mkspecs/linux-riscv64-gnu-g++"
        sed -i 's/aarch64/riscv64/g' "$mkspecs/linux-riscv64-gnu-g++/qmake.conf"
    fi

    log "ตรวจ sysroot $arch:"
    ls "$sysroot/usr/include/$triplet/qt6/QtCore/qobject.h" >/dev/null
    ls "$sysroot/usr/lib/$triplet/pkgconfig/fluidsynth.pc" >/dev/null
    touch "$marker"
}

write_qtconf() {
    local arch="$1" triplet="$2" sysroot="$3" out="$4" tools="$5"
    cat > "$out" <<EOF
[Paths]
Prefix = $sysroot/usr
Headers = include/$triplet/qt6
Libraries = lib/$triplet
LibraryExecutables = lib/$triplet/qt6/libexec
Binaries = lib/$triplet/qt6/bin
Plugins = lib/$triplet/qt6/plugins
Qml2Imports = lib/$triplet/qt6/qml
ArchData = lib/$triplet/qt6
Data = share/qt6
Translations = share/qt6/translations
HostPrefix = /usr
HostBinaries = lib/qt6/bin
HostLibraryExecutables = $tools
HostData = lib/$HOST_TRIPLET/qt6
EOF
}

build_arch() {
    local arch="$1"
    local triplet; triplet="$(triplet_for "$arch")"
    local sysroot="$BASE/sysroot-$arch"
    local obj="$BASE/$arch/obj"
    local out="$BASE/$arch"

    setup_sysroot "$arch"
    fix_linker_scripts "$sysroot" "$triplet"

    local spec="$sysroot/usr/lib/$triplet/qt6/mkspecs/$(spec_for "$arch")"
    [ -d "$spec" ] || err "ไม่พบ spec $spec ใน sysroot $arch"

    mkdir -p "$out/tools"
    # moc/uic/rcc ต้องเป็นของสถาปัตย์เป้าหมาย (โค้ดที่สร้างต้องตรงกับ Qt เวอร์ชันของ
    # sysroot — moc ของโฮสต์คนละเวอร์ชันกันจะสร้างไฟล์ที่คอมไพล์ไม่ผ่าน)
    # รันผ่าน qemu แบบชั้นเดียวด้วย wrapper script และชี้ HostLibraryExecutables
    # ใน qt.conf ไปที่โฟลเดอร์นี้ (Makefile ไม่ฟัง QMAKE_MOC บน command line)
    local qemu tools="$out/tools" t
    qemu="$(triplet_for "$arch" | cut -d- -f1)-static"
    for t in moc uic rcc; do
        if [ -x "$sysroot/usr/lib/qt6/libexec/$t" ]; then
            printf '#!/bin/sh\nexec /usr/bin/qemu-%s -L "%s" "%s/usr/lib/qt6/libexec/%s" "$@"\n' \
                "$qemu" "$sysroot" "$sysroot" "$t" > "$tools/$t"
            chmod +x "$tools/$t"
        fi
    done
    write_qtconf "$arch" "$triplet" "$sysroot" "$out/qt.conf" "$tools"

    log "รัน qmake สำหรับ $arch ..."
    rm -rf "$obj"
    mkdir -p "$obj"
    (
        export PKG_CONFIG_SYSROOT_DIR="$sysroot"
        export PKG_CONFIG_PATH="$sysroot/usr/lib/$triplet/pkgconfig:$sysroot/usr/share/pkgconfig"
        export PKG_CONFIG_ALLOW_CROSS=1
        cd "$obj"
        qmake6 -qtconf "$out/qt.conf" "$REPO/LyricBox.pro" \
            -spec "$spec" \
            "QMAKE_LIBDIR+=$sysroot/usr/lib/$triplet" \
            "QMAKE_LIBDIR+=/usr/$triplet/lib"
    )

    log "บิลด์ LyricBox สำหรับ $arch (-j${JOBS}) ..."
    make -C "$obj" -j"$JOBS"

    cp "$obj/LyricBox" "$out/LyricBox"
    chmod +x "$out/LyricBox"

    log "เสร็จ: $out/LyricBox"
    file "$out/LyricBox"
}

main() {
    local cmd="${1:-all}"
    # dpkg-architecture ต้องมี (ติดตั้งมากับแพ็กเกจ dpkg-dev บน Ubuntu)
    command -v dpkg-architecture >/dev/null || { sudo apt-get install -y -qq dpkg-dev; }
    check_host_tools
    case "$cmd" in
        setup)
            [ -n "${2:-}" ] || err "ใช้: $0 setup arm64|riscv64"
            setup_sysroot "$2"
            ;;
        arm64|riscv64)
            build_arch "$cmd"
            ;;
        all)
            build_arch arm64
            build_arch riscv64
            ;;
        *)
            err "ใช้: $0 arm64|riscv64|all หรือ $0 setup arm64|riscv64"
            ;;
    esac
}

main "$@"
