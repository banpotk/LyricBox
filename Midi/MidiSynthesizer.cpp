#include "MidiSynthesizer.h"

#include "BASSFX/AutoWahFX.h"
#include "BASSFX/ChorusFX.h"
#include "BASSFX/CompressorFX.h"
#include "BASSFX/DistortionFX.h"
#include "BASSFX/EchoFX.h"
#include "BASSFX/Equalizer15BandFX.h"
#include "BASSFX/ReverbFX.h"

#include <cstring>
#include <QDebug>
#include <QFile>
#include <QProcess>
#include "Midi/Lv2Host.h"
#include "Midi/Lv2Fx.h"
#include "Midi/LadspaHost.h"
#include "Midi/LadspaFx.h"
#include "BASSFX/PluginFX.h"

QMap<int, QString> MidiSynthesizer::outDevices;
QMap<int, QString> MidiSynthesizer::outDeviceSinks;

MidiSynthesizer::MidiSynthesizer(QObject *parent) : QObject(parent)
{   
    timer.setInterval(8 * 60000);
    timer.start();

    connect(&timer, SIGNAL(timeout()), this, SLOT(compactSoundfont()));

    // create mixers (one per output device)
    for (int i = 0; i < outDevices.size(); ++i)
    {
        MixerHandle mixer;
        mixer.handle = 0;

        mixer.eq = new Equalizer31BandFX(0, 1);
        mixer.chorus = new Chorus2FX(0, 2);
        mixer.reverb = new Reverb2FX(0, 3);

        mixers.append(mixer);
    }

    QList<int> iSF, dSF;
    for (int i=0; i<128; i++) {
        iSF.append(0);
    }

    for (int i=0; i<16; i++) {
        dSF.append(0);
    }

    for (int i = 0; i < SF_PRESET_COUNT; i++) {
        instmSf.append(iSF);
        drumSf.append(dSF);
    }



    // Map inst
    for (int i=0; i<HANDLE_STREAM_COUNT; i++)
    {
        InstrumentType t = static_cast<InstrumentType>(i);
        Instrument im;
        im.type = t;
        im.mute = false;
        im.solo = false;
        im.enable = true;
        im.volume = 50;
        im.bus = -1;
        im.device = 0;
        im.speaker = SpeakerType::Default;

        instMap[t] = im;

        handles[t] = 0;
    }

    for (int i=0; i<16; i++)
    {
        chInstType[i] = InstrumentType::Piano;
    }
    chInstType[9] = InstrumentType::PercussionEtc;

    fluid = new FluidSynthEngine();
}

MidiSynthesizer::~MidiSynthesizer()
{
    timer.stop();

    if (openned)
        close();

    delete fluid;
    fluid = nullptr;

    // Free soundfont
    synth_HSOUNDFONT.clear();

    // free instruments fx
    for (Instrument inst : instMap.values())
    {
        for (FX *fx : inst.FXs)
            delete fx;
    }


    // free mixer fx
    for (MixerHandle mixer : mixers)
    {
        delete mixer.eq;
        delete mixer.reverb;
        delete mixer.chorus;
    }
    mixers.clear();

    // --------------

    instMap.clear();

    sfFiles.clear();
    instmSf.clear();
    drumSf.clear();
}

