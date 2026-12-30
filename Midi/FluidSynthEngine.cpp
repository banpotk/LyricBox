#include "FluidSynthEngine.h"

#include <fluidsynth.h>
#include <cstring>
#include <thread>
#include <cstdlib>
#include <cstdio>
#include <chrono>
#include <QDir>
#include <QFile>
#include <QSet>

FluidSynthEngine::FluidSynthEngine()
{
    for (int i = 0; i < MIX_COUNT; i++) {
        mVolume[i] = 50;
        mMute[i]   = false;
        mSolo[i]   = false;
        mEnable[i] = true;
        mSpeaker[i] = 0;   // stereo
        // Bus groups (42..57) have no soundfont slot -> no sf gain applied.
        mBucketSlot[i] = (i < BUCKET_COUNT) ? 0 : -1;
    }
    for (int i = 0; i < SOURCE_COUNT; i++)
        mBusOf[i] = -1;        // default: source feeds the master directly
    for (int i = 0; i < MIX_COUNT; i++)
        mDeviceOf[i] = 0;      // default: everything goes to the primary device
    for (int i = 0; i < 16; i++) {
        mChInst[i]    = InstrumentType::Piano;
        mChProgram[i] = 0;
        mChBankMsb[i] = 0;
        mChBankLsb[i] = 0;
    }
    mChInst[9] = InstrumentType::PercussionEtc;

    for (int i = 0; i < 128; i++) mProgSf[i] = 0;
    for (int i = 0; i < BUCKET_COUNT; i++) {
        mDrumSf[i] = 0;
        mAppliedSlot[i] = -1;
        mAppliedBank[i] = -1;
        mAppliedProg[i] = -1;
    }

    // fx scratch: 2 channels (reverb/chorus disabled, but process() wants buffers)
    mFxData.assign(2 * 1, 0.0f);
    mFxPtr.assign(2, nullptr);
}

FluidSynthEngine::~FluidSynthEngine()
{
    close();
}

FluidSynthEngine::EngineProfile FluidSynthEngine::engineProfile() const
{
    if (mProfileSet)
        return mProfile;
    // Auto: <=4 logical threads (e.g. Atom netbooks) defaults to Performance.
    return static_cast<int>(std::thread::hardware_concurrency()) <= 4
               ? EngineProfile::Performance
               : EngineProfile::Quality;
}

