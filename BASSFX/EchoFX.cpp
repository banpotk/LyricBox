#include "EchoFX.h"

EchoFX::EchoFX(DWORD stream, int priority) : FX(priority)
{
    this->stream = stream;
    this->type = FXType::Echo;
}

EchoFX::~EchoFX()
{
    if (_on)
        this->setBypass(true);
}

void EchoFX::setWetDryMix(float w)
{
    fWetDryMix = w;

    if (!_on && stream == 0)
        return;
}

void EchoFX::setFeedback(float f)
{
    fFeedback = f;

    if (!_on && stream == 0)
        return;
}

void EchoFX::setLeftDelay(float l)
{
    fLeftDelay = l;

    if (!_on && stream == 0)
        return;
}

void EchoFX::setRightDelay(float r)
{
    fRightDelay = r;

    if (!_on && stream == 0)
        return;
}

void EchoFX::setPanDelay(bool pan)
{
    lPanDelay = pan;

    if (!_on && stream == 0)
        return;
}

QList<float> EchoFX::params()
{
    QList<float> params;

    params.append(fWetDryMix);
    params.append(fFeedback);
    params.append(fLeftDelay);
    params.append(fRightDelay);

    if (lPanDelay)
        params.append(1.0f);
    else
        params.append(0.0f);

    return params;
}

void EchoFX::setParams(const QList<float> &params)
{
    if (params.count() != 5)
        return;

    setWetDryMix(params[0]);
    setFeedback(params[1]);
    setLeftDelay(params[2]);
    setRightDelay(params[3]);

    if (params[4] == 1.0f)
        setPanDelay(true);
    else
        setPanDelay(false);
}

void EchoFX::setStreamHandle(DWORD stream)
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

void EchoFX::setBypass(bool b)
{
    if (b == !_on)
        return;

    _on = !b;

    if (stream == 0)
        return;
}

void EchoFX::reset()
{
    setWetDryMix(50.0f);
    setFeedback(50.0f);
    setLeftDelay(500.0f);
    setRightDelay(500.0f);
    setPanDelay(false);
}

void EchoFX::setSampleRate(double sampleRate)
{
    mSr = sampleRate;
    int maxD = (int)(2.1 * mSr);   // DX8 max delay 2000 ms
    mDelayL.setMaxDelay(maxD);
    mDelayR.setMaxDelay(maxD);
}

void EchoFX::processBlock(float *left, float *right, int len)
{
    float wet = fWetDryMix / 100.0f;
    float dry = 1.0f - wet;
    float fb  = fFeedback / 100.0f;
    float dL = (float)(fLeftDelay  / 1000.0 * mSr);
    float dR = (float)(fRightDelay / 1000.0 * mSr);
    if (dL < 1) dL = 1;
    if (dR < 1) dR = 1;

    for (int i = 0; i < len; i++) {
        float inL = left[i], inR = right[i];
        float echoL = mDelayL.read(dL);
        float echoR = mDelayR.read(dR);
        // PanDelay = ping-pong: each channel's feedback crosses to the other.
        if (lPanDelay) {
            mDelayL.push(inL + fb * echoR);
            mDelayR.push(inR + fb * echoL);
        } else {
            mDelayL.push(inL + fb * echoL);
            mDelayR.push(inR + fb * echoR);
        }
        left[i]  = dry * inL + wet * echoL;
        right[i] = dry * inR + wet * echoR;
    }
}