bool MidiSynthesizer::open()
{
    if (openned)
        return true;

    openned = true;

    fluid->open();
    // close() discards the soundfonts with the old synth; reload them so
    // reopen (e.g. toggling SynthBuffer) doesn't go silent.
    for (const QString &sf : sfFiles)
        fluid->addSoundfont(sf);
    fluid->setMasterVolume(synth_volume);
    for (int i = 0; i < HANDLE_STREAM_COUNT; i++) {
        InstrumentType t = static_cast<InstrumentType>(i);
        fluid->setVolume(t, instMap[t].volume);
        fluid->setMute(t, instMap[t].mute);
        fluid->setSolo(t, instMap[t].solo);
        fluid->setSpeaker(t, instMap[t].speaker);
    }
    // Re-apply bus-group routing for every source bucket (melodic/drum).
    for (int i = 0; i < HANDLE_BUS_START; i++) {
        InstrumentType t = static_cast<InstrumentType>(i);
        fluid->setBucketBus(t, instMap[t].bus);
    }
    // Map per-channel device indices to engine output slots (opens extra drivers
    // only for sinks actually in use); must run before the driver starts.
    rebuildDeviceRouting();
    setSoundfontPresets(sfPreset);   // push the per-instrument soundfont map
    for (int i = 0; i < HANDLE_STREAM_COUNT; i++)
        pushFxChain(static_cast<InstrumentType>(i));   // sync any pre-existing FX chains
    if (!mixers.isEmpty()) {                            // master EQ / chorus / reverb
        std::vector<AudioEffect*> master;
        master.push_back(static_cast<AudioEffect*>(mixers[0].eq));
        master.push_back(static_cast<AudioEffect*>(mixers[0].chorus));
        master.push_back(static_cast<AudioEffect*>(mixers[0].reverb));
        fluid->setMasterFxChain(master);
    }
    return true;
}

void MidiSynthesizer::close()
{
    if (!openned)
        return;

    fluid->close();
    openned = false;
    return;
}

int MidiSynthesizer::defaultDevice()
{
    return defaultDev;
}

bool MidiSynthesizer::setDefaultDevice(int dv)
{
    // dv is a 1-based index into audioDevices() (0 = "No sound"). Route the
    // engine to the matching PulseAudio sink; empty name = default device.
    if (dv < 0 || dv >= outDeviceSinks.size())
        return false;
    defaultDev = dv;
    // The primary sink (slot 0) is derived from defaultDev, so recompute the
    // whole device routing rather than just slot 0.
    if (fluid)
        rebuildDeviceRouting();
    return true;
}

void MidiSynthesizer::setVolume(float vol)
{
    synth_volume = vol;
    fluid->setMasterVolume(vol);
    return;
}

bool MidiSynthesizer::addSoundfont(const QString &sfFile)
{
    if (!fluid->isOpened())
        fluid->open();
    if (!fluid->addSoundfont(sfFile))
        return false;
    sfFiles.append(sfFile);
    return true;
}

void MidiSynthesizer::removeSoundfont(int sfIndex)
{
    if (sfIndex < 0 || sfIndex >= sfFiles.count())
        return;
    fluid->removeSoundfont(sfIndex);
    sfFiles.removeAt(sfIndex);

    for (int presetIndex = 0; presetIndex < SF_PRESET_COUNT; presetIndex++) {
        QList<int> instSfMap = instmSf[presetIndex];
        QList<int> drumSfMap = drumSf[presetIndex];

        for (int i=0; i<instSfMap.count(); i++)
        {
            if (instSfMap[i] == sfIndex)
                instSfMap[i] = 0;
            else if (instSfMap[i] > sfIndex)
                instSfMap[i] = instSfMap[i] - 1;
        }

        for (int i=0; i<drumSfMap.count(); i++)
        {
            if (drumSfMap[i] == sfIndex)
                drumSfMap[i] = 0;
            else if (drumSfMap[i] > sfIndex)
                drumSfMap[i] = drumSfMap[i] - 1;
        }

        setMapSoundfontIndex(presetIndex, instSfMap, drumSfMap);
    }
}

