#include "Equalizer15BandFX.h"

#include <cmath>

Equalizer15BandFX::Equalizer15BandFX(DWORD stream, int priority) :FX(priority)
{
    this->stream = stream;
    this->type = FXType::EQ15Band;

    _on = false;

    fxGain[EQFrequency15Range::Frequency25Hz]    = 0;
    fxGain[EQFrequency15Range::Frequency40Hz]    = 0;
    fxGain[EQFrequency15Range::Frequency63Hz]    = 0;
    fxGain[EQFrequency15Range::Frequency100Hz]   = 0;
    fxGain[EQFrequency15Range::Frequency160Hz]   = 0;
    fxGain[EQFrequency15Range::Frequency250Hz]   = 0;
    fxGain[EQFrequency15Range::Frequency400Hz]   = 0;
    fxGain[EQFrequency15Range::Frequency630Hz]   = 0;
    fxGain[EQFrequency15Range::Frequency1000Hz]  = 0;
    fxGain[EQFrequency15Range::Frequency1600Hz]  = 0;
    fxGain[EQFrequency15Range::Frequency2500Hz]  = 0;
    fxGain[EQFrequency15Range::Frequency4000Hz]  = 0;
    fxGain[EQFrequency15Range::Frequency6300Hz]  = 0;
    fxGain[EQFrequency15Range::Frequency10000Hz] = 0;
    fxGain[EQFrequency15Range::Frequency16000Hz] = 0;
}

Equalizer15BandFX::~Equalizer15BandFX()
{
    if (_on)
        off();

    fxGain.clear();
}

void Equalizer15BandFX::on()
{
    if (_on)
        return;

    _on = true;

    if (stream == 0)
        return;
}

void Equalizer15BandFX::off()
{
    if (!_on)
        return;

    _on = false;

    if (stream == 0)
        return;
}

std::map<EQFrequency15Range, float> Equalizer15BandFX::gain()
{
    return fxGain;
}

float Equalizer15BandFX::gain(EQFrequency15Range freq)
{
    return fxGain[freq];
}

void Equalizer15BandFX::setGain(EQFrequency15Range freq, float gain)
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

void Equalizer15BandFX::resetGain()
{
    std::map<EQFrequency15Range, float> fg;
    fg = fxGain;

    for (auto const& x : fg)
    {
        setGain(x.first, 0);
    }

    fg.clear();
}

QList<float> Equalizer15BandFX::params()
{
    QList<float> params;

    for (auto const& x : fxGain)
    {
        params.append(x.second);
    }

    return params;
}

void Equalizer15BandFX::setParams(const QList<float> &params)
{
    if (params.count() != 15)
        return;

    for (int i=0; i<15; i++)
    {
        EQFrequency15Range freq = static_cast<EQFrequency15Range>(i);
        this->setGain(freq, params[i]);
    }
}

void Equalizer15BandFX::setStreamHandle(DWORD stream)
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

void Equalizer15BandFX::setBypass(bool b)
{
    if (b)
        this->off();
    else
        this->on();
}

void Equalizer15BandFX::reset()
{
    this->resetGain();
}

// 2/3-octave centre frequencies (15 bands, ascending = fxGain map order).
static const double EQ15_FREQ[15] = {
    25, 40, 63, 100, 160, 250, 400, 630, 1000, 1600, 2500, 4000, 6300, 10000, 16000 };

void Equalizer15BandFX::setSampleRate(double sampleRate)
{
    mSr = sampleRate;
    for (int i = 0; i < LX_BANDS; i++) { mApplied[i] = 1e9f; mBands[i].reset(); }
    applyLinuxParams();
}

void Equalizer15BandFX::applyLinuxParams()
{
    const double Q = 2.145;    // 2/3-octave graphic EQ
    int i = 0;
    for (auto const &x : fxGain) {
        float g = x.second;
        if (i < LX_BANDS && g != mApplied[i]) {
            mBands[i].setPeaking(mSr, EQ15_FREQ[i], g, Q);
            mApplied[i] = g;
        }
        i++;
    }
}

void Equalizer15BandFX::processBlock(float *left, float *right, int len)
{
    applyLinuxParams();
    int i = 0;
    for (auto const &x : fxGain) {
        if (i < LX_BANDS && std::fabs(x.second) >= 0.05f)
            mBands[i].process(left, right, len);
        i++;
    }
}
