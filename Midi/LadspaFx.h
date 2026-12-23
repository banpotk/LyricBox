#ifndef LADSPAFX_H
#define LADSPAFX_H

// One instantiated LADSPA plugin as an AudioEffect. Same stereo/mono strategy
// as Lv2Fx: >=2 audio in/out -> single instance; 1-in/1-out -> two instances so
// left/right keep independent state. Control input ports become parameters.

#include <QString>
#include <QList>
#include <vector>

#include <ladspa.h>

#include "Midi/PluginEffect.h"

class LadspaFx : public PluginEffect
{
public:
    LadspaFx() = default;
    ~LadspaFx() override;

    bool load(const QString &id, const LADSPA_Descriptor *desc, double sampleRate);

    void processBlock(float *left, float *right, int len) override;
    bool effectActive() const override { return _on; }
    void setSampleRate(double sampleRate) override;

    void setBypass(bool b) override { _on = !b; }
    bool isOn() const { return _on; }
    QString pluginId() const override { return mId; }
    QString pluginName() const override { return mName; }

    const std::vector<Param> &params() const override { return mParams; }
    void setParam(int i, float v) override;
    QList<float> paramValues() const override;
    void setParamValues(const QList<float> &v) override;

private:
    void instantiate(double sr);
    void destroy();
    void ensureBuffers(int len);
    float defaultForHint(const LADSPA_PortRangeHint &h, float sr) const;

    const LADSPA_Descriptor *mDesc = nullptr;
    QString mId, mName;
    double  mSampleRate = 44100.0;
    bool    _on = false;
    bool    mMono = false;

    LADSPA_Handle mInst[2] = { nullptr, nullptr };

    std::vector<int> mAudioIn, mAudioOut;    // port indices
    std::vector<int> mCtrlIdx;               // control port indices (in+out)
    std::vector<float> mCtrlVal;             // per-port storage (index = port)
    std::vector<Param> mParams;              // input controls only
    std::vector<int>   mParamCtrl;           // param -> port index

    std::vector<float> mInL, mInR, mOutL, mOutR, mSilence, mSink;
    int mBufLen = 0;
};

#endif // LADSPAFX_H