bool FluidSynthEngine::open(bool startDriver)
{
    if (mOpened)
        return true;

    mSettings = new_fluid_settings();
    fluid_settings_setnum(mSettings, "synth.sample-rate", 44100);

    // Engine profile (Advanced FluidSynth dialog; auto-Performance for
    // <=4 logical threads): crackle on such machines is per-block render
    // time blowing the period deadline during dense passages, not average
    // CPU. Performance profile levers:
    //  - interpolation 4th-order->linear via fluid_synth_set_interp_method()
    //    below (FluidSynth 2.3.4 has no "synth.interpolation" setting —
    //    setstr on it silently did nothing) — per-voice interpolation cost
    //  - polyphony cap: 64/96 audibly STEAL sustained voices in dense
    //    passages (notes cut off; energy collapses to 6-22%); 128 survived
    //    that test but real songs with long guitar tails still clipped at
    //    the cap. On the netbook, C0671/6008019 needed ~180+ voices at kick
    //    hits — 144 stole them (notes cut instantly). 192 and 256 measured
    //    the SAME cost as 144 on Atom N570 (~11.8ms/block avg, 2-3 over-
    //    deadline blocks per 2268), so the cap is 256: no stealing, no
    //    measurable CPU penalty.
    //    On Atom N570 the old settings rendered 13.8ms/block avg with 18
    //    over-deadline blocks/min; the tuned set runs ~9-12ms with ~0.
    //  - cpu-cores = PHYSICAL cores (SMT siblings add barrier sync jitter and
    //    steal cycles from each other; each worker also needs >=8 voices)
    // Quality profile keeps 4th-order interpolation and logical-core threading.
    // Custom profile applies the FluidSynth.conf values instead (below).
    const int logical = qMax(1, static_cast<int>(std::thread::hardware_concurrency()));
    const EngineProfile profile = engineProfile();
    const bool weak = profile == EngineProfile::Performance;
    auto physicalCores = [&]() {
        QSet<QString> seen;
        const QDir sys("/sys/devices/system/cpu");
        for (const QString &cpu : sys.entryList(QStringList{"cpu[0-9]*"}, QDir::Dirs)) {
            auto readAll = [&](const char *name) {
                QFile f(sys.filePath(cpu + "/topology/" + name));
                return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed() : QString();
            };
            const QString core = readAll("core_id");
            if (!core.isEmpty())
                seen.insert(readAll("physical_package_id") + ":" + core);
        }
        return seen.isEmpty() ? logical : seen.size();
    };
    int cores = weak ? qBound(1, physicalCores(), 8) : qBound(1, logical, 8);
    // Env overrides for weak-hardware tuning/testing (optional, undocumented):
    // LYRICBOX_SYNTH_CORES / _INTERP (none|linear|cubic) / _POLYPHONY.
    if (const char *v = std::getenv("LYRICBOX_SYNTH_CORES")) {
        int c = std::atoi(v);
        if (c >= 1) cores = qBound(1, c, 16);
    }
    fluid_settings_setint(mSettings, "synth.cpu-cores", cores);
    if (weak)
        fluid_settings_setint(mSettings, "synth.polyphony", 256);
    const char *interpEnv = std::getenv("LYRICBOX_SYNTH_INTERP");
    if (const char *v = std::getenv("LYRICBOX_SYNTH_POLYPHONY")) {
        int p = std::atoi(v);
        if (p >= 1) fluid_settings_setint(mSettings, "synth.polyphony", p);
    }
    fluid_settings_setint(mSettings, "synth.midi-channels", CHANNEL_COUNT);
    fluid_settings_setint(mSettings, "synth.audio-channels", CHANNEL_COUNT);
    fluid_settings_setint(mSettings, "synth.audio-groups", CHANNEL_COUNT);
    // We do our own reverb/chorus later (Part A phase 5); keep dry for now.
    fluid_settings_setint(mSettings, "synth.reverb.active", 0);
    fluid_settings_setint(mSettings, "synth.chorus.active", 0);

    // Custom profile: apply every FluidSynth.conf value (advanced dialog).
    // Keys FluidSynth itself does not know are silently skipped by type check.
    if (profile == EngineProfile::Custom) {
        for (auto it = mAdvanced.constBegin(); it != mAdvanced.constEnd(); ++it) {
            const QByteArray name = it.key().toLatin1();
            const QByteArray val = it.value().toLatin1();
            switch (fluid_settings_get_type(mSettings, name.constData())) {
                case FLUID_INT_TYPE:  fluid_settings_setint(mSettings, name.constData(), val.toInt()); break;
                case FLUID_NUM_TYPE:  fluid_settings_setnum(mSettings, name.constData(), val.toDouble()); break;
                case FLUID_STR_TYPE:  fluid_settings_setstr(mSettings, name.constData(), val.constData()); break;
                default: break;
            }
        }
    }

    mSynth = new_fluid_synth(mSettings);
    if (!mSynth) {
        delete_fluid_settings(mSettings);
        mSettings = nullptr;
        return false;
    }

    // Interpolation method (API, not a setting — see comment above):
    // Performance = linear (cheap), Quality = 4th-order (FluidSynth default).
    // Env override accepts none|linear|cubic|4thorder|7thorder.
    int interp = weak ? FLUID_INTERP_LINEAR : FLUID_INTERP_4THORDER;
    if (interpEnv) {
        if (std::strcmp(interpEnv, "none") == 0) interp = FLUID_INTERP_NONE;
        else if (std::strcmp(interpEnv, "linear") == 0) interp = FLUID_INTERP_LINEAR;
        else if (std::strcmp(interpEnv, "cubic") == 0) interp = FLUID_INTERP_4THORDER; // no FLUID_INTERP_CUBIC in 2.3.4 enum
        else if (std::strcmp(interpEnv, "4thorder") == 0) interp = FLUID_INTERP_4THORDER;
        else if (std::strcmp(interpEnv, "7thorder") == 0) interp = FLUID_INTERP_7THORDER;
    }
    for (int ch = 0; ch < CHANNEL_COUNT; ch++)
        fluid_synth_set_interp_method(mSynth, ch, interp);

    setupChannels();

    mOpened = true;

    // Realtime output: our callback renders all groups and mixes per-bucket.
    // (Skipped for offline rendering, which drives renderBlock() directly.)
    //
    // IMPORTANT: the driver must open a STEREO device, not 48 channels. We give
    // it its own settings with audio-channels=1 so the callback receives a
    // stereo out[] (nout=2); the synth keeps its 48 groups for per-bucket
    // separation inside renderBlock(). Sharing mSettings here would make the
    // driver open a 48-channel device and play the unfilled channels as noise.
    if (startDriver)
        startAudioDriver();

    return true;
}

// (Re)create every realtime audio driver. Safe to call while running: it stops
// the current drivers first (each join joins its callback thread), so no
// callback runs during the swap. Used at open() and on any device change.
void FluidSynthEngine::startAudioDriver()
{
    stopAudioDriver();

    // Keep slot 0's sink in sync with mDeviceSinks.
    if (mDeviceSinks.isEmpty())
        mDeviceSinks << mOutputDevice;
    else
        mDeviceSinks[0] = mOutputDevice;
    mNumDevices = qBound(1, mDeviceSinks.size(), (int)MAX_DEVICES);

    // Size the per-device ring buffers (only slots 1.. are actually used). ~0.4s
    // of stereo at 44.1k decouples the primary render from each secondary pull.
    for (int s = 1; s < mNumDevices; s++) {
        mRing[s].buf.assign(1 << 15, 0.0f);   // 32768 floats = 16384 stereo frames
        mRing[s].w.store(0);
        mRing[s].r.store(0);
    }

    // Slot 0 (primary) drives the render; open it last-resort-fallback capable.
    // Secondary slots just pull their ring buffer via deviceCallback.
    for (int s = 0; s < mNumDevices; s++)
        createDriver(s);
}

