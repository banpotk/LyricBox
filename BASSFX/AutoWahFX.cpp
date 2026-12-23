#include "AutoWahFX.h"

AutoWahFX::AutoWahFX(DWORD stream, int priority) :FX(priority)
{
    this->stream = stream;
    this->type = FXType::AutoWah;
}

AutoWahFX::~AutoWahFX()
{
    if (_on)
        this->setBypass(true);
}

void AutoWahFX::setDryMix(float dm)
{
    fDryMix = dm;

    if (!_on && stream == 0)
        return;
}

void AutoWahFX::setWetMix(float wm)
{
    fWetMix = wm;

    if (!_on && stream == 0)
        return;
}

void AutoWahFX::setFeedback(float fb)
{
    fFeedback = fb;

    if (!_on && stream == 0)
        return;
}

void AutoWahFX::setRate(float r)
{
    fRate = r;

    if (!_on && stream == 0)
        return;
}

void AutoWahFX::setRange(float r)
{
    fRange = r;

    if (!_on && stream == 0)
        return;
}

void AutoWahFX::setFreq(float f)
{
    fFreq = f;

    if (!_on || stream == 0)
        return;
}

QList<float> AutoWahFX::params()
{
    QList<float> params;

    params.append(fDryMix);
    params.append(fWetMix);
    params.append(fFeedback);
    params.append(fRate);
    params.append(fRange);
    params.append(fFreq);

    return params;
}

void AutoWahFX::setParams(const QList<float> &params)
{
    if (params.count() != 6)
        return;

    setDryMix(params[0]);
    setWetMix(params[1]);
    setFeedback(params[2]);
    setRate(params[3]);
    setRange(params[4]);
    setFreq(params[5]);
}

void AutoWahFX::setStreamHandle(DWORD stream)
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

void AutoWahFX::setBypass(bool b)
{
    if (b == !_on)
        return;

    _on = !b;

    if (stream == 0)
        return;
}

void AutoWahFX::reset()
{
    setDryMix(0.500f);
    setWetMix(1.500f);
    setFeedback(0.5f);
    setRate(2.0f);
    setRange(4.3f);
    setFreq(50.0f);
}

#include <cmath>

void AutoWahFX::setSampleRate(double sampleRate)
{
    mSr = sampleRate;
    mLfoPhase = 0.0;
    mFbL = mFbR = 0.0f;
    mBp.reset();
}

void AutoWahFX::processBlock(float *left, float *right, int len)
{
    double lfoInc = 2.0 * M_PI * fRate / mSr;
    for (int i = 0; i < len; i++) {
        if ((i & 31) == 0) {   // refresh swept-bandpass centre every 32 samples
            double lfo = 0.5 + 0.5 * std::sin(mLfoPhase);          // 0..1
            double center = fFreq * std::pow(2.0, fRange * lfo);
            if (center > mSr * 0.49) center = mSr * 0.49;
            mBp.setBandpass(mSr, center, 2.0);
        }
        float inL = left[i]  + fFeedback * mFbL;
        float inR = right[i] + fFeedback * mFbR;
        float bL = inL, bR = inR;
        mBp.process(&bL, &bR, 1);
        mFbL = bL; mFbR = bR;
        left[i]  = fDryMix * left[i]  + fWetMix * bL;
        right[i] = fDryMix * right[i] + fWetMix * bR;
        mLfoPhase += lfoInc;
        if (mLfoPhase > 2*M_PI) mLfoPhase -= 2*M_PI;
    }
}