void MidiSynthesizer::swapSoundfont(int sfIndex, int toIndex)
{
    // อ้างอิงลำดับจากรายการไฟล์จริง (เดิมเช็คกับ synth_HSOUNDFONT ซึ่งเป็นรายการแฮนเดิลเก่า
    // ที่ระบบ FluidSynth ไม่เคยเติม ทำให้ฟังก์ชันนี้คืนค่าทันทีและสลับไม่เคยเกิดขึ้นจริง)
    if (sfIndex < 0 || sfIndex >= sfFiles.count())
        return;

    if (toIndex < 0 || toIndex >= sfFiles.count())
        return;

    if (sfIndex == toIndex)
        return;

    sfFiles.swapItemsAt(sfIndex, toIndex);

    // สลับลำดับในเอนจินด้วย: ตัวที่อยู่บนสุด (slot 0) จะกลายเป็นตัวหลักทันที
    if (fluid)
        fluid->swapSoundfonts(sfIndex, toIndex);

    for (int presetIndex = 0; presetIndex < SF_PRESET_COUNT; presetIndex++) {
        QList<int> instSfMap = instmSf[presetIndex];
        QList<int> drumSfMap = drumSf[presetIndex];

        // ค่า 0 หมายถึง "ใช้ตัวแรกสุด" (บทบาทหลัก) ไม่ผูกกับไฟล์ใดไฟล์หนึ่ง จึงคง 0 ไว้เสมอ
        // ค่าอื่นสลับตำแหน่งกันตรง ๆ ตามไฟล์ที่ย้าย
        auto remap = [](int v, int a, int b) {
            if (v == 0)
                return 0;
            if (v == a)
                return b;
            if (v == b)
                return a;
            return v;
        };
        for (int i=0; i<instSfMap.count(); i++)
            instSfMap[i] = remap(instSfMap[i], sfIndex, toIndex);
        for (int i=0; i<drumSfMap.count(); i++)
            drumSfMap[i] = remap(drumSfMap[i], sfIndex, toIndex);

        setMapSoundfontIndex(presetIndex, instSfMap, drumSfMap);
    }
}

float MidiSynthesizer::soundfontVolume(int sfIndex)
{
    // เดิมคืน -1 เสมอ (stub ของระบบ BASS เก่า อ้างรายการแฮนเดิลที่ว่างเปล่า)
    // ทำให้ค่าที่บันทึกใน Settings เพี้ยนเป็น -100 ทุกครั้ง
    if (sfIndex < 0 || sfIndex >= sfFiles.count() || !fluid)
        return 1.0f;

    return fluid->soundfontGain(sfIndex);
}

void MidiSynthesizer::setSoundfontVolume(int sfIndex, float sfvl)
{
    if (sfIndex < 0 || sfIndex >= sfFiles.count())
        return;
    fluid->setSoundfontGain(sfIndex, sfvl);
    return;
}

void MidiSynthesizer::setLoadAllSoundfont(bool loadAll)
{
    if (loadAll == sfLoadAll)
        return;

    sfLoadAll = loadAll;

}

void MidiSynthesizer::setBufferMs(int ms)
{
    fluid->setBufferMs(ms);
}

int MidiSynthesizer::bufferMs()
{
    return fluid->bufferMs();
}

void MidiSynthesizer::setEngineProfile(EngineProfile p)
{
    fluid->setEngineProfile(p);
}

MidiSynthesizer::EngineProfile MidiSynthesizer::engineProfile()
{
    return fluid->engineProfile();
}

void MidiSynthesizer::setPerformanceMode(bool on)
{
    fluid->setPerformanceMode(on);
}

bool MidiSynthesizer::performanceMode()
{
    return fluid->performanceMode();
}

void MidiSynthesizer::setAdvancedSettings(const QMap<QString, QString> &values)
{
    fluid->setAdvancedSettings(values);
}

QMap<QString, QString> MidiSynthesizer::advancedSettings()
{
    return fluid->advancedSettings();
}

bool MidiSynthesizer::setMapSoundfontIndex(int presetIndex, QList<int> intrumentSfIndex, QList<int> drumSfIndex)
{
    instmSf[presetIndex].clear();
    drumSf[presetIndex].clear();
    instmSf[presetIndex] = intrumentSfIndex;
    drumSf[presetIndex] = drumSfIndex;

    int sfCount = sfFiles.count();

    if (intrumentSfIndex.count() < 128 || sfCount == 0 || !openned)
        return false;

    if (this->sfPreset == presetIndex) {
        setSoundfontPresets(presetIndex);
    }


    return true;
}

