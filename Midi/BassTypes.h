#ifndef BASSTYPES_H
#define BASSTYPES_H

// Linux-only shim for the handful of BASS handle/scalar typedefs that appear in
// class member declarations and method signatures across the app. On Linux the
// audio backend is FluidSynth (see FluidSynthEngine), so <bass.h> is never
// included and the BASS libraries are not linked; these typedefs only exist so
// the shared headers still compile. All actual BASS_* calls are compiled out
// under #ifndef __linux__.


#include <cstdint>

// Windows names reused as opaque 32-bit handles / scalars by the shared code.
typedef uint32_t DWORD;
typedef uint64_t QWORD;
#ifndef BOOL
typedef int BOOL;
#endif

// BASS handle types (all plain 32-bit ids in BASS).
typedef uint32_t HMUSIC;
typedef uint32_t HSAMPLE;
typedef uint32_t HCHANNEL;
typedef uint32_t HSTREAM;
typedef uint32_t HRECORD;
typedef uint32_t HSYNC;
typedef uint32_t HDSP;
typedef uint32_t HFX;
typedef uint32_t HPLUGIN;
typedef uint32_t HSOUNDFONT;


#endif // BASSTYPES_H
