#ifndef FLUIDSYNTHENGINE_H
#define FLUIDSYNTHENGINE_H

// Part A — FluidSynth audio backend (Linux).
//
// Realizes the architecture validated by the POC: ONE fluid_synth with many
// audio-channels, where each "instrument bucket" (InstrumentType) owns a
// dedicated internal MIDI channel and therefore a dedicated dry output group.
// fluid_synth_process() renders all groups separately; renderBlock() then
// applies per-bucket volume/mute/solo and mixes down to a stereo master.
//
// This class is intentionally self-contained (no BASS, no FX yet) so it can be
// developed and unit-rendered offline before being wired into MidiPlayer.

#include <QString>
#include <QStringList>
#include <QMap>
#include <vector>
#include <mutex>
#include <atomic>
#include <array>

#include <fluidsynth.h>

#include "Midi/MidiHelper.h"
#include "Midi/AudioEffect.h"

class FluidSynthEngine
{
public:
    // Number of instrument buckets that actually produce sound
    // (InstrumentType Piano .. PercussionEtc == 0 .. 41).
    static const int BUCKET_COUNT = 42;
    // fluid audio/midi channels: must be a multiple of 16 and >= BUCKET_COUNT.
    static const int CHANNEL_COUNT = 48;
    // Audio sources = the fluid buckets (things that produce audio).
    static const int SOURCE_COUNT = BUCKET_COUNT;                // 42
    // Bus groups (InstrumentType BusGroup1..BusGroup16 == 42..57): sub-mix nodes
    // with their own volume/mute/solo/FX/speaker that sources can route through.
    static const int BUS_COUNT = 16;
    // Total mixer nodes with mix state = sources + buses (== HANDLE_STREAM_COUNT).
    static const int MIX_COUNT = SOURCE_COUNT + BUS_COUNT;       // 58

    FluidSynthEngine();
    ~FluidSynthEngine();

    // create synth (+ realtime audio driver when startDriver is true).
    // startDriver=false gives an offline engine driven via renderBlock().
    bool open(bool startDriver = true);
    void close();
    bool isOpened() const { return mOpened; }
    bool driverActive() const { return mDrv[0] != nullptr; }  // realtime output running

    // SoundFont (shared by every bucket channel — loaded once)
    bool addSoundfont(const QString &sfFile);
    void removeSoundfont(int slot);     // unload one soundfont by load-order slot
    void swapSoundfonts(int slotA, int slotB);  // swap load-order slots (slot 0 = primary font)
    void removeAllSoundfonts();

    // Per-soundfont output gain (slot = load order). FluidSynth has no per-font
    // gain, so we apply it at mix time to whichever bucket currently plays that
    // slot (exact for drums / a single soundfont; approximate when one melodic
    // bucket overlaps notes from different fonts).
    void setSoundfontGain(int slot, float gain);
    float soundfontGain(int slot) const;   // per-slot gain (1.0f when unset/out of range)

    // Realtime output sink (Linux/PulseAudio node name, e.g. the pactl sink
    // name). Empty = auto (default device). Takes effect immediately if the
    // driver is already running, otherwise at open(). This is device slot 0
    // (the primary output); setOutputDevices() below configures more.
    void setOutputDevice(const QString &pulseSink);
    QString outputDevice() const { return mOutputDevice; }

    // Multi-device output: give a PulseAudio sink node name per device slot
    // (slot 0 = primary; empty string = default device / disabled). A bus or a
    // directly-routed source can then be sent to any slot via setBucketDevice().
    // Reopens the drivers if already running. Slot 0 mirrors setOutputDevice().
    void setOutputDevices(const QStringList &pulseSinks);
    int  deviceCount() const { return mNumDevices; }
    static const int MAX_DEVICES = 8;

    // Per-instrument SoundFont selection (mirrors the BASS StreamSetFonts map).
    // instSf: 128 entries, one per GM program -> soundfont slot (load order,
    // 0 = first added). drumSf: 16 entries, one per drum bucket (BassDrum..
    // PercussionEtc) -> soundfont slot. slot 0 is the default soundfont.
    void setSoundfontMap(const QList<int> &instSf, const QList<int> &drumSf);

    // Master
    void setMasterVolume(float v) { mMasterVolume = v; }   // 0..1
    float masterVolume() const { return mMasterVolume; }

    // Audio buffer length in milliseconds (Settings "SynthBuffer", 10..1000).
    // Split into period-size x periods when the driver is created; without this
    // the driver uses FluidSynth's tiny default period (64 frames), which calls
    // the render callback hundreds of times per second and pegs weak CPUs.
    // Takes effect at next open()/driver recreation.
    void setBufferMs(int ms) { mBufferMs = qBound(10, ms, 1000); }
    int bufferMs() const { return mBufferMs; }

