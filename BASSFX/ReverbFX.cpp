#include "ReverbFX.h"

#include <cmath>

ReverbFX::ReverbFX(DWORD stream, int priority) :FX(priority)
{
    this->stream = stream;
    this->type = FXType::Reverb;
    _on = false;
}

ReverbFX::~ReverbFX()
{
    if (_on)
        off();
}

void ReverbFX::on()
{
    if (_on)
        return;

    _on = true;

    if (stream == 0)
        return;
}

void ReverbFX::off()
{
    if (!_on)
        return;

    _on = false;

    if (stream == 0)
        return;
}

void ReverbFX::setInGain(float ig)
{
    if (ig > 0.0f)
        fInGain = 0.0f;
    else if (ig < -96.0f)
        fInGain = -96.0f;
    else
        fInGain = ig;

    if (!_on || stream == 0)
        return;
}

void ReverbFX::setReverbMix(float rm)
{
    if (rm > 0.0f)
        fReverbMix = 0.0f;
    else if (rm < -96.0f)
        fReverbMix = -96.0f;
    else
        fReverbMix = rm;

    if (!_on || stream == 0)
        return;
}

void ReverbFX::setReverbTime(float rt)
{
    if (rt > 3000.0f)
        fReverbTime = 3000.0f;
    else if (rt < 0.001f)
        fReverbTime = 0.001f;
    else
        fReverbTime = rt;

    if (!_on || stream == 0)
        return;
}

void ReverbFX::setHighFreqRTRatio(float hf)
{
    if (hf > 0.999f)
        fHighFreqRTRatio = 0.999f;
    else if (hf < 0.001f)
        fHighFreqRTRatio = 0.001f;
    else
        fHighFreqRTRatio = hf;

    if (!_on || stream == 0)
        return;
}

QList<float> ReverbFX::params()
{
    QList<float> params;
    params.append(fInGain);
    params.append(fReverbMix);
    params.append(fReverbTime);
    params.append(fHighFreqRTRatio);
    return params;
}

void ReverbFX::setParams(const QList<float> &params)
{
    if (params.count() != 4)
        return;

    setInGain(params[0]);
    setReverbMix(params[1]);
    setReverbTime(params[2]);
    setHighFreqRTRatio(params[3]);
}

void ReverbFX::setStreamHandle(DWORD stream)
{
    if (_on)
    {
        off();
        this->stream = stream;
        on();
    }
    else
    {
        this->stream = stream;
    }
}

void ReverbFX::setBypass(bool b)
{
    if (b)
        this->off();
    else
        this->on();
}

void ReverbFX::reset()
{
    setInGain(0.0f);
    setReverbMix(0.0f);
    setReverbTime(1000.0f);
    setHighFreqRTRatio(0.001f);
}

// Map the BASS DX8 reverb parameters onto Freeverb's room/damp/wet/dry model.
void ReverbFX::applyLinuxParams()
{
    float inGainLin = std::pow(10.0f, fInGain / 20.0f);      // dB (<=0) -> linear <=1
    float wetLin    = std::pow(10.0f, fReverbMix / 20.0f);   // reverb level, linear <=1
    float room = fReverbTime / 3000.0f;                      // longer time -> bigger room
    if (room > 1.0f) room = 1.0f; else if (room < 0.0f) room = 0.0f;
    float damp = 1.0f - fHighFreqRTRatio;                    // low HF ratio -> more damping
    if (damp > 1.0f) damp = 1.0f; else if (damp < 0.0f) damp = 0.0f;
    float wet = wetLin * inGainLin * (1.0f / 3.0f);          // 0 dB -> Freeverb's "full" wet
    mVerb.setParams(room, damp, wet, 0.5f /*dry=unity*/, 1.0f /*width*/);
}

void ReverbFX::setSampleRate(double sampleRate)
{
    mSr = sampleRate;
    mVerb.setSampleRate(sampleRate);
    applyLinuxParams();
}

void ReverbFX::processBlock(float *left, float *right, int len)
{
    applyLinuxParams();   // pick up live param changes (cheap)
    mVerb.process(left, right, len);
}
