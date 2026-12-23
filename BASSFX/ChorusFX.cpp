#include "ChorusFX.h"

DWORD ChorusFX::getBassWaveform(WaveformType wt)
{
    switch (wt) {
    case WaveformType::Triangle:
        return 0;
    case WaveformType::Sine:
        return 1;
    }
    return 0;
}

DWORD ChorusFX::getBassPhase(PhaseType pt)
{
    (void)pt;   // pt is only consulted by the BASS path above
    return 0;
}

ChorusFX::ChorusFX(DWORD stream, int priority) :FX(priority)
{
    this->stream = stream;
    this->type = FXType::Chorus;

    _on = false;

    fWetDryMix = 50;
    fDepth = 10;
    fFeedback = 25;
    fFrequency = 1;
    fDelay = 16;
    fWaveform = WaveformType::Sine;
    fPhase = PhaseType::Phase90;
}

ChorusFX::~ChorusFX()
{
    if (_on)
        off();
}

void ChorusFX::on()
{
    if (_on)
        return;

    _on = true;

    if (stream == 0)
        return;
}

void ChorusFX::off()
{
    if (!_on)
        return;

    _on = false;

    if (stream == 0)
        return;
}

void ChorusFX::setWetDryMix(float wetDryMix)
{
    if (wetDryMix > 100)
        fWetDryMix = 100;
    else if (wetDryMix < 0)
        fWetDryMix = 0;
    else
        fWetDryMix = wetDryMix;

    if (!_on || stream == 0)
        return;
}

void ChorusFX::setDepth(float depth)
{
    if (depth > 100)
        fDepth = 100;
    else if (depth < 0)
        fDepth = 0;
    else
        fDepth = depth;

    if (!_on || stream == 0)
        return;
}

void ChorusFX::setFeedback(float feedback)
{
    if (feedback > 99)
        fFeedback = 99;
    else if (feedback < -99)
        fFeedback = -99;
    else
        fFeedback = feedback;

    if (!_on || stream == 0)
        return;
}

void ChorusFX::setFrequency(float frequency)
{
    if (frequency > 10)
        fFrequency = 10;
    else if (frequency < 0)
        fFrequency = 0;
    else
        fFrequency = frequency;

    if (!_on || stream == 0)
        return;
}

void ChorusFX::setDelay(float delay)
{
    if (delay > 20)
        fDelay = 20;
    else if (delay < 0)
        fDelay = 0;
    else
        fDelay = delay;

    if (!_on || stream == 0)
        return;
}

void ChorusFX::setWaveform(WaveformType waveform)
{
    fWaveform = waveform;

    if (!_on || stream == 0)
        return;
}

void ChorusFX::setPhase(PhaseType phase)
{
    fPhase = phase;

    if (!_on || stream == 0)
        return;
}

QList<float> ChorusFX::params()
{
    QList<float> params;

    params.append(fWetDryMix);
    params.append(fDepth);
    params.append(fFeedback);
    params.append(fFrequency);
    params.append(fDelay);
    params.append(getBassWaveform(fWaveform));
    params.append(getBassPhase(fPhase));

    return params;
}

void ChorusFX::setParams(const QList<float> &params)
{
    if (params.count() != 7)
        return;

    setWetDryMix(params[0]);
    setDepth(params[1]);
    setFeedback(params[2]);
    setFrequency(params[3]);
    setDelay(params[4]);

    if (params[5] == 0)
        setWaveform(WaveformType::Triangle);
    else
        setWaveform(WaveformType::Sine);

    DWORD pt = (DWORD)params[6];
    setPhase(static_cast<PhaseType>(pt));
}

void ChorusFX::setStreamHandle(DWORD stream)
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

void ChorusFX::setBypass(bool b)
{
    if (b)
        this->off();
    else
        this->on();
}

void ChorusFX::reset()
{
    setWetDryMix(50);
    setDepth(10);
    setFeedback(25);
    setFrequency(1);
    setDelay(16);
    setWaveform(WaveformType::Sine);
    setPhase(PhaseType::Phase90);
}

#include <cmath>

void ChorusFX::setSampleRate(double sampleRate)
{
    mSr = sampleRate;
    int maxD = (int)(0.05 * mSr);   // up to ~50 ms (base delay + modulation)
    mChL.setMaxDelay(maxD);
    mChR.setMaxDelay(maxD);
    mLfoPhase = 0.0;
}

void ChorusFX::processBlock(float *left, float *right, int len)
{
    float wet = fWetDryMix / 100.0f;
    float dry = 1.0f - wet;
    float fb  = fFeedback / 100.0f;
    double baseD = fDelay / 1000.0 * mSr;                 // base delay (samples)
    if (baseD < 1) baseD = 1;
    double depth = (fDepth / 100.0) * baseD;              // modulation amount
    double lfoInc = 2.0 * M_PI * fFrequency / mSr;
    // stereo phase offset for the right channel
    double phOff = 0.0;
    switch (fPhase) {
    case PhaseType::PhaseNeg180: phOff = -M_PI;    break;
    case PhaseType::PhaseNeg90:  phOff = -M_PI/2;  break;
    case PhaseType::Phase0:      phOff = 0;        break;
    case PhaseType::Phase90:     phOff = M_PI/2;   break;
    case PhaseType::Phase180:    phOff = M_PI;     break;
    }

    for (int i = 0; i < len; i++) {
        double lfoL, lfoR;
        if (fWaveform == WaveformType::Sine) {
            lfoL = std::sin(mLfoPhase);
            lfoR = std::sin(mLfoPhase + phOff);
        } else { // triangle
            double p = std::fmod(mLfoPhase, 2*M_PI); if (p < 0) p += 2*M_PI;
            lfoL = (p < M_PI) ? (-1.0 + 2.0*p/M_PI) : (3.0 - 2.0*p/M_PI);
            double p2 = std::fmod(mLfoPhase + phOff, 2*M_PI); if (p2 < 0) p2 += 2*M_PI;
            lfoR = (p2 < M_PI) ? (-1.0 + 2.0*p2/M_PI) : (3.0 - 2.0*p2/M_PI);
        }
        float inL = left[i], inR = right[i];
        float wL = mChL.read((float)(baseD + depth * lfoL));
        float wR = mChR.read((float)(baseD + depth * lfoR));
        mChL.push(inL + fb * wL);
        mChR.push(inR + fb * wR);
        left[i]  = dry * inL + wet * wL;
        right[i] = dry * inR + wet * wR;
        mLfoPhase += lfoInc;
        if (mLfoPhase > 2*M_PI) mLfoPhase -= 2*M_PI;
    }
}
