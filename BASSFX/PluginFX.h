#ifndef PLUGINFX_H
#define PLUGINFX_H


// Adapts a hosted LADSPA/LV2 effect (PluginEffect) to the app's FX interface so
// it flows through the same instMap[t].FXs list, pushFxChain(), FX-list UI and
// config paths as the built-in effects. Owns the wrapped PluginEffect.

#include "BASSFX/FX.h"
#include "Midi/PluginEffect.h"

class PluginFX : public FX
{
public:
    // uid = the app-side registry id for this plugin (see MidiSynthesizer plugin
    // list); pluginId = the stable LV2 URI / LADSPA "path|label" for persistence.
    PluginFX(PluginEffect *plugin, uint uid, const QString &pluginId, int priority = 1)
        : FX(priority), mPlugin(plugin), mUid(uid), mPluginId(pluginId)
    {
        type = FXType::Plugin;
        _on = true;
        if (mPlugin) mPlugin->setBypass(false);
    }
    ~PluginFX() override { delete mPlugin; }

    PluginEffect *pluginEffect() const { return mPlugin; }
    QString pluginId() const { return mPluginId; }

    // AudioEffect (run inside the engine FX chain)
    void processBlock(float *l, float *r, int n) override { if (mPlugin) mPlugin->processBlock(l, r, n); }
    bool effectActive() const override { return _on && mPlugin; }
    void setSampleRate(double sr) override { if (mPlugin) mPlugin->setSampleRate(sr); }

    // FX interface
    uint uids() override { return mUid; }
    QList<float> params() override { return mPlugin ? mPlugin->paramValues() : QList<float>(); }
    void setParams(const QList<float> &p) override { if (mPlugin) mPlugin->setParamValues(p); }
    void setStreamHandle(DWORD) override {}
    void setBypass(bool b) override { _on = !b; if (mPlugin) mPlugin->setBypass(b); }
    void reset() override {}

private:
    PluginEffect *mPlugin = nullptr;   // owned
    uint mUid = 0;
    QString mPluginId;
};

#endif // PLUGINFX_H
