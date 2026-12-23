#include "Equalizer31BandFX.h"

#include <cmath>

Equalizer31BandFX::Equalizer31BandFX(DWORD stream, int priority) :FX(priority)
{
    this->stream = stream;
    this->type = FXType::EQ31Band;

    _on = false;

    fxGain[EQFrequency31Range::Frequency20Hz]    = 0;
    fxGain[EQFrequency31Range::Frequency25Hz]    = 0;
    fxGain[EQFrequency31Range::Frequency31d5Hz]  = 0;
    fxGain[EQFrequency31Range::Frequency40Hz]    = 0;
    fxGain[EQFrequency31Range::Frequency50Hz]    = 0;
    fxGain[EQFrequency31Range::Frequency63Hz]    = 0;
    fxGain[EQFrequency31Range::Frequency80Hz]    = 0;
    fxGain[EQFrequency31Range::Frequency100Hz]   = 0;
    fxGain[EQFrequency31Range::Frequency125Hz]   = 0;
    fxGain[EQFrequency31Range::Frequency160Hz]   = 0;
    fxGain[EQFrequency31Range::Frequency200Hz]   = 0;
    fxGain[EQFrequency31Range::Frequency250Hz]   = 0;
    fxGain[EQFrequency31Range::Frequency315Hz]   = 0;
    fxGain[EQFrequency31Range::Frequency400Hz]   = 0;
    fxGain[EQFrequency31Range::Frequency500Hz]   = 0;
    fxGain[EQFrequency31Range::Frequency630Hz]   = 0;
    fxGain[EQFrequency31Range::Frequency800Hz]   = 0;
    fxGain[EQFrequency31Range::Frequency1000Hz]  = 0;
    fxGain[EQFrequency31Range::Frequency1250Hz]  = 0;
    fxGain[EQFrequency31Range::Frequency1600Hz]  = 0;
    fxGain[EQFrequency31Range::Frequency2000Hz]  = 0;
    fxGain[EQFrequency31Range::Frequency2500Hz]  = 0;
    fxGain[EQFrequency31Range::Frequency3150Hz]  = 0;
    fxGain[EQFrequency31Range::Frequency4000Hz]  = 0;
    fxGain[EQFrequency31Range::Frequency5000Hz]  = 0;
    fxGain[EQFrequency31Range::Frequency6300Hz]  = 0;
    fxGain[EQFrequency31Range::Frequency8000Hz]  = 0;
    fxGain[EQFrequency31Range::Frequency10000Hz] = 0;
    fxGain[EQFrequency31Range::Frequency12500Hz] = 0;
    fxGain[EQFrequency31Range::Frequency16000Hz] = 0;
    fxGain[EQFrequency31Range::Frequency20000Hz] = 0;
}

Equalizer31BandFX::~Equalizer31BandFX()
{
    if (_on)
        off();

    fxGain.clear();
}

void Equalizer31BandFX::on()
{
    if (_on)
        return;

    _on = true;

    if (stream == 0)
        return;
}

void Equalizer31BandFX::off()
{
    if (!_on)
        return;

    _on = false;

    if (stream == 0)
        return;
}

std::map<EQFrequency31Range, float> Equalizer31BandFX::gain()
{
    return fxGain;
}

float Equalizer31BandFX::gain(EQFrequency31Range freq)
{
    return fxGain[freq];
}

void Equalizer31BandFX::setGain(EQFrequency31Range freq, float gain)
{
    float g = 0;
    if (gain > 15)
        g = 15;
    else if (gain < -15)
        g = -15;
    else
        g = gain;

    fxGain[freq] = g;

    if (!_on || stream == 0)
        return;
}

void Equalizer31BandFX::resetGain()
{
    std::map<EQFrequency31Range, float> fg;
    fg = fxGain;

    for (auto const& x : fg)
    {
        setGain(x.first, 0);
    }

    fg.clear();
}

QList<float> Equalizer31BandFX::params()
{
    QList<float> params;

    for (auto const& x : fxGain)
    {
        params.append(x.second);
    }

    return params;
}

void Equalizer31BandFX::setParams(const QList<float> &params)
{
    if (params.count() != 31)
        return;

    for (int i=0; i<31; i++)
    {
        EQFrequency31Range freq = static_cast<EQFrequency31Range>(i);
        this->setGain(freq, params[i]);
    }
}

void Equalizer31BandFX::setStreamHandle(DWORD stream)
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

void Equalizer31BandFX::setBypass(bool b)
{
    if (b)
        this->off();
    else
        this->on();
}

void Equalizer31BandFX::reset()
{
    this->resetGain();
}

// ISO 1/3-octave centre frequencies (31 bands, ascending = fxGain map order).
static const double EQ31_FREQ[31] = {
    20, 25, 31.5, 40, 50, 63, 80, 100, 125, 160, 200, 250, 315, 400, 500,
    630, 800, 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000,
    10000, 12500, 16000, 20000 };

void Equalizer31BandFX::setSampleRate(double sampleRate)
{
    mSr = sampleRate;
    for (int i = 0; i < LX_BANDS; i++) { mApplied[i] = 1e9f; mBands[i].reset(); }
    applyLinuxParams();
}

void Equalizer31BandFX::applyLinuxParams()
{
    // 1/3-octave graphic EQ -> Q ~= 4.318. Recompute only bands whose gain moved.
    const double Q = 4.318;
    int i = 0;
    for (auto const &x : fxGain) {          // map iterates in ascending-frequency order
        float g = x.second;
        if (i < LX_BANDS && g != mApplied[i]) {
            mBands[i].setPeaking(mSr, EQ31_FREQ[i], g, Q);
            mApplied[i] = g;
        }
        i++;
    }
}

void Equalizer31BandFX::processBlock(float *left, float *right, int len)
{
    applyLinuxParams();
    int i = 0;
    for (auto const &x : fxGain) {
        if (i < LX_BANDS && std::fabs(x.second) >= 0.05f)  // skip flat bands (identity)
            mBands[i].process(left, right, len);
        i++;
    }
}
