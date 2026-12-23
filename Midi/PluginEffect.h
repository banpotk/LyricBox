#ifndef PLUGINEFFECT_H
#define PLUGINEFFECT_H

// Common interface for a hosted external-plugin effect (LADSPA or LV2). Both
// Lv2Fx and LadspaFx implement it so a single FX adapter (BASSFX/PluginFX) can
// wrap either kind and feed the FluidSynth engine's float FX chains, and so a
// generic parameter dialog can drive any of them.

#include <QString>
#include <QList>
#include <vector>

#include "Midi/AudioEffect.h"

class PluginEffect : public AudioEffect
{
public:
    struct Param {
        QString name;
        float min = 0.0f, max = 1.0f, def = 0.0f, value = 0.0f;
        bool isToggle = false;
        bool isInteger = false;
    };

    // stable id used for persistence: LV2 = plugin URI, LADSPA = "<path>|<label>".
    virtual QString pluginId() const = 0;
    virtual QString pluginName() const = 0;

    virtual const std::vector<Param> &params() const = 0;
    virtual void setParam(int i, float v) = 0;
    virtual QList<float> paramValues() const = 0;
    virtual void setParamValues(const QList<float> &v) = 0;

    virtual void setBypass(bool b) = 0;
};

#endif // PLUGINEFFECT_H