    // Engine profile (Advanced FluidSynth dialog radio):
    //   Performance = weak-machine tuning in open() (linear interpolation,
    //                 polyphony 256, physical-core render threads)
    //   Quality     = quality defaults (4th-order, polyphony 256, logical cores)
    //   Custom      = every value from FluidSynth.conf (see advancedSettings())
    // Until set explicitly, auto-Performance for <=4-thread machines.
    // Applied at synth creation (next open()).
    enum class EngineProfile { Performance, Quality, Custom };
    void setEngineProfile(EngineProfile p) { mProfile = p; mProfileSet = true; }
    EngineProfile engineProfile() const;
    void setPerformanceMode(bool on) { setEngineProfile(on ? EngineProfile::Performance
                                                          : EngineProfile::Quality); }
    bool performanceMode() const { return engineProfile() == EngineProfile::Performance; }

    // Custom profile values (FluidSynth.conf keys). Empty = not user-set.
    void setAdvancedSettings(const QMap<QString, QString> &values) { mAdvanced = values; }
    QMap<QString, QString> advancedSettings() const { return mAdvanced; }

    // Per-bucket mix (volume 0..100, like the existing UI)
    void setVolume(InstrumentType t, int volume);
    void setMute(InstrumentType t, bool m);
    void setSolo(InstrumentType t, bool s);
    // Stereo routing for a bucket (maps the 13 SpeakerTypes onto a stereo
    // device: stereo / left-only / right-only / mono-centre).
    void setSpeaker(InstrumentType t, SpeakerType speaker);
    // Route a source bucket (0..41) to a bus group (0..15), or -1 for the master.
    // Each bus applies its own volume/mute/solo/FX/speaker before the master mix.
    void setBucketBus(InstrumentType t, int group);
    int  bucketBus(InstrumentType t) const;
    // Assign a bus group or a directly-routed source to an output device slot
    // (0..deviceCount-1). A source inside a bus follows the bus's device.
    void setBucketDevice(InstrumentType t, int deviceSlot);
    int  bucketDevice(InstrumentType t) const;
    int  volume(InstrumentType t) const;
    bool isMute(InstrumentType t) const;
    bool isSolo(InstrumentType t) const;

    // MIDI input (ch = original 0..15 MIDI channel; 9 = percussion)
    void sendNoteOn(int ch, int note, int velocity);
    void sendNoteOff(int ch, int note, int velocity);
    void sendController(int ch, int number, int value);
    void sendProgramChange(int ch, int number);
    void sendPitchBend(int ch, int value);          // 0..16383, centre 8192
    void sendChannelAftertouch(int ch, int value);
    void sendNoteAftertouch(int ch, int note, int value);
    void sendAllNotesOff();

    // Per-bucket insert FX chain (applied to that bucket's stereo signal before
    // the master mix). The engine does not own the effects — the caller keeps
    // them alive (they are the MidiSynthesizer FX objects). Pass the full chain
    // whenever it changes (add/remove/reorder).
    void setBucketFxChain(InstrumentType t, const std::vector<AudioEffect*> &chain);

    // Master insert FX chain (applied to the final stereo mix). Used for the
    // mixer-level EQ / chorus / reverb. Not owned; same locking as bucket FX.
    void setMasterFxChain(const std::vector<AudioEffect*> &chain);

    // Render one block: process all groups and mix down per-bucket to stereo.
    // Public so both the realtime audio callback and offline tests can use it.
    // Equivalent to renderDevices() collapsed onto a single device.
    void renderBlock(float *outL, float *outR, int len);

    // Render one block into up to numDev separate stereo device mixes, routing
    // each bus / directly-routed source to its assigned device slot (master FX
    // are applied to slot 0 only, matching the single-device master). deviceL/R
    // must have numDev entries. Public for the realtime driver and offline tests.
    void renderDevices(float *const *deviceL, float *const *deviceR,
                       int numDev, int len);

private:
    int  bucketChannel(InstrumentType t) const { return static_cast<int>(t); }
    InstrumentType bucketForMelodic(int ch) const { return mChInst[ch]; }
    InstrumentType bucketForDrum(int note) const { return MidiHelper::getInstrumentDrumType(note); }
    void recalcEnable();
    void startAudioDriver();   // (re)create the realtime driver on mOutputDevice
    void stopAudioDriver();    // tear down driver + its settings
    void setupChannels();   // assign MELODIC/DRUM type + base bank to each bucket channel
    void applySoundfontMap();   // program_select every bucket per the current sf map
    int  sfIdForSlot(int slot) const;   // soundfont slot (load order) -> fluid sfont id, -1 if none
    void selectPreset(int busChan, int slot, int bank, int program);  // program_select + fallback
    float effectiveGain(int bucket) const;
    void applyChannelState(int origCh, int busChan);   // push CC/bend snapshot
    bool sourceAudible(int src) const;                 // mute/solo gating for a source
    // Accumulate a stereo signal into a destination applying gain + speaker mode.
    static void mixInto(float *dstL, float *dstR, const float *L, const float *R,
                        float g, int speaker, int len);