void MidiSynthesizer::setSoundfontPresets(int presetIndex)
{
    if (presetIndex < 0 || presetIndex >= SF_PRESET_COUNT)
        return;

    this->sfPreset = presetIndex;

    fluid->setSoundfontMap(instmSf[presetIndex], drumSf[presetIndex]);
    return;
}

void MidiSynthesizer::sendNoteOff(int ch, int note, int velocity)
{
    if (note < 0 || note > 127)
        return;

    fluid->sendNoteOff(ch, note, velocity);
    return;
}

void MidiSynthesizer::sendNoteOn(int ch, int note, int velocity)
{
    if (note < 0 || note > 127)
        return;

    {
        InstrumentType t = (ch == 9) ? MidiHelper::getInstrumentDrumType(note)
                                     : chInstType[ch];
        fluid->sendNoteOn(ch, note, velocity);
        emit noteOnSended(t, instMap[t].bus, ch, note, velocity);
    }
    return;
}

void MidiSynthesizer::sendNoteAftertouch(int ch, int note, int value)
{
    if (note < 0 || note > 127)
        return;

    fluid->sendNoteAftertouch(ch, note, value);
    return;
}

void MidiSynthesizer::sendController(int ch, int number, int value)
{
    fluid->sendController(ch, number, value);
    return;
}

void MidiSynthesizer::sendProgramChange(int ch, int number)
{
    fluid->sendProgramChange(ch, number);
    if (ch != 9)
        chInstType[ch] = MidiHelper::getInstrumentType(number);
    return;
}

void MidiSynthesizer::sendChannelAftertouch(int ch, int value)
{
    fluid->sendChannelAftertouch(ch, value);
    return;
}

void MidiSynthesizer::sendPitchBend(int ch, int value)
{
    fluid->sendPitchBend(ch, value);
    return;
}

void MidiSynthesizer::sendAllNotesOff(int ch)
{
    fluid->sendController(ch, 123, 0); // All Notes Off
    return;
}

void MidiSynthesizer::sendAllNotesOff()
{
    for (int i=0; i<16; i++) {
        sendAllNotesOff(i);
    }
}

void MidiSynthesizer::sendResetAllControllers(int ch)
{
    fluid->sendController(ch, 121, 0); // Reset All Controllers
    return;
}

void MidiSynthesizer::sendResetAllControllers()
{
    for (int i=0; i<16; i++) {
        sendResetAllControllers(i);
    }
}

int MidiSynthesizer::device(InstrumentType t)
{
    return instMap[t].device;
}

int MidiSynthesizer::busGroup(InstrumentType t)
{
    return instMap[t].bus;
}

int MidiSynthesizer::volume(InstrumentType t)
{
    return instMap[t].volume;
}

bool MidiSynthesizer::isMute(InstrumentType t)
{
    return instMap[t].mute;
}

bool MidiSynthesizer::isSolo(InstrumentType t)
{
    return instMap[t].solo;
}

SpeakerType MidiSynthesizer::speaker(InstrumentType t)
{
    return instMap[t].speaker;
}

void MidiSynthesizer::setDevice(InstrumentType t, int device)
{
    if (device < 0 || device >= audioDevices().count())
        return;

    if (t < InstrumentType::BusGroup1 && instMap[t].bus != -1)
        return;

    instMap[t].device = device;

    if (fluid)
        rebuildDeviceRouting();
    return;

    if (!openned)
        return;

    if (t < InstrumentType::BusGroup1 && instMap[t].bus != -1)
        return;

}

void MidiSynthesizer::setBusGroup(InstrumentType t, int group)
{
    if (t >= InstrumentType::BusGroup1)
        return;

    instMap[t].bus = group;

    if (fluid)
        fluid->setBucketBus(t, group);
    return;

    if (!openned)
        return;

}

