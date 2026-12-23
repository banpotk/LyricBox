#include "Midi/LadspaFx.h"
#include "Midi/LadspaHost.h"

#include <cmath>
#include <algorithm>

LadspaFx::~LadspaFx()
{
    destroy();
}

float LadspaFx::defaultForHint(const LADSPA_PortRangeHint &h, float sr) const
{
    const LADSPA_PortRangeHintDescriptor d = h.HintDescriptor;
    float lo = h.LowerBound, hi = h.UpperBound;
    if (LADSPA_IS_HINT_SAMPLE_RATE(d)) { lo *= sr; hi *= sr; }

    if (LADSPA_IS_HINT_HAS_DEFAULT(d)) {
        if (LADSPA_IS_HINT_DEFAULT_MINIMUM(d)) return lo;
        if (LADSPA_IS_HINT_DEFAULT_LOW(d))
            return LADSPA_IS_HINT_LOGARITHMIC(d) ? std::exp(std::log(lo)*0.75f+std::log(hi)*0.25f)
                                                 : lo*0.75f + hi*0.25f;
        if (LADSPA_IS_HINT_DEFAULT_MIDDLE(d))
            return LADSPA_IS_HINT_LOGARITHMIC(d) ? std::exp((std::log(lo)+std::log(hi))*0.5f)
                                                 : (lo + hi)*0.5f;
        if (LADSPA_IS_HINT_DEFAULT_HIGH(d))
            return LADSPA_IS_HINT_LOGARITHMIC(d) ? std::exp(std::log(lo)*0.25f+std::log(hi)*0.75f)
                                                 : lo*0.25f + hi*0.75f;
        if (LADSPA_IS_HINT_DEFAULT_MAXIMUM(d)) return hi;
        if (LADSPA_IS_HINT_DEFAULT_0(d)) return 0.0f;
        if (LADSPA_IS_HINT_DEFAULT_1(d)) return 1.0f;
        if (LADSPA_IS_HINT_DEFAULT_100(d)) return 100.0f;
        if (LADSPA_IS_HINT_DEFAULT_440(d)) return 440.0f;
    }
    if (LADSPA_IS_HINT_BOUNDED_BELOW(d)) return lo;
    if (LADSPA_IS_HINT_BOUNDED_ABOVE(d)) return hi;
    return 0.0f;
}

bool LadspaFx::load(const QString &id, const LADSPA_Descriptor *desc, double sampleRate)
{
    if (!desc)
        return false;
    mDesc = desc;
    mId = id;
    mName = QString::fromUtf8(desc->Name);
    mSampleRate = sampleRate;

    const float sr = static_cast<float>(sampleRate);
    mCtrlVal.assign(desc->PortCount, 0.0f);

    for (unsigned long p = 0; p < desc->PortCount; p++) {
        const LADSPA_PortDescriptor pd = desc->PortDescriptors[p];
        if (LADSPA_IS_PORT_AUDIO(pd)) {
            if (LADSPA_IS_PORT_INPUT(pd))  mAudioIn.push_back((int)p);
            if (LADSPA_IS_PORT_OUTPUT(pd)) mAudioOut.push_back((int)p);
        } else if (LADSPA_IS_PORT_CONTROL(pd)) {
            mCtrlIdx.push_back((int)p);
            const LADSPA_PortRangeHint &h = desc->PortRangeHints[p];
            const LADSPA_PortRangeHintDescriptor hd = h.HintDescriptor;
            float lo = LADSPA_IS_HINT_BOUNDED_BELOW(hd) ? h.LowerBound : 0.0f;
            float hi = LADSPA_IS_HINT_BOUNDED_ABOVE(hd) ? h.UpperBound : 0.0f;
            if (LADSPA_IS_HINT_SAMPLE_RATE(hd)) { lo *= sr; hi *= sr; }
            float def = defaultForHint(h, sr);
            if (!LADSPA_IS_HINT_BOUNDED_ABOVE(hd))   // no upper bound -> a usable slider max
                hi = std::max({ 1.0f, lo + 1.0f, def * 4.0f });
            mCtrlVal[p] = def;
            if (LADSPA_IS_PORT_INPUT(pd)) {
                Param prm;
                prm.name = QString::fromUtf8(desc->PortNames[p]);
                prm.min = lo; prm.max = hi; prm.def = def; prm.value = def;
                prm.isToggle  = LADSPA_IS_HINT_TOGGLED(hd);
                prm.isInteger = LADSPA_IS_HINT_INTEGER(hd);
                mParams.push_back(prm);
                mParamCtrl.push_back((int)p);
            }
        }
    }

    const int aIn = (int)mAudioIn.size(), aOut = (int)mAudioOut.size();
    if (aIn < 1 || aOut < 1)
        return false;
    mMono = (aIn == 1 && aOut == 1);

    instantiate(sampleRate);
    return mInst[0] != nullptr;
}