// Create one device driver. IMPORTANT: audio-channels=1 so the callback gets a
// stereo out[] (nout=2); the synth keeps its 48 groups for per-bucket rendering.
bool FluidSynthEngine::createDriver(int slot)
{
    const QString sink = mDeviceSinks.value(slot);
    mDevCtx[slot] = { this, slot };
    fluid_audio_func_t cb =
        (slot == 0) ? &FluidSynthEngine::audioCallback
                    : &FluidSynthEngine::deviceCallback;

    auto freshSettings = [&]() {
        fluid_settings_t *st = new_fluid_settings();
        fluid_settings_setnum(st, "synth.sample-rate", 44100);
        fluid_settings_setint(st, "synth.audio-channels", 1);
        // Buffer length from Settings: total frames split over 4 periods.
        // (FluidSynth's default period-size of 64 frames would call the render
        // callback ~690x/sec and burn a large share of a weak CPU even idle.)
        const int totalFrames = qBound(10, mBufferMs, 1000) * 44100 / 1000;
        const int periodSize = qBound(128, totalFrames / 4, 8192);
        fluid_settings_setint(st, "audio.period-size", periodSize);
        fluid_settings_setint(st, "audio.periods", 4);
        return st;
    };

    // Try the requested sink first (PulseAudio/PipeWire sink node name).
    if (!sink.isEmpty()) {
        mDrvSettings[slot] = freshSettings();
        fluid_settings_setstr(mDrvSettings[slot], "audio.driver", "pulseaudio");
        fluid_settings_setstr(mDrvSettings[slot], "audio.pulseaudio.device",
                              sink.toUtf8().constData());
        mDrv[slot] = new_fluid_audio_driver2(mDrvSettings[slot], cb, &mDevCtx[slot]);
        if (mDrv[slot])
            return true;
        delete_fluid_settings(mDrvSettings[slot]);
        mDrvSettings[slot] = nullptr;
    }

    // Fall back to the default device (server first, then ALSA).
    mDrvSettings[slot] = freshSettings();
    const char *drivers[] = { "pipewire", "pulseaudio", "alsa", nullptr };
    for (int i = 0; drivers[i] && !mDrv[slot]; i++) {
        fluid_settings_setstr(mDrvSettings[slot], "audio.driver", drivers[i]);
        mDrv[slot] = new_fluid_audio_driver2(mDrvSettings[slot], cb, &mDevCtx[slot]);
    }
    if (!mDrv[slot]) {
        delete_fluid_settings(mDrvSettings[slot]);
        mDrvSettings[slot] = nullptr;
        return false;
    }
    return true;
}

void FluidSynthEngine::stopAudioDriver()
{
    // Delete drivers first (joins callback threads) before freeing their settings.
    for (int s = 0; s < MAX_DEVICES; s++) {
        if (mDrv[s]) {
            delete_fluid_audio_driver(mDrv[s]);
            mDrv[s] = nullptr;
        }
    }
    for (int s = 0; s < MAX_DEVICES; s++) {
        if (mDrvSettings[s]) {
            delete_fluid_settings(mDrvSettings[s]);
            mDrvSettings[s] = nullptr;
        }
    }
}

void FluidSynthEngine::setOutputDevice(const QString &pulseSink)
{
    if (mOutputDevice == pulseSink)
        return;
    mOutputDevice = pulseSink;
    if (mDeviceSinks.isEmpty()) mDeviceSinks << pulseSink;
    else                        mDeviceSinks[0] = pulseSink;
    // Apply immediately when running; otherwise it is picked up at open().
    if (mOpened && mDrv[0])
        startAudioDriver();
}

void FluidSynthEngine::setOutputDevices(const QStringList &pulseSinks)
{
    QStringList sinks = pulseSinks;
    if (sinks.isEmpty())
        sinks << mOutputDevice;
    if (sinks.size() > MAX_DEVICES)
        sinks = sinks.mid(0, MAX_DEVICES);
    if (sinks == mDeviceSinks)
        return;
    mDeviceSinks = sinks;
    mOutputDevice = sinks[0];
    if (mOpened && mDrv[0])
        startAudioDriver();
}

void FluidSynthEngine::close()
{
    stopAudioDriver();   // joins the callback thread first, so no render is in flight
    if (mSynth) {
        delete_fluid_synth(mSynth);
        mSynth = nullptr;
    }
    if (mSettings) {
        delete_fluid_settings(mSettings);
        mSettings = nullptr;
    }
    mSoundfontIds.clear();
    mOpened = false;
}

void FluidSynthEngine::setBucketBus(InstrumentType t, int group)
{
    int b = static_cast<int>(t);
    if (b < 0 || b >= SOURCE_COUNT)
        return;
    mBusOf[b] = (group >= 0 && group < BUS_COUNT) ? group : -1;
}

int FluidSynthEngine::bucketBus(InstrumentType t) const
{
    int b = static_cast<int>(t);
    if (b < 0 || b >= SOURCE_COUNT)
        return -1;
    return mBusOf[b];
}

void FluidSynthEngine::setBucketDevice(InstrumentType t, int deviceSlot)
{
    int b = static_cast<int>(t);
    if (b < 0 || b >= MIX_COUNT)
        return;
    mDeviceOf[b] = (deviceSlot >= 0 && deviceSlot < MAX_DEVICES) ? deviceSlot : 0;
}

int FluidSynthEngine::bucketDevice(InstrumentType t) const
{
    int b = static_cast<int>(t);
    if (b < 0 || b >= MIX_COUNT)
        return 0;
    return mDeviceOf[b];
}

bool FluidSynthEngine::addSoundfont(const QString &sfFile)
{
    if (!mSynth)
        return false;

    int id = fluid_synth_sfload(mSynth, sfFile.toUtf8().constData(), 1);
    if (id == FLUID_FAILED)
        return false;

    mSoundfontIds.push_back(id);
    if (mSfGain.size() < mSoundfontIds.size())
        mSfGain.resize(mSoundfontIds.size(), 1.0f);

    // Re-assert channel types/banks: sfload(reset_presets) may reset channels.
    setupChannels();
    return true;
}

