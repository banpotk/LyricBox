#ifndef MIDISYNTHESIZER_H
#define MIDISYNTHESIZER_H

#include <QObject>
#include <QMap>
#include <QTimer>

#include "Midi/BassTypes.h"

#include "Midi/MidiHelper.h"
#include "Midi/FluidSynthEngine.h"
#include "BASSFX/FX.h"
#include "BASSFX/Equalizer31BandFX.h"
#include "BASSFX/Chorus2FX.h"
#include "BASSFX/Reverb2FX.h"

#define SF_PRESET_COUNT 11

typedef struct
{
    DWORD handle;
    Equalizer31BandFX *eq;
    Chorus2FX *chorus;
    Reverb2FX *reverb;
} MixerHandle;

typedef struct
{
    InstrumentType type;
    bool mute;
    bool solo;
    bool enable;
    int volume;
    int bus;
    int device;
    SpeakerType speaker;
    QList<FX*> FXs;
} Instrument;

class MidiSynthesizer : public QObject
{
    Q_OBJECT

public:
    MidiSynthesizer(QObject *parent = nullptr);
    ~MidiSynthesizer();

    bool isOpened() { return openned; }

    bool open();
    void close();

    int defaultDevice();
    bool setDefaultDevice(int dv);
    void setVolume(float vol);
    float volume() { return synth_volume; }

    QStringList soundfontFiles() { return sfFiles; }
    bool addSoundfont(const QString &sfFile);
    void removeSoundfont(int sfIndex);
    void swapSoundfont(int sfIndex, int toIndex);
    float soundfontVolume(int sfIndex);
    void setSoundfontVolume(int sfIndex, float sfvl);
    bool isLoadAllSoundfont() { return sfLoadAll; }
    void setLoadAllSoundfont(bool loadAll);
    // Audio buffer length (ms, Settings "SynthBuffer"); applied at next open().
    void setBufferMs(int ms);
    int bufferMs();
    // Engine profile (Settings -> Advanced FluidSynth dialog radio):
    // Performance / Quality / Custom; applied at next open().
    using EngineProfile = FluidSynthEngine::EngineProfile;
    void setEngineProfile(EngineProfile p);
    EngineProfile engineProfile();
    void setPerformanceMode(bool on);
    bool performanceMode();
    // Custom profile values (FluidSynth.conf); applied at next open().
    void setAdvancedSettings(const QMap<QString, QString> &values);
    QMap<QString, QString> advancedSettings();

    // std::vector<int> size 129
    //      1-128 all intrument
    //      129 is drum
    bool setMapSoundfontIndex(int presetIndex, QList<int> intrumentSfIndex, QList<int> drumSfIndex);
    void setSoundfontPresets(int presetIndex);
    int soundfontPresets() { return sfPreset; }
    QList<int> getMapSoundfontIndex(int presetIndex) { return instmSf[presetIndex]; }
    QList<int> getDrumMapSfIndex(int presetIndex) { return drumSf[presetIndex]; }


    void sendNoteOff(int ch, int note, int velocity);
    void sendNoteOn(int ch, int note, int velocity);
    void sendNoteAftertouch(int ch, int note, int value);
    void sendController(int ch, int number, int value);
    void sendProgramChange(int ch, int number);
    void sendChannelAftertouch(int ch, int value);
    void sendPitchBend(int ch, int value);
    void sendAllNotesOff(int ch);
    void sendAllNotesOff();
    void sendResetAllControllers(int ch);
    void sendResetAllControllers();


    // Instrument Maper
    QMap<InstrumentType, Instrument> instrumentMap() { return instMap; }
    Instrument instrument(InstrumentType t) { return instMap.value(t); }
    int  device(InstrumentType t);
    int  busGroup(InstrumentType t);
    int  volume(InstrumentType t);
    bool isMute(InstrumentType t);
    bool isSolo(InstrumentType t);
    SpeakerType speaker(InstrumentType t);
    void setDevice(InstrumentType t, int device);
    void setBusGroup(InstrumentType t, int group);
    void setVolume(InstrumentType t, int volume);
    void setMute(InstrumentType t, bool m);
    void setSolo(InstrumentType t, bool s);
    void setSpeaker(InstrumentType t, SpeakerType speaker);


    static QStringList audioDevices();
    static void audioDevices(const QMap<int, QString> &devices);
    static bool isSoundFontFile(const QString &sfile);

