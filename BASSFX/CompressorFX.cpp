#include "CompressorFX.h"

CompressorFX::CompressorFX(DWORD stream, int priority) :FX(priority)
{
    this->stream = stream;
    this->type = FXType::Compressor;
}

CompressorFX::~CompressorFX()
{
    if (_on)
        this->setBypass(true);
}

void CompressorFX::setGain(float g)
{
    fGain = g;

    if (!_on && stream == 0)
        return;
}

void CompressorFX::setAttack(float a)
{
    fAttack = a;

    if (!_on && stream == 0)
        return;
}

void CompressorFX::setRelease(float r)
{
    fRelease = r;

    if (!_on && stream == 0)
        return;
}

void CompressorFX::setThreshold(float t)
{
    fThreshold = t;

    if (!_on && stream == 0)
        return;
}

void CompressorFX::setRatio(float r)
{
    fRatio = r;

    if (!_on && stream == 0)
        return;
}

QList<float> CompressorFX::params()
{
    QList<float> params;

    params.append(fGain);
    params.append(fAttack);
    params.append(fRelease);
    params.append(fThreshold);
    params.append(fRatio);

    return params;
}

void CompressorFX::setParams(const QList<float> &params)
{
    if (params.count() != 5)
        return;

    setGain(params[0]);
    setAttack(params[1]);
    setRelease(params[2]);
    setThreshold(params[3]);
    setRatio(params[4]);
}

void CompressorFX::setStreamHandle(DWORD stream)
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

void CompressorFX::setBypass(bool b)
{
    if (b == !_on)
        return;

    _on = !b;

    if (stream == 0)
        return;
}

void CompressorFX::reset()
{
    setGain(0.0f);
    setAttack(10.0f);
    setRelease(200.0f);
    setThreshold(-15.0f);
    setRatio(3.0f);
}

#include <cmath>
#include <algorithm>

void CompressorFX::setSampleRate(double sampleRate)
{
    mSr = sampleRate;
    mEnv = 0.0;
}

void CompressorFX::processBlock(float *left, float *right, int len)
{
    double atkCoef = std::exp(-1.0 / (std::max(0.1f, fAttack)  * 0.001 * mSr));
    double relCoef = std::exp(-1.0 / (std::max(0.1f, fRelease) * 0.001 * mSr));
    double makeup  = std::pow(10.0, fGain / 20.0);
    double ratio   = (fRatio < 1.0f) ? 1.0f : fRatio;

    for (int i = 0; i < len; i++) {
        double s = std::fabs(left[i]) > std::fabs(right[i]) ? std::fabs(left[i]) : std::fabs(right[i]);
        double coef = (s > mEnv) ? atkCoef : relCoef;
        mEnv = coef * mEnv + (1.0 - coef) * s;
        double gain = 1.0;
        if (mEnv > 1e-9) {
            double lvlDb = 20.0 * std::log10(mEnv);
            if (lvlDb > fThreshold) {
                double outDb = fThreshold + (lvlDb - fThreshold) / ratio;
                gain = std::pow(10.0, (outDb - lvlDb) / 20.0);
            }
        }
        gain *= makeup;
        left[i]  = (float)(left[i]  * gain);
        right[i] = (float)(right[i] * gain);
    }
}