void FluidSynthEngine::removeSoundfont(int slot)
{
    if (!mSynth || slot < 0 || slot >= static_cast<int>(mSoundfontIds.size()))
        return;
    fluid_synth_sfunload(mSynth, mSoundfontIds[slot], 1);
    mSoundfontIds.erase(mSoundfontIds.begin() + slot);
    if (slot < static_cast<int>(mSfGain.size()))
        mSfGain.erase(mSfGain.begin() + slot);
    // Slot indices shifted; re-assert types + preset selection.
    setupChannels();
}

void FluidSynthEngine::swapSoundfonts(int slotA, int slotB)
{
    const int n = static_cast<int>(mSoundfontIds.size());
    if (slotA < 0 || slotB < 0 || slotA >= n || slotB >= n || slotA == slotB)
        return;
    std::swap(mSoundfontIds[slotA], mSoundfontIds[slotB]);
    if (slotA < static_cast<int>(mSfGain.size()) && slotB < static_cast<int>(mSfGain.size()))
        std::swap(mSfGain[slotA], mSfGain[slotB]);
    // เลือก preset ในแต่ละ bucket ใหม่ทันทีตามลำดับที่สลับ (slot 0 คือตัวหลักที่เล่นเป็นค่าเริ่มต้น)
    // เสียงโน้ตที่ค้างอยู่จะยังใช้ preset เดิมจนโน้ตใหม่เริ่มเล่น (พฤติกรรมมาตรฐานของ FluidSynth)
    setupChannels();
}

void FluidSynthEngine::removeAllSoundfonts()
{
    if (!mSynth)
        return;
    for (int id : mSoundfontIds)
        fluid_synth_sfunload(mSynth, id, 1);
    mSoundfontIds.clear();
    mSfGain.clear();
}

// ---- per-bucket mix ---------------------------------------------------------

void FluidSynthEngine::setVolume(InstrumentType t, int volume)
{
    int b = static_cast<int>(t);
    if (b < 0 || b >= MIX_COUNT)
        return;
    mVolume[b] = volume < 0 ? 0 : (volume > 100 ? 100 : volume);
}
// NB: mix-state setters/getters below accept every mix node (index < MIX_COUNT).

void FluidSynthEngine::setMute(InstrumentType t, bool m)
{
    int b = static_cast<int>(t);
    if (b < 0 || b >= MIX_COUNT)
        return;
    mMute[b] = m;
    recalcEnable();
}

void FluidSynthEngine::setSolo(InstrumentType t, bool s)
{
    int b = static_cast<int>(t);
    if (b < 0 || b >= MIX_COUNT)
        return;
    mSolo[b] = s;
    mUseSolo = false;
    for (int i = 0; i < MIX_COUNT; i++)
        if (mSolo[i]) { mUseSolo = true; break; }
    recalcEnable();
}

int  FluidSynthEngine::volume(InstrumentType t) const
{
    int b = static_cast<int>(t);
    return (b >= 0 && b < MIX_COUNT) ? mVolume[b] : 0;
}
bool FluidSynthEngine::isMute(InstrumentType t) const
{
    int b = static_cast<int>(t);
    return (b >= 0 && b < MIX_COUNT) ? mMute[b] : false;
}
bool FluidSynthEngine::isSolo(InstrumentType t) const
{
    int b = static_cast<int>(t);
    return (b >= 0 && b < MIX_COUNT) ? mSolo[b] : false;
}

void FluidSynthEngine::setSpeaker(InstrumentType t, SpeakerType speaker)
{
    int b = static_cast<int>(t);
    if (b < 0 || b >= MIX_COUNT)
        return;
    switch (speaker) {
    case SpeakerType::FrontLeft:
    case SpeakerType::RearLeft:
    case SpeakerType::SideLeft:
        mSpeaker[b] = 1; break;
    case SpeakerType::FrontRight:
    case SpeakerType::RearRight:
    case SpeakerType::SideRight:
        mSpeaker[b] = 2; break;
    case SpeakerType::CenterMono:
    case SpeakerType::SubwooferMono:
        mSpeaker[b] = 3; break;
    default:                       // Default / *Stereo
        mSpeaker[b] = 0; break;
    }
}

void FluidSynthEngine::recalcEnable()
{
    for (int i = 0; i < MIX_COUNT; i++) {
        if (mMute[i])            mEnable[i] = false;
        else if (mUseSolo)       mEnable[i] = mSolo[i];
        else                     mEnable[i] = true;
    }
}

void FluidSynthEngine::setupChannels()
{
    if (!mSynth)
        return;
    // FluidSynth defaults MIDI channel 9 to a drum channel (GM). Our bucket
    // layout puts a melodic instrument on channel 9, so set every bucket
    // channel's type explicitly: buckets 0..25 melodic, 26..41 drums.
    for (int t = 0; t < BUCKET_COUNT; t++) {
        int ch = bucketChannel(static_cast<InstrumentType>(t));
        bool isDrum = (t >= static_cast<int>(InstrumentType::BassDrum));
        fluid_synth_set_channel_type(mSynth, ch, isDrum ? CHANNEL_TYPE_DRUM : CHANNEL_TYPE_MELODIC);
        fluid_synth_bank_select(mSynth, ch, isDrum ? 128 : 0);
    }
    applySoundfontMap();
}

int FluidSynthEngine::sfIdForSlot(int slot) const
{
    if (slot >= 0 && slot < static_cast<int>(mSoundfontIds.size()))
        return mSoundfontIds[slot];
    if (!mSoundfontIds.empty())
        return mSoundfontIds[0];     // fall back to the default soundfont
    return -1;
}