    // Realtime callbacks: slot 0 renders every device mix and pushes the extra
    // slots' audio into the per-device ring buffers; secondary slots pop theirs.
    static int audioCallback(void *data, int len, int nfx, float **fx,
                             int nout, float **out);
    static int deviceCallback(void *data, int len, int nfx, float **fx,
                              int nout, float **out);
    bool createDriver(int slot);   // (re)create the audio driver for one slot

private:
    fluid_settings_t     *mSettings = nullptr;
    fluid_synth_t        *mSynth = nullptr;
    std::vector<int>      mSoundfontIds;
    std::vector<float>    mSfGain;          // per-slot output gain (default 1.0)
    int                   mBucketSlot[MIX_COUNT];  // slot each bucket last selected

    bool  mOpened = false;
    float mMasterVolume = 1.0f;
    QString mOutputDevice;    // PulseAudio sink node name for slot 0; empty = default

    // --- multi-device realtime output ---
    int         mNumDevices = 1;
    QStringList mDeviceSinks;               // per-slot sink node names ([0]=mOutputDevice)
    fluid_settings_t     *mDrvSettings[MAX_DEVICES] = { nullptr };
    fluid_audio_driver_t *mDrv[MAX_DEVICES] = { nullptr };
    struct DevCtx { FluidSynthEngine *self; int slot; };
    DevCtx      mDevCtx[MAX_DEVICES];
    // Per-block device-mix scratch (slot 0 also uses these before copy-out).
    std::vector<float> mDevMixL[MAX_DEVICES];
    std::vector<float> mDevMixR[MAX_DEVICES];
    // Lock-free SPSC ring (interleaved stereo) feeding each secondary device.
    struct Ring {
        std::vector<float> buf;             // capacity in floats (multiple of 2)
        std::atomic<size_t> w{0};
        std::atomic<size_t> r{0};
    };
    std::array<Ring, MAX_DEVICES> mRing;    // mRing[0] unused (slot 0 is direct)

    // per-bucket mix state (indices 0..41 fluid buckets, 42..57 bus groups)
    int   mVolume[MIX_COUNT];
    bool  mMute[MIX_COUNT];
    bool  mSolo[MIX_COUNT];
    bool  mEnable[MIX_COUNT];
    bool  mUseSolo = false;
    // stereo routing: 0=stereo, 1=left only, 2=right only, 3=mono centre
    int   mSpeaker[MIX_COUNT];

    // Bus routing: which bus group each source feeds (-1 = straight to master).
    int   mBusOf[SOURCE_COUNT];
    // Output device slot per mix node (source's own device is used only when it
    // routes straight to the master; a source in a bus follows the bus's device).
    int   mDeviceOf[MIX_COUNT];
    // Per-block bus sub-mix accumulators (cleared each renderBlock).
    std::vector<float> mBusL[BUS_COUNT];
    std::vector<float> mBusR[BUS_COUNT];

    // per-origin-channel (0..15) shadow state
    InstrumentType mChInst[16];
    int   mChProgram[16];
    int   mChBankMsb[16];
    int   mChBankLsb[16];

    // per-instrument soundfont map (slot = load order; 0 = default/first)
    int   mProgSf[128];              // melodic: GM program -> sf slot
    int   mDrumSf[BUCKET_COUNT];     // drums: bucket -> sf slot (only 26..41 used)

    // Audio buffer length (ms) from Settings; split into period-size x periods
    // at driver creation. Default matches the historical SynthBuffer default.
    int   mBufferMs = 100;
    EngineProfile mProfile = EngineProfile::Quality;
    bool  mProfileSet = false;
    QMap<QString, QString> mAdvanced;

    // Last preset actually selected per bucket channel, to skip redundant
    // fluid_synth_program_select calls (one per melodic noteOn otherwise):
    // those calls contend with the audio thread's render on the synth lock
    // and stall it (audible crackle / sequencer falling behind on slow CPUs).
    int   mAppliedSlot[BUCKET_COUNT];
    int   mAppliedBank[BUCKET_COUNT];
    int   mAppliedProg[BUCKET_COUNT];

    // per-bucket insert FX chain (not owned). Guarded by mFxMutex: the audio
    // thread try-locks (skips FX for a block rather than blocking) while the GUI
    // thread holds it when editing the chain, so a removed FX is never used
    // after it is deleted.
    std::vector<AudioEffect*> mBucketFx[MIX_COUNT];
    std::vector<AudioEffect*> mMasterFx;
    std::mutex mFxMutex;
    double mSampleRate = 44100.0;

    // scratch buffers for fluid_synth_process (reused across callbacks)
    std::vector<float>  mGroupData;     // CHANNEL_COUNT*2 planar blocks
    std::vector<float*> mGroupPtr;
    std::vector<float>  mFxData;        // 2 fx channels (unused but provided)
    std::vector<float*> mFxPtr;
    int mScratchLen = 0;
    // Frames of post-voice tail (reverb ring-out) to keep rendering after the
    // last voice ends; after that, blocks are skipped entirely (silence is
    // already in the device buffers) instead of paying fluid_synth_process.
    int mVoiceTailFrames = 0;
    void ensureScratch(int len);
};

#endif // FLUIDSYNTHENGINE_H