void MidiSynthesizer::setVolume(InstrumentType t, int volume)
{
    if (volume > 100)
        instMap[t].volume = 100;
    else if (volume < 0)
        instMap[t].volume = 0;
    else
        instMap[t].volume = volume;

    fluid->setVolume(t, instMap[t].volume);
    return;
}

void MidiSynthesizer::setMute(InstrumentType t, bool m)
{
    instMap[t].mute = m;
    calculateEnable();

    fluid->setMute(t, m);
    return;
}

void MidiSynthesizer::setSolo(InstrumentType t, bool s)
{
    instMap[t].solo = s;

    bool us = false;

    for (const Instrument &im : instMap.values()) {
        if (im.solo) {
            us = true;
            break;
        }
    }
    useSolo = us;

    calculateEnable();

    fluid->setSolo(t, s);
    return;
}

void MidiSynthesizer::setSpeaker(InstrumentType t, SpeakerType speaker)
{
    if (t >= InstrumentType::BusGroup1)
        return;

    instMap[t].speaker = speaker;

    if (!openned)
        return;

    fluid->setSpeaker(t, speaker);
    return;
}

QStringList MidiSynthesizer::audioDevices()
{
    return QStringList(outDevices.values());
}

void MidiSynthesizer::audioDevices(const QMap<int, QString> &devices)
{
    outDevices = devices;
}

int MidiSynthesizer::enumerateAudioDevices()
{
    QMap<int, QString> dvs;      // index -> friendly name (Description)
    QMap<int, QString> sinks;    // index -> pulse sink node name (Name)

    // index 0 mirrors BASS's "No sound" device (the UI skips it in the combo).
    dvs[0]   = QStringLiteral("No sound");
    sinks[0] = QString();

    // `pactl list sinks` gives us both the node Name (for routing) and the
    // human Description (for the combo). Parsed synchronously at startup.
    QProcess p;
    p.start(QStringLiteral("pactl"), {QStringLiteral("list"), QStringLiteral("sinks")});
    p.waitForFinished(3000);
    const QString out = QString::fromUtf8(p.readAllStandardOutput());

    int idx = 1;
    QString pendingName;
    const QStringList lines = out.split(QLatin1Char('\n'));
    for (const QString &raw : lines) {
        const QString line = raw.trimmed();
        if (line.startsWith(QLatin1String("Name:"))) {
            pendingName = line.mid(5).trimmed();
        } else if (line.startsWith(QLatin1String("Description:"))) {
            const QString desc = line.mid(12).trimmed();
            if (!pendingName.isEmpty()) {
                sinks[idx] = pendingName;
                dvs[idx]   = desc.isEmpty() ? pendingName : desc;
                idx++;
                pendingName.clear();
            }
        }
    }

    outDevices     = dvs;
    outDeviceSinks = sinks;

    // Pick the system default sink as the initial selection (index >= 1).
    QProcess pd;
    pd.start(QStringLiteral("pactl"), {QStringLiteral("get-default-sink")});
    pd.waitForFinished(3000);
    const QString defSink = QString::fromUtf8(pd.readAllStandardOutput()).trimmed();
    for (auto it = sinks.cbegin(); it != sinks.cend(); ++it) {
        if (it.key() >= 1 && it.value() == defSink)
            return it.key();
    }
    return sinks.size() > 1 ? 1 : 0;
}

bool MidiSynthesizer::isSoundFontFile(const QString &sfile)
{
    bool result = true;

    // No BASS on Linux; accept by extension (FluidSynth validates on load).
    const QString s = sfile.toLower();
    result = s.endsWith(".sf2") || s.endsWith(".sf3");

    return result;
}

QList<Equalizer31BandFX *> MidiSynthesizer::equalizer31BandFXs()
{
    QList<Equalizer31BandFX *> eqs;

    for (MixerHandle mix : mixers)
        eqs.append(mix.eq);

    return eqs;
}

QList<Reverb2FX *> MidiSynthesizer::reverbFXs()
{
    QList<Reverb2FX *> rvs;

    for (MixerHandle mix : mixers)
        rvs.append(mix.reverb);

    return rvs;
}