    // Enumerate real audio output sinks via PulseAudio/PipeWire (no BASS) and
    // fill outDevices (index 0 = "No sound", 1..N = sinks) plus outDeviceSinks
    // (same keys -> pulse sink node name for routing). Returns the index of the
    // system default sink (>=1), or 1 if none — a good initial selection.
    static int enumerateAudioDevices();

    // Fx ----------------------
    QList<Equalizer31BandFX *> equalizer31BandFXs();
    QList<Reverb2FX *> reverbFXs();
    QList<Chorus2FX *> chorusFXs();

    // LADSPA/LV2 plugin registry (replaces VST on Linux). uid is an app-side
    // handle; id is the stable LV2 URI / LADSPA "path|label" for persistence.
    struct PluginNamePath { uint uid; QString id; QString name; bool isLv2; };
    void scanPlugins();                                   // enumerate LADSPA + LV2
    QMap<uint, PluginNamePath> pluginList() const { return _pluginList; }
    uint pluginUidForId(const QString &id) const;         // 0 if unknown
    // Availability checks: UI เช็คจากที่นี่เพื่อ disable ฟังก์ชันที่ใช้ปลั๊กอิน
    // เมื่อเครื่องปลายทางไม่มีปลั๊กอินชนิดนั้นติดตั้งอยู่ (โปรแกรมยังทำงานปกติ)
    bool hasLadspaPlugins() const;                        // มี LADSPA effect ที่สแกนพบหรือไม่
    bool hasLv2Plugins() const;                           // มี LV2 effect ที่สแกนพบหรือไม่
    // ------------------------------------------


    bool isUseFXRC() { return useFX; }
    void setUseFXRC(bool use);

    HSTREAM getChannelHandle(InstrumentType type);

    FX* addFX(InstrumentType type, DWORD uid);
    bool removeFX(InstrumentType type, int fxIndex);
    void setFXBypass(InstrumentType type, int fxIndex, bool state);
    QList<uint> fxUids(InstrumentType type);
    QList<bool> fxBypass(InstrumentType type);
    QList<int> fxProgram(InstrumentType type);
    QList<QByteArray> fxChunks(InstrumentType type);
    QList<QList<float>> fxParams(InstrumentType type);


    const int HANDLE_STREAM_COUNT = 58;
    const int HANDLE_MIDI_COUNT = 42;
    const int HANDLE_BUS_COUNT = 16;
    const int HANDLE_BUS_START = 42;

public slots:
    void compactSoundfont();

signals:
    void noteOnSended(InstrumentType t, int bus, int ch, int note, int velocity);

private:
    DWORD createStream(InstrumentType t);

    void sendToAllMidiStream(int ch, DWORD eventType, DWORD param);
    void setSfToStream();
    void calculateEnable();
    HSTREAM getDrumHandleFromNote(int drumNote);

private:
    QTimer timer;

    QList<MixerHandle> mixers;
    //MixerManager mixers;
    //HSTREAM mixHandle;
    QMap<InstrumentType, HSTREAM> handles;
    QList<HSOUNDFONT> synth_HSOUNDFONT;
    int sfPreset = 0;
    QStringList sfFiles;
    QList<QList<int>> instmSf;
    QList<QList<int>> drumSf;
    QMap<InstrumentType, Instrument> instMap;
    InstrumentType chInstType[16];


    QMap<uint, PluginNamePath> _pluginList;
    // ---------------------------

    float synth_volume = 1.0f;
    bool openned = false;
    bool useSolo = false;

    int defaultDev = 1;
    bool useFX = false;
    bool sfLoadAll = false;

    DWORD RPNType = 0;

    // Part A: FluidSynth backend. On Linux all audio is produced by this engine;
    // the BASS members above are kept only so the shared code still compiles.
    FluidSynthEngine *fluid = nullptr;
    void pushFxChain(InstrumentType t);   // sync a bucket's FX chain into the engine
    void rebuildDeviceRouting();          // map per-channel device indices -> engine slots

    // device number, name
    static QMap<int, QString> outDevices;

    // Same keys as outDevices; value = PulseAudio sink node name to route to
    // (index 0 = "" = no sound). Used by setDefaultDevice to route the engine.
    static QMap<int, QString> outDeviceSinks;
};

#endif // MIDISYNTHESIZER_H
