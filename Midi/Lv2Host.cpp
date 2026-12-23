#include "Midi/Lv2Host.h"
#include "Midi/Lv2Fx.h"

// ---- URID map/unmap trampolines ----
static LV2_URID host_map(LV2_URID_Map_Handle handle, const char *uri)
{
    return static_cast<Lv2Host *>(handle)->uridMap(uri);
}
static const char *host_unmap(LV2_URID_Unmap_Handle handle, LV2_URID urid)
{
    return static_cast<Lv2Host *>(handle)->uridUnmap(urid);
}

Lv2Host &Lv2Host::instance()
{
    static Lv2Host inst;
    return inst;
}

Lv2Host::Lv2Host()
{
    mWorld = lilv_world_new();
    lilv_world_load_all(mWorld);

    mAudio   = lilv_new_uri(mWorld, LILV_URI_AUDIO_PORT);
    mControl = lilv_new_uri(mWorld, LILV_URI_CONTROL_PORT);
    mInput   = lilv_new_uri(mWorld, LILV_URI_INPUT_PORT);
    mOutput  = lilv_new_uri(mWorld, LILV_URI_OUTPUT_PORT);

    // URID map/unmap feature (many plugins require it even for audio-only use).
    mMapData.handle   = this;
    mMapData.map      = host_map;
    mUnmapData.handle = this;
    mUnmapData.unmap  = host_unmap;
    mMapFeature.URI   = LV2_URID__map;
    mMapFeature.data  = &mMapData;
    mUnmapFeature.URI = LV2_URID__unmap;
    mUnmapFeature.data = &mUnmapData;
    mFeatures[0] = &mMapFeature;
    mFeatures[1] = &mUnmapFeature;
    mFeatures[2] = nullptr;

    scan();
}

Lv2Host::~Lv2Host()
{
    lilv_node_free(mAudio);
    lilv_node_free(mControl);
    lilv_node_free(mInput);
    lilv_node_free(mOutput);
    lilv_world_free(mWorld);
}

uint32_t Lv2Host::uridMap(const char *uri)
{
    const QString key = QString::fromUtf8(uri);
    auto it = mUridMap.find(key);
    if (it != mUridMap.end())
        return it.value();
    uint32_t id = static_cast<uint32_t>(mUridRev.size()) + 1;   // ids start at 1
    mUridMap.insert(key, id);
    mUridRev.push_back(key.toUtf8());
    return id;
}

const char *Lv2Host::uridUnmap(uint32_t urid)
{
    if (urid == 0 || urid > mUridRev.size())
        return nullptr;
    return mUridRev[urid - 1].constData();
}

void Lv2Host::scan()
{
    const LilvPlugins *plugs = lilv_world_get_all_plugins(mWorld);
    LILV_FOREACH(plugins, it, plugs) {
        const LilvPlugin *p = lilv_plugins_get(plugs, it);
        const QString uri = QString::fromUtf8(lilv_node_as_uri(lilv_plugin_get_uri(p)));

        int aIn = 0, aOut = 0;
        const uint32_t n = lilv_plugin_get_num_ports(p);
        for (uint32_t i = 0; i < n; i++) {
            const LilvPort *port = lilv_plugin_get_port_by_index(p, i);
            const bool isIn  = lilv_port_is_a(p, port, mInput);
            const bool isOut = lilv_port_is_a(p, port, mOutput);
            if (lilv_port_is_a(p, port, mAudio)) {
                if (isIn)  aIn++;
                if (isOut) aOut++;
            }
        }

        mByUri.insert(uri, p);

        // Effects need at least one audio input and one audio output.
        if (aIn >= 1 && aOut >= 1) {
            LilvNode *nm = lilv_plugin_get_name(p);
            Lv2PluginInfo info;
            info.uri = uri;
            info.name = nm ? QString::fromUtf8(lilv_node_as_string(nm)) : uri;
            info.audioIn = aIn;
            info.audioOut = aOut;
            mEffects.push_back(info);
            if (nm) lilv_node_free(nm);
        }
    }
}

const Lv2PluginInfo *Lv2Host::info(const QString &uri) const
{
    for (const Lv2PluginInfo &i : mEffects)
        if (i.uri == uri)
            return &i;
    return nullptr;
}

const LilvPlugin *Lv2Host::plugin(const QString &uri) const
{
    return mByUri.value(uri, nullptr);
}

Lv2Fx *Lv2Host::createFx(const QString &uri, double sampleRate)
{
    Lv2Fx *fx = new Lv2Fx(*this);
    if (!fx->load(uri, sampleRate)) {
        delete fx;
        return nullptr;
    }
    return fx;
}