QList<Chorus2FX *> MidiSynthesizer::chorusFXs()
{
    QList<Chorus2FX *> chs;

    for (MixerHandle mix : mixers)
        chs.append(mix.chorus);

    return chs;
}

void MidiSynthesizer::setUseFXRC(bool use)
{
    if (use == useFX)
        return;

    useFX = use;

}

HSTREAM MidiSynthesizer::getChannelHandle(InstrumentType type)
{
    return handles[type];
}

FX *MidiSynthesizer::addFX(InstrumentType type, DWORD uid)
{
    FX *fx = nullptr;

    if (uid < BUILTIN_FX_COUNT)
    {
        FXType fxType = static_cast<FXType>(uid);
        switch (fxType) {
        case FXType::AutoWah:
            fx = new AutoWahFX(handles[type], instMap[type].FXs.count());
            break;
        case FXType::Chorus:
            fx = new ChorusFX(handles[type], instMap[type].FXs.count());
            break;
        case FXType::Compressor:
            fx = new CompressorFX(handles[type], instMap[type].FXs.count());
            break;
        case FXType::Distortion:
            fx = new DistortionFX(handles[type], instMap[type].FXs.count());
            break;
        case FXType::Echo:
            fx = new EchoFX(handles[type], instMap[type].FXs.count());
            break;
        case FXType::EQ15Band:
            fx = new Equalizer15BandFX(handles[type], instMap[type].FXs.count());
            break;
        case FXType::EQ31Band:
            fx = new Equalizer31BandFX(handles[type], instMap[type].FXs.count());
            break;
        case FXType::Reverb:
            fx = new ReverbFX(handles[type], instMap[type].FXs.count());
            break;
        default:
            break;   // non-builtin types (VST/Plugin/Chorus2/Reverb2) handled below
        }
    }
    else
    {
        // LADSPA/LV2 plugin effect
        // ตรวจสอบก่อนใช้: ไม่พบปลั๊กอิน/โหลดไม่ได้ -> fx ยังเป็น nullptr
        // (ไม่ถูกต่อเข้าเอฟเฟกต์เชน โปรแกรมทำงานต่อปกติ แค่เอฟเฟกต์นี้หายไป)
        if (_pluginList.contains(uid)) {
            const PluginNamePath &e = _pluginList[uid];
            PluginEffect *pe = e.isLv2
                ? static_cast<PluginEffect*>(Lv2Host::instance().createFx(e.id, 44100.0))
                : static_cast<PluginEffect*>(LadspaHost::instance().createFx(e.id, 44100.0));
            if (pe)
                fx = new PluginFX(pe, uid, e.id, instMap[type].FXs.count());
            else
                qWarning() << "LyricBox: โหลดปลั๊กอินเอฟเฟกต์ไม่สำเร็จ (ไม่พบหรือสร้างอินสแตนซ์ไม่ได้):" << e.id;
        }
    }

    if (fx != nullptr)
    {
        fx->setBypass(false);
        instMap[type].FXs.append(fx);
        pushFxChain(type);
    }

    return fx;
}

void MidiSynthesizer::scanPlugins()
{
    _pluginList.clear();
    uint uid = 1000;   // >= BUILTIN_FX_COUNT; distinct from any VST id
    for (const LadspaPluginInfo &p : LadspaHost::instance().effectPlugins()) {
        PluginNamePath e; e.uid = uid; e.id = p.id;
        e.name = "[LADSPA] " + p.name; e.isLv2 = false;
        _pluginList.insert(uid++, e);
    }
    for (const Lv2PluginInfo &p : Lv2Host::instance().effectPlugins()) {
        PluginNamePath e; e.uid = uid; e.id = p.uri;
        e.name = "[LV2] " + p.name; e.isLv2 = true;
        _pluginList.insert(uid++, e);
    }
    qInfo() << "LyricBox: สแกนปลั๊กอินพบ LADSPA effects =" << LadspaHost::instance().effectPlugins().size()
            << ", LV2 effects =" << Lv2Host::instance().effectPlugins().size();
}