void FluidSynthEngine::setSoundfontGain(int slot, float gain)
{
    if (slot < 0)
        return;
    if (slot >= static_cast<int>(mSfGain.size()))
        mSfGain.resize(slot + 1, 1.0f);
    // A negative gain is not a real level: it is the BASS_MIDI_FontGetVolume
    // error sentinel (-1), which the settings loader multiplies to -100/-1.0.
    // Treat it as "unknown -> full volume", never as silence, or a stale/bogus
    // saved value would mute every bucket that plays this soundfont.
    mSfGain[slot] = gain < 0.0f ? 1.0f : gain;
}

float FluidSynthEngine::soundfontGain(int slot) const
{
    if (slot < 0 || slot >= static_cast<int>(mSfGain.size()))
        return 1.0f;
    return mSfGain[slot];
}

void FluidSynthEngine::selectPreset(int busChan, int slot, int bank, int program)
{
    if (busChan >= 0 && busChan < BUCKET_COUNT) {
        int eff = (slot >= 0 && slot < static_cast<int>(mSoundfontIds.size())) ? slot : 0;
        mBucketSlot[busChan] = eff;   // remember which font this bucket plays
    }
    int sfid = sfIdForSlot(slot);
    // Force the mapped soundfont for this preset. If that soundfont lacks the
    // requested bank/program, fall back to a global search across all fonts.
    if (sfid >= 0 &&
        fluid_synth_program_select(mSynth, busChan, sfid, bank, program) == FLUID_OK)
        return;
    fluid_synth_bank_select(mSynth, busChan, bank);
    fluid_synth_program_change(mSynth, busChan, program);
}

void FluidSynthEngine::applySoundfontMap()
{
    if (!mSynth || mSoundfontIds.empty())
        return;
    // Preset selection changes below; force applyChannelState to re-select.
    for (int i = 0; i < BUCKET_COUNT; i++) {
        mAppliedSlot[i] = -1;
        mAppliedBank[i] = -1;
        mAppliedProg[i] = -1;
    }
    for (int t = 0; t < BUCKET_COUNT; t++) {
        bool isDrum = (t >= static_cast<int>(InstrumentType::BassDrum));
        if (isDrum)
            selectPreset(t, mDrumSf[t], 128, 0);
        else
            selectPreset(t, mProgSf[0], 0, 0);   // melodic default (program 0)
    }
}

void FluidSynthEngine::setSoundfontMap(const QList<int> &instSf, const QList<int> &drumSf)
{
    for (int i = 0; i < 128 && i < instSf.size(); i++)
        mProgSf[i] = instSf[i];
    // drumSf has one entry per drum bucket (BassDrum .. PercussionEtc).
    int base = static_cast<int>(InstrumentType::BassDrum);
    for (int i = 0; i < drumSf.size() && base + i < BUCKET_COUNT; i++)
        mDrumSf[base + i] = drumSf[i];
    applySoundfontMap();
}

float FluidSynthEngine::effectiveGain(int bucket) const
{
    if (!mEnable[bucket])
        return 0.0f;
    float sfGain = 1.0f;
    int slot = mBucketSlot[bucket];
    if (slot >= 0 && slot < static_cast<int>(mSfGain.size()))
        sfGain = mSfGain[slot];
    return (mVolume[bucket] / 100.0f) * mMasterVolume * sfGain;
}

// ---- MIDI input -------------------------------------------------------------

void FluidSynthEngine::applyChannelState(int origCh, int busChan)
{
    // Make the bucket channel sound like the originating MIDI channel for the
    // note that is about to play (preset + bank), honouring the per-instrument
    // soundfont map. Already-sounding voices keep their captured preset, so
    // this is safe per-voice.
    int prog = mChProgram[origCh];
    const int slot = mProgSf[prog & 0x7F];
    const int bank = mChBankMsb[origCh];
    // Skip the (expensive, lock-contending) program select when this bucket
    // already has exactly this preset: during dense passages the same preset
    // would otherwise be re-selected on every single noteOn.
    if (busChan >= 0 && busChan < BUCKET_COUNT
        && mAppliedSlot[busChan] == slot
        && mAppliedBank[busChan] == bank
        && mAppliedProg[busChan] == prog) {
        return;
    }
    selectPreset(busChan, slot, bank, prog);
    if (busChan >= 0 && busChan < BUCKET_COUNT) {
        mAppliedSlot[busChan] = slot;
        mAppliedBank[busChan] = bank;
        mAppliedProg[busChan] = prog;
    }
}

void FluidSynthEngine::sendNoteOn(int ch, int note, int velocity)
{
    if (!mSynth || note < 0 || note > 127)
        return;
    if (velocity == 0) { sendNoteOff(ch, note, 0); return; }

    InstrumentType t = (ch == 9) ? bucketForDrum(note) : bucketForMelodic(ch);
    int busChan = bucketChannel(t);
    if (ch != 9)
        applyChannelState(ch, busChan);
    fluid_synth_noteon(mSynth, busChan, note, velocity);
}

void FluidSynthEngine::sendNoteOff(int ch, int note, int velocity)
{
    Q_UNUSED(velocity)
    if (!mSynth || note < 0 || note > 127)
        return;
    InstrumentType t = (ch == 9) ? bucketForDrum(note) : bucketForMelodic(ch);
    fluid_synth_noteoff(mSynth, bucketChannel(t), note);
}

