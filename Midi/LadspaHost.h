#ifndef LADSPAHOST_H
#define LADSPAHOST_H

// LADSPA plugin hosting for the Linux build (Part B, FX only — LADSPA cannot
// host instruments). Scans LADSPA_PATH (or the standard dirs), enumerates every
// descriptor, and wraps one as an AudioEffect (LadspaFx) for the FluidSynth
// engine's float FX chains. Plugin id = "<so-path>|<label>".

#include <QString>
#include <QList>
#include <QHash>

#include <ladspa.h>

#include "Midi/AudioEffect.h"

struct LadspaPluginInfo
{
    QString id;        // "<path>|<label>"
    QString path;      // .so file
    QString label;     // descriptor Label (unique within the .so)
    QString name;      // human name
    int audioIn = 0;
    int audioOut = 0;
};

class LadspaFx;

class LadspaHost
{
public:
    static LadspaHost &instance();

    const QList<LadspaPluginInfo> &effectPlugins() const { return mEffects; }
    const LadspaPluginInfo *info(const QString &id) const;

    LadspaFx *createFx(const QString &id, double sampleRate);

    // Resolve a descriptor for an id (dlopen cached). Returns nullptr if absent.
    const LADSPA_Descriptor *descriptor(const QString &id) const;

private:
    LadspaHost();
    void scan();
    void scanDir(const QString &dir);

    QList<LadspaPluginInfo> mEffects;
    // path -> LADSPA_Descriptor_Function (dlopen handle kept alive for process life)
    QHash<QString, LADSPA_Descriptor_Function> mDescFn;
};

#endif // LADSPAHOST_H