uint MidiSynthesizer::pluginUidForId(const QString &id) const
{
    for (auto it = _pluginList.cbegin(); it != _pluginList.cend(); ++it)
        if (it.value().id == id)
            return it.key();
    return 0;
}

bool MidiSynthesizer::hasLadspaPlugins() const
{
    for (const PluginNamePath &e : _pluginList)
        if (!e.isLv2)
            return true;
    return false;
}

bool MidiSynthesizer::hasLv2Plugins() const
{
    for (const PluginNamePath &e : _pluginList)
        if (e.isLv2)
            return true;
    return false;
}

void MidiSynthesizer::pushFxChain(InstrumentType t)
{
    std::vector<AudioEffect*> chain;
    for (FX *fx : instMap[t].FXs)
        chain.push_back(static_cast<AudioEffect*>(fx));
    fluid->setBucketFxChain(t, chain);
}

// Translate the app's per-channel device *indices* (into outDeviceSinks, where
// index 0 == the primary/default output) into the engine's compact device
// *slots* (slot 0 = primary; only sinks actually referenced get their own
// slot). Then push each channel/bus to its slot. Called on any device change
// and at open(). Recomputed wholesale since device changes are rare.
void MidiSynthesizer::rebuildDeviceRouting()
{
    const QString primary = outDeviceSinks.value(defaultDev);

    QStringList slotSinks;            // slot -> sink node name
    slotSinks << primary;             // slot 0 = primary output
    QMap<QString, int> slotOfSink;
    if (!primary.isEmpty())
        slotOfSink.insert(primary, 0);

    auto slotForIndex = [&](int appIdx) -> int {
        // appIdx 0 (or invalid/empty sink) routes to the primary output (slot 0).
        QString sink = (appIdx <= 0) ? primary : outDeviceSinks.value(appIdx);
        if (sink.isEmpty() || sink == primary)
            return 0;
        auto it = slotOfSink.find(sink);
        if (it != slotOfSink.end())
            return it.value();
        if (slotSinks.size() >= FluidSynthEngine::MAX_DEVICES)
            return 0;                 // out of slots: fall back to the primary
        int slot = slotSinks.size();
        slotSinks << sink;
        slotOfSink.insert(sink, slot);
        return slot;
    };

    // Assign slots for every source/bus (buses + directly-routed sources matter;
    // a source inside a bus follows the bus, but setting it is harmless).
    QVector<int> slotOf(HANDLE_STREAM_COUNT, 0);
    for (int i = 0; i < HANDLE_STREAM_COUNT; i++)
        slotOf[i] = slotForIndex(instMap[static_cast<InstrumentType>(i)].device);

    fluid->setOutputDevices(slotSinks);     // (re)opens drivers if running
    for (int i = 0; i < HANDLE_STREAM_COUNT; i++)
        fluid->setBucketDevice(static_cast<InstrumentType>(i), slotOf[i]);
}

bool MidiSynthesizer::removeFX(InstrumentType type, int fxIndex)
{
    if (fxIndex >= instMap[type].FXs.count())
        return false;

    // Detach from the engine (blocks until the audio thread is done with the
    // chain) BEFORE deleting, so a removed effect is never used after free.
    FX *rem = instMap[type].FXs.takeAt(fxIndex);
    pushFxChain(type);
    delete rem;
    return true;

    delete instMap[type].FXs.takeAt(fxIndex);

    return true;
}

void MidiSynthesizer::setFXBypass(InstrumentType type, int fxIndex, bool state)
{

    if (fxIndex >= instMap[type].FXs.count())
        return;

    instMap[type].FXs[fxIndex]->setBypass(state);
}

QList<uint> MidiSynthesizer::fxUids(InstrumentType type)
{
    QList<uint> uids;

    for (FX *fx : instMap[type].FXs)
        uids.append(fx->uids());

    return uids;
}