void FluidSynthEngine::sendController(int ch, int number, int value)
{
    if (!mSynth || ch < 0 || ch > 15)
        return;

    // CC 126 (Mono On) and CC 127 (Poly On) change FluidSynth's *basic MIDI
    // channel* mode.  This engine redirects a song channel to an internal
    // instrument bucket (and fans channel 9 out to several drum buckets), so
    // those destination channels are not basic MIDI channels.  Forwarding the
    // commands makes FluidSynth reject them and emit warnings, while Poly On
    // is already the normal mode for our bucket voices.  Do not forward these
    // MIDI-mode commands to the internal routing channels.
    if (number == 126 || number == 127)
        return;

    if (number == 0)  mChBankMsb[ch] = value;
    if (number == 32) mChBankLsb[ch] = value;

    if (ch == 9) {
        // percussion controllers affect every drum bucket channel
        for (int t = static_cast<int>(InstrumentType::BassDrum);
             t <= static_cast<int>(InstrumentType::PercussionEtc); t++)
            fluid_synth_cc(mSynth, bucketChannel(static_cast<InstrumentType>(t)), number, value);
    } else {
        InstrumentType t = bucketForMelodic(ch);
        fluid_synth_cc(mSynth, bucketChannel(t), number, value);
    }
}

void FluidSynthEngine::sendProgramChange(int ch, int number)
{
    if (ch < 0 || ch > 15)
        return;
    mChProgram[ch] = number;
    if (ch != 9) {
        mChInst[ch] = MidiHelper::getInstrumentType(number);
    }
}

void FluidSynthEngine::sendPitchBend(int ch, int value)
{
    if (!mSynth || ch < 0 || ch > 15)
        return;
    if (ch == 9) {
        for (int t = static_cast<int>(InstrumentType::BassDrum);
             t <= static_cast<int>(InstrumentType::PercussionEtc); t++)
            fluid_synth_pitch_bend(mSynth, bucketChannel(static_cast<InstrumentType>(t)), value);
    } else {
        InstrumentType t = bucketForMelodic(ch);
        fluid_synth_pitch_bend(mSynth, bucketChannel(t), value);
    }
}

void FluidSynthEngine::sendChannelAftertouch(int ch, int value)
{
    if (!mSynth || ch < 0 || ch > 15 || ch == 9)
        return;
    InstrumentType t = bucketForMelodic(ch);
    fluid_synth_channel_pressure(mSynth, bucketChannel(t), value);
}

void FluidSynthEngine::sendNoteAftertouch(int ch, int note, int value)
{
    if (!mSynth || ch < 0 || ch > 15 || note < 0 || note > 127)
        return;
    InstrumentType t = (ch == 9) ? bucketForDrum(note) : bucketForMelodic(ch);
    fluid_synth_key_pressure(mSynth, bucketChannel(t), note, value);
}

void FluidSynthEngine::sendAllNotesOff()
{
    if (!mSynth)
        return;
    for (int c = 0; c < CHANNEL_COUNT; c++)
        fluid_synth_all_notes_off(mSynth, c);
}

// ---- per-bucket FX ----------------------------------------------------------

void FluidSynthEngine::setBucketFxChain(InstrumentType t, const std::vector<AudioEffect*> &chain)
{
    int b = static_cast<int>(t);
    if (b < 0 || b >= MIX_COUNT)
        return;
    for (AudioEffect *fx : chain)
        if (fx) fx->setSampleRate(mSampleRate);
    // Hold the lock so the audio thread has finished any in-progress use of the
    // old chain before the caller (MidiSynthesizer) may delete a removed effect.
    std::lock_guard<std::mutex> lk(mFxMutex);
    mBucketFx[b] = chain;
}

void FluidSynthEngine::setMasterFxChain(const std::vector<AudioEffect*> &chain)
{
    for (AudioEffect *fx : chain)
        if (fx) fx->setSampleRate(mSampleRate);
    std::lock_guard<std::mutex> lk(mFxMutex);
    mMasterFx = chain;
}

// ---- rendering --------------------------------------------------------------

// A source is heard if it is not muted and (no solo active, or it/its bus is
// soloed). Buses themselves are not solo-gated: their audible members already
// are, and a muted bus silences everything routed through it at mix time.
bool FluidSynthEngine::sourceAudible(int src) const
{
    if (src < 0 || src >= SOURCE_COUNT || mMute[src])
        return false;
    if (!mUseSolo || mSolo[src])
        return true;
    int bus = mBusOf[src];
    return (bus >= 0 && mSolo[SOURCE_COUNT + bus]);
}

void FluidSynthEngine::mixInto(float *dstL, float *dstR, const float *L, const float *R,
                               float g, int speaker, int len)
{
    switch (speaker) {
    case 1:  // left only (mono-sum)
        for (int i = 0; i < len; i++) dstL[i] += (L[i] + R[i]) * 0.5f * g;
        break;
    case 2:  // right only (mono-sum)
        for (int i = 0; i < len; i++) dstR[i] += (L[i] + R[i]) * 0.5f * g;
        break;
    case 3:  // mono centre
        for (int i = 0; i < len; i++) {
            float m = (L[i] + R[i]) * 0.5f * g;
            dstL[i] += m; dstR[i] += m;
        }
        break;
    default: // stereo
        for (int i = 0; i < len; i++) {
            dstL[i] += L[i] * g;
            dstR[i] += R[i] * g;
        }
        break;
    }
}