void LadspaFx::instantiate(double sr)
{
    mInst[0] = mDesc->instantiate(mDesc, (unsigned long)sr);
    if (mMono)
        mInst[1] = mDesc->instantiate(mDesc, (unsigned long)sr);

    // Connect control ports to persistent storage; activate.
    for (LADSPA_Handle inst : mInst) {
        if (!inst) continue;
        for (int c : mCtrlIdx)
            mDesc->connect_port(inst, c, &mCtrlVal[c]);
        if (mDesc->activate)
            mDesc->activate(inst);
    }
    ensureBuffers(1024);
}

void LadspaFx::destroy()
{
    for (LADSPA_Handle &inst : mInst) {
        if (inst) {
            if (mDesc->deactivate) mDesc->deactivate(inst);
            if (mDesc->cleanup)    mDesc->cleanup(inst);
            inst = nullptr;
        }
    }
}

void LadspaFx::ensureBuffers(int len)
{
    if (len <= mBufLen)
        return;
    mBufLen = len;
    mInL.assign(len, 0.0f); mInR.assign(len, 0.0f);
    mOutL.assign(len, 0.0f); mOutR.assign(len, 0.0f);
    mSilence.assign(len, 0.0f); mSink.assign(len, 0.0f);
}

void LadspaFx::setSampleRate(double sampleRate)
{
    if (!mDesc || std::fabs(sampleRate - mSampleRate) < 1.0)
        return;
    const QList<float> vals = paramValues();
    destroy();
    mSampleRate = sampleRate;
    instantiate(sampleRate);
    setParamValues(vals);
}

void LadspaFx::processBlock(float *left, float *right, int len)
{
    if (!_on || !mInst[0])
        return;
    ensureBuffers(len);

    if (mMono) {
        std::copy(left,  left  + len, mInL.begin());
        std::copy(right, right + len, mInR.begin());
        mDesc->connect_port(mInst[0], mAudioIn[0],  mInL.data());
        mDesc->connect_port(mInst[0], mAudioOut[0], mOutL.data());
        mDesc->connect_port(mInst[1], mAudioIn[0],  mInR.data());
        mDesc->connect_port(mInst[1], mAudioOut[0], mOutR.data());
        mDesc->run(mInst[0], len);
        mDesc->run(mInst[1], len);
        std::copy(mOutL.begin(), mOutL.begin() + len, left);
        std::copy(mOutR.begin(), mOutR.begin() + len, right);
        return;
    }

    std::copy(left,  left  + len, mInL.begin());
    std::copy(right, right + len, mInR.begin());
    for (int k = 0; k < (int)mAudioIn.size(); k++) {
        float *buf = (k == 0) ? mInL.data() : (k == 1) ? mInR.data() : mSilence.data();
        mDesc->connect_port(mInst[0], mAudioIn[k], buf);
    }
    for (int k = 0; k < (int)mAudioOut.size(); k++) {
        float *buf = (k == 0) ? mOutL.data() : (k == 1) ? mOutR.data() : mSink.data();
        mDesc->connect_port(mInst[0], mAudioOut[k], buf);
    }
    mDesc->run(mInst[0], len);

    std::copy(mOutL.begin(), mOutL.begin() + len, left);
    const bool stereoOut = mAudioOut.size() >= 2;
    std::copy((stereoOut ? mOutR : mOutL).begin(),
              (stereoOut ? mOutR : mOutL).begin() + len, right);
}

void LadspaFx::setParam(int i, float v)
{
    if (i < 0 || i >= (int)mParams.size())
        return;
    Param &p = mParams[i];
    if (v < p.min) v = p.min;
    if (v > p.max) v = p.max;
    if (p.isToggle)  v = (v >= 0.5f) ? 1.0f : 0.0f;
    if (p.isInteger) v = std::round(v);
    p.value = v;
    mCtrlVal[mParamCtrl[i]] = v;
}

QList<float> LadspaFx::paramValues() const
{
    QList<float> v;
    for (const Param &p : mParams)
        v.append(p.value);
    return v;
}

void LadspaFx::setParamValues(const QList<float> &v)
{
    for (int i = 0; i < v.size() && i < (int)mParams.size(); i++)
        setParam(i, v[i]);
}
