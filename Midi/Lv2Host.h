#ifndef LV2HOST_H
#define LV2HOST_H

// LV2 plugin hosting for the Linux build (Part B — replaces VST FX).
// Lv2Host owns the LilvWorld and enumerates the installed plugins; Lv2Fx wraps
// one plugin instance as an AudioEffect so it can run inside the FluidSynth
// engine's float FX chains, exactly like the built-in effects.
//
// Only lilv is required (no suil): parameter UIs are generated generically from
// the plugin's control ports.

#include <QString>
#include <QList>
#include <QHash>
#include <vector>

#include <lilv/lilv.h>
#include <lv2/urid/urid.h>

#include "Midi/AudioEffect.h"

struct Lv2PluginInfo
{
    QString uri;
    QString name;
    int  audioIn  = 0;
    int  audioOut = 0;
};

class Lv2Fx;

class Lv2Host
{
public:
    static Lv2Host &instance();

    // Plugins usable as stereo/mono insert effects (audioIn>=1 && audioOut>=1).
    const QList<Lv2PluginInfo> &effectPlugins() const { return mEffects; }
    const Lv2PluginInfo *info(const QString &uri) const;

    // Instantiate a plugin as an effect (nullptr on failure).
    Lv2Fx *createFx(const QString &uri, double sampleRate);

    // --- internals used by Lv2Fx ---
    LilvWorld *world() const { return mWorld; }
    const LilvPlugin *plugin(const QString &uri) const;
    LilvNode *nAudio()   const { return mAudio; }
    LilvNode *nControl() const { return mControl; }
    LilvNode *nInput()   const { return mInput; }
    LilvNode *nOutput()  const { return mOutput; }
    // URID map/unmap features (shared; simple string<->int table).
    LV2_Feature *const *features() const { return mFeatures; }
    LV2_URID_Map   *uridMapData()   { return &mMapData; }
    uint32_t uridMap(const char *uri);
    const char *uridUnmap(uint32_t urid);

private:
    Lv2Host();
    ~Lv2Host();
    Lv2Host(const Lv2Host &) = delete;
    Lv2Host &operator=(const Lv2Host &) = delete;

    void scan();

    LilvWorld *mWorld = nullptr;
    LilvNode *mAudio = nullptr, *mControl = nullptr, *mInput = nullptr,
             *mOutput = nullptr;

    QList<Lv2PluginInfo> mEffects;
    QHash<QString, const LilvPlugin *> mByUri;

    // minimal URID map
    QHash<QString, uint32_t> mUridMap;
    std::vector<QByteArray>  mUridRev;   // index (urid-1) -> uri bytes
    LV2_URID_Map    mMapData;
    LV2_URID_Unmap  mUnmapData;
    LV2_Feature     mMapFeature;
    LV2_Feature     mUnmapFeature;
    LV2_Feature    *mFeatures[3];
};

#endif // LV2HOST_H