void FluidSynthEngine::ensureScratch(int len)
{
    if (len <= mScratchLen)
        return;
    const int groups = CHANNEL_COUNT * 2;       // L/R per audio channel
    mGroupData.assign(static_cast<size_t>(groups) * len, 0.0f);
    mGroupPtr.resize(groups);
    for (int i = 0; i < groups; i++)
        mGroupPtr[i] = mGroupData.data() + static_cast<size_t>(i) * len;

    mFxData.assign(static_cast<size_t>(2) * len, 0.0f);
    mFxPtr.resize(2);
    for (int i = 0; i < 2; i++)
        mFxPtr[i] = mFxData.data() + static_cast<size_t>(i) * len;

    mScratchLen = len;
}

void FluidSynthEngine::renderBlock(float *outL, float *outR, int len)
{
    float *dL[1] = { outL };
    float *dR[1] = { outR };
    renderDevices(dL, dR, 1, len);
}

void FluidSynthEngine::renderDevices(float *const *deviceL, float *const *deviceR,
                                     int numDev, int len)
{
    if (numDev < 1)
        return;
    for (int d = 0; d < numDev; d++) {
        std::memset(deviceL[d], 0, sizeof(float) * len);
        std::memset(deviceR[d], 0, sizeof(float) * len);
    }
    if (!mSynth)
        return;

    ensureScratch(len);

    // No active voices: skip the synth render entirely (device buffers are
    // already silent). fluid_synth_process over 48 groups is the dominant
    // idle CPU cost on weak machines. Keep rendering briefly after the last
    // voice dies so FX/reverb tails can ring out.
    if (fluid_synth_get_active_voice_count(mSynth) > 0) {
        mVoiceTailFrames = 22050;   // ~0.5 s at 44.1 kHz
    } else if (mVoiceTailFrames > 0) {
        mVoiceTailFrames -= len;
    } else {
        return;
    }

    // fluid_synth_process() ADDS into the provided buffers; it does not clear
    // them. Since our scratch is reused across blocks, we must zero it first or
    // each block accumulates the previous one (endless note build-up).
    std::memset(mGroupData.data(), 0, sizeof(float) * mGroupData.size());
    std::memset(mFxData.data(), 0, sizeof(float) * mFxData.size());

    fluid_synth_process(mSynth, len,
                        static_cast<int>(mFxPtr.size()), mFxPtr.data(),
                        static_cast<int>(mGroupPtr.size()), mGroupPtr.data());

    // Try-lock the FX chains: if the GUI is mid-edit we simply skip FX for this
    // block (a momentary dry glitch) rather than block the realtime thread.
    std::unique_lock<std::mutex> fxLock(mFxMutex, std::try_to_lock);
    bool doFx = fxLock.owns_lock();

    // Clamp a mix node's device slot into the range this render was given.
    auto devOf = [&](int idx) {
        int d = mDeviceOf[idx];
        return (d >= 0 && d < numDev) ? d : 0;
    };

    // Clear the accumulators of buses that at least one source feeds this block.
    bool busUsed[BUS_COUNT] = { false };
    for (int s = 0; s < SOURCE_COUNT; s++) {
        int bus = mBusOf[s];
        if (bus >= 0)
            busUsed[bus] = true;
    }
    for (int bus = 0; bus < BUS_COUNT; bus++) {
        if (!busUsed[bus])
            continue;
        if (static_cast<int>(mBusL[bus].size()) < len) {
            mBusL[bus].assign(len, 0.0f);
            mBusR[bus].assign(len, 0.0f);
        } else {
            std::memset(mBusL[bus].data(), 0, sizeof(float) * len);
            std::memset(mBusR[bus].data(), 0, sizeof(float) * len);
        }
    }

    // Stage 1: each source -> its bus group (or straight to its device master).
    for (int b = 0; b < SOURCE_COUNT; b++) {
        float *L = mGroupPtr[2 * b];
        float *R = mGroupPtr[2 * b + 1];
        if (!sourceAudible(b))
            continue;
        float sfGain = 1.0f;
        int slot = mBucketSlot[b];
        if (slot >= 0 && slot < static_cast<int>(mSfGain.size()))
            sfGain = mSfGain[slot];
        float g = (mVolume[b] / 100.0f) * sfGain;
        if (g <= 0.0f)
            continue;
        // Per-source insert FX chain (in place on this source's stereo signal).
        if (doFx)
            for (AudioEffect *fx : mBucketFx[b])
                if (fx && fx->effectActive())
                    fx->processBlock(L, R, len);
        int bus = mBusOf[b];
        if (bus < 0) {
            int d = devOf(b);
            mixInto(deviceL[d], deviceR[d], L, R, g * mMasterVolume, mSpeaker[b], len);
        } else {
            mixInto(mBusL[bus].data(), mBusR[bus].data(), L, R, g, mSpeaker[b], len);
        }
    }

    // Stage 2: each used bus -> its device master (bus FX, volume/mute + speaker).
    for (int bus = 0; bus < BUS_COUNT; bus++) {
        if (!busUsed[bus])
            continue;
        int idx = SOURCE_COUNT + bus;   // bus group's mix-state index (42..57)
        if (mMute[idx])
            continue;                    // a muted bus silences all its members
        float *L = mBusL[bus].data();
        float *R = mBusR[bus].data();
        if (doFx)
            for (AudioEffect *fx : mBucketFx[idx])
                if (fx && fx->effectActive())
                    fx->processBlock(L, R, len);
        float g = (mVolume[idx] / 100.0f) * mMasterVolume;
        int d = devOf(idx);
        mixInto(deviceL[d], deviceR[d], L, R, g, mSpeaker[idx], len);
    }

    // Master insert FX (mixer-level EQ / chorus / reverb) — primary device only,
    // matching BASS where the master FX live on mixer[0].
    if (doFx)
        for (AudioEffect *fx : mMasterFx)
            if (fx && fx->effectActive())
                fx->processBlock(deviceL[0], deviceR[0], len);
}

