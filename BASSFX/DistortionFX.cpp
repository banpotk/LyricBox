#include "DistortionFX.h"

DistortionFX::DistortionFX(DWORD stream, int priority) : FX(priority)
{
    this->stream = stream;
    this->type = FXType::Distortion;
}

DistortionFX::~DistortionFX()
{
    if (_on)
        this->setBypass(true);
}

void DistortionFX::setGain(float g)
{
    fGain = g;

    if (!_on && stream == 0)
        return;
}

void DistortionFX::setEdge(float e)
{
    fEdge = e;

    if (!_on && stream == 0)
        return;
}

void DistortionFX::setPostEQCenterFrequency(float p)
{
    fPostEQCenterFrequency = p;

    if (!_on && stream == 0)
        return;
}

void DistortionFX::setPostEQBandwidth(float p)
{
    fPostEQBandwidth = p;

    if (!_on && stream == 0)
        return;
}

void DistortionFX::setPreLowpassCutoff(float p)
{
    fPreLowpassCutoff = p;

    if (!_on && stream == 0)
        return;
}

QList<float> DistortionFX::params()
{
    QList<float> params;

    params.append(fGain);
    params.append(fEdge);
    params.append(fPostEQCenterFrequency);
    params.append(fPostEQBandwidth);
    params.append(fPreLowpassCutoff);

    return params;
}

void DistortionFX::setParams(const QList<float> &params)
{
    if (params.count() != 5)
        return;

    setGain(params[0]);
    setEdge(params[1]);
    setPostEQCenterFrequency(params[2]);
    setPostEQBandwidth(params[3]);
    setPreLowpassCutoff(params[4]);
}

void DistortionFX::setStreamHandle(DWORD stream)
{
    if (_on)
    {
        this->setBypass(true); //off();
        this->stream = stream;
        this->setBypass(false); //on();
    }
    else
    {
        this->stream = stream;
    }
}

void DistortionFX::setBypass(bool b)
{
    if (b == !_on)
        return;

    _on = !b;

    if (stream == 0)
        return;
}

void DistortionFX::reset()
{
    setGain(-18.0f);
    setEdge(15.0f);
    setPostEQCenterFrequency(2400.0f);
    setPostEQBandwidth(2400.0f);
    setPreLowpassCutoff(8000.0f);
}

#include <cmath>

void DistortionFX::setSampleRate(double sampleRate)
{
    mSr = sampleRate;
    mPreLP.reset();
    mPostEQ.reset();
}

void DistortionFX::processBlock(float *left, float *right, int len)
{
    // Pre lowpass -> waveshape (edge controls drive) -> post peaking EQ.
    mPreLP.setLowpass(mSr, fPreLowpassCutoff, 0.707);
    double bwQ = (fPostEQBandwidth > 1.0f) ? (fPostEQCenterFrequency / fPostEQBandwidth) : 1.0;
    if (bwQ < 0.1) bwQ = 0.1;
    mPostEQ.setPeaking(mSr, fPostEQCenterFrequency, 6.0, bwQ);

    double drive = 1.0 + (fEdge / 100.0) * 50.0;    // edge 0..100 -> harder clipping
    double pre   = std::pow(10.0, fGain / 20.0);     // gain dB (usually negative)

    mPreLP.process(left, right, len);
    for (int i = 0; i < len; i++) {
        left[i]  = (float)std::tanh(left[i]  * drive) * (float)pre;
        right[i] = (float)std::tanh(right[i] * drive) * (float)pre;
    }
    mPostEQ.process(left, right, len);
}