QList<bool> MidiSynthesizer::fxBypass(InstrumentType type)
{
    QList<bool> bypass;

    for (FX *fx : instMap[type].FXs)
        bypass.append(fx->isBypass());

    return bypass;
}

QList<int> MidiSynthesizer::fxProgram(InstrumentType type)
{
    QList<int> programs;

    for (FX *fx : instMap[type].FXs)
        programs.append(fx->program());

    return programs;
}

QList<QByteArray> MidiSynthesizer::fxChunks(InstrumentType type)
{
    QList<QByteArray> chunks;

    for (FX *fx : instMap[type].FXs)
        chunks.append(fx->chunk());

    return chunks;
}

QList<QList<float> > MidiSynthesizer::fxParams(InstrumentType type)
{
    QList<QList<float>> params;

    for (FX *fx : instMap[type].FXs)
        params.append(fx->params());

    return params;
}


void MidiSynthesizer::compactSoundfont()
{
    return;
}

DWORD MidiSynthesizer::createStream(InstrumentType t)
{
    // FluidSynth backend has no BASS streams; never called on Linux.
    (void)t;
    return 0;
}

void MidiSynthesizer::sendToAllMidiStream(int ch, DWORD eventType, DWORD param)
{
    (void)ch; (void)eventType; (void)param;
}

void MidiSynthesizer::setSfToStream()
{

    // Reset map intrument sf
    /*
    instmSf.clear();
    drumSf.clear();
    for (int i=0; i<128; i++) {
        instmSf.append(0);
    }
    for (int i=0; i<16; i++) {
        drumSf.append(0);
    }
    */
}

void MidiSynthesizer::calculateEnable()
{
    for (Instrument i : instMap.values()) {
        //Instrument i = im.second;
        if (useSolo) {
            if (i.mute)
                instMap[i.type].enable = false;
            else if (i.solo)
                instMap[i.type].enable = true;
            else
                instMap[i.type].enable = false;
        }
        else {
            if (i.mute)
                instMap[i.type].enable = false;
            else
                instMap[i.type].enable = true;
        }
    }
}

HSTREAM MidiSynthesizer::getDrumHandleFromNote(int drumNote)
{
    switch (drumNote) {

    // Bass drum
    case 35:
    case 36:
        return handles[InstrumentType::BassDrum];

    // snare
    case 38:
    case 40:
        return handles[InstrumentType::Snare];

    // Side Stick/Rimshot
    case 37:
        return handles[InstrumentType::SideStick];

    // Low Tom
    case 41:
    case 43:
        return handles[InstrumentType::LowTom];

    // Mid Tom
    case 45:
    case 47:
        return handles[InstrumentType::MidTom];

    // High Tom
    case 48:
    case 50:
        return handles[InstrumentType::HighTom];

    // Hi-hat
    case 42:
    case 44:
    case 46:
        return handles[InstrumentType::Hihat];

    // Cowbell
    case 56:
        return handles[InstrumentType::Cowbell];

    // Crash Cymbal ( 55 = Splash Cymbal )
    case 49:
    case 52:
    case 55:
    case 57:
        return handles[InstrumentType::CrashCymbal];

    // Ride Cymbal
    case 51:
    case 59:
        return handles[InstrumentType::RideCymbal];

    // Bongo
    case 60:
    case 61:
        return handles[InstrumentType::Bongo];

    // Conga
    case 62:
    case 63:
    case 64:
        return handles[InstrumentType::Conga];

    // Timbale
    case 65:
    case 66:
        return handles[InstrumentType::Timbale];

    // ฉิ่ง
    case 80:
    case 81:
        return handles[InstrumentType::SmallCupShapedCymbals];

    // ฉาบ
    case 82:
    case 83:
        return handles[InstrumentType::ThaiChap];

    default:
        return handles[InstrumentType::PercussionEtc];
    }
}