// Primary driver callback (device slot 0): renders every device mix, writes
// slot 0 to the driver output, and pushes slots 1.. into their ring buffers.
int FluidSynthEngine::audioCallback(void *data, int len, int nfx, float **fx,
                                    int nout, float **out)
{
    Q_UNUSED(nfx) Q_UNUSED(fx)
    DevCtx *ctx = static_cast<DevCtx *>(data);
    FluidSynthEngine *self = ctx->self;

    // Optional render-deadline stats (LYRICBOX_AUDIO_STATS=1): "over" counts
    // blocks whose render took >90% of the block's playback duration — those
    // are the ones that become audible crackle on weak CPUs.
    static const bool stats = std::getenv("LYRICBOX_AUDIO_STATS") != nullptr;
    static long stBlocks = 0, stOver = 0, stFrames = 0;
    static double stSumMs = 0.0, stMaxMs = 0.0;
    static int stVoicesMax = 0;
    const auto stT0 = stats ? std::chrono::steady_clock::now()
                            : std::chrono::steady_clock::time_point{};
    for (int c = 0; c < nout; c++)
        std::memset(out[c], 0, sizeof(float) * len);

    const int n = self->mNumDevices;
    float *dL[MAX_DEVICES], *dR[MAX_DEVICES];
    dL[0] = out[0];
    dR[0] = (nout > 1) ? out[1] : out[0];
    for (int s = 1; s < n; s++) {
        if (static_cast<int>(self->mDevMixL[s].size()) < len) {
            self->mDevMixL[s].assign(len, 0.0f);
            self->mDevMixR[s].assign(len, 0.0f);
        }
        dL[s] = self->mDevMixL[s].data();
        dR[s] = self->mDevMixR[s].data();
    }

    self->renderDevices(dL, dR, n, len);

    if (stats) {
        const double ms = std::chrono::duration<double, std::milli>(
                              std::chrono::steady_clock::now() - stT0).count();
        const double budget = len * 1000.0 / 44100.0;
        stBlocks++;
        if (ms > budget * 0.9) stOver++;
        stSumMs += ms;
        if (ms > stMaxMs) stMaxMs = ms;
        if (self->mSynth) {
            int vc = fluid_synth_get_active_voice_count(self->mSynth);
            if (vc > stVoicesMax) stVoicesMax = vc;
        }
        stFrames += len;
        if (stFrames >= 44100 * 2) {
            std::fprintf(stderr,
                         "[audiostats] blocks=%ld over=%ld max=%.2fms avg=%.3fms budget=%.2fms voicesMax=%d\n",
                         stBlocks, stOver, stMaxMs,
                         stBlocks ? stSumMs / stBlocks : 0.0, budget, stVoicesMax);
            std::fflush(stderr);
            stBlocks = stOver = stFrames = 0;
            stSumMs = stMaxMs = 0.0;
            stVoicesMax = 0;
        }
    }

    // Push each secondary device's stereo mix (interleaved) into its ring buffer.
    for (int s = 1; s < n; s++) {
        Ring &rb = self->mRing[s];
        const size_t cap = rb.buf.size();
        if (cap == 0)
            continue;
        const size_t need = static_cast<size_t>(len) * 2;
        size_t w = rb.w.load(std::memory_order_relaxed);
        size_t r = rb.r.load(std::memory_order_acquire);
        if (cap - (w - r) < need)
            continue;   // ring full (secondary stalled): drop this block
        for (int i = 0; i < len; i++) {
            rb.buf[(w + 2 * i)     % cap] = self->mDevMixL[s][i];
            rb.buf[(w + 2 * i + 1) % cap] = self->mDevMixR[s][i];
        }
        rb.w.store(w + need, std::memory_order_release);
    }
    return 0; // FLUID_OK
}

// Secondary driver callback (device slot >= 1): pops its ring buffer; on
// underflow (clock drift / primary stall) it outputs what is available + silence.
int FluidSynthEngine::deviceCallback(void *data, int len, int nfx, float **fx,
                                     int nout, float **out)
{
    Q_UNUSED(nfx) Q_UNUSED(fx)
    DevCtx *ctx = static_cast<DevCtx *>(data);
    FluidSynthEngine *self = ctx->self;
    float *L = out[0];
    float *R = (nout > 1) ? out[1] : out[0];
    std::memset(L, 0, sizeof(float) * len);
    if (nout > 1) std::memset(R, 0, sizeof(float) * len);

    Ring &rb = self->mRing[ctx->slot];
    const size_t cap = rb.buf.size();
    if (cap == 0)
        return 0;
    size_t r = rb.r.load(std::memory_order_relaxed);
    size_t w = rb.w.load(std::memory_order_acquire);
    size_t avail = (w - r) / 2;                       // available stereo frames
    size_t take = avail < (size_t)len ? avail : (size_t)len;
    for (size_t i = 0; i < take; i++) {
        L[i] = rb.buf[(r + 2 * i)     % cap];
        R[i] = rb.buf[(r + 2 * i + 1) % cap];
    }
    rb.r.store(r + take * 2, std::memory_order_release);
    return 0; // FLUID_OK
}
