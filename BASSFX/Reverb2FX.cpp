#include "Reverb2FX.h"

Reverb2FX::Reverb2FX(DWORD stream, int priority) : FX(priority)
{
    this->stream = stream;
    this->type = FXType::Reverb2;
    _on = false;
}

Reverb2FX::~Reverb2FX()
{
    if (_on)
        off();
}

void Reverb2FX::on()
{
    if (_on)
        return;

    _on = true;

    if (stream == 0)
        return;
}

void Reverb2FX::off()
{
    if (!_on)
        return;

    _on = false;

    if (stream == 0)
        return;
}

void Reverb2FX::setDryMix(float dm)
{
    if (dm < 0.0f)
        fDryMix = 0.0f;
    else if (dm > 1.0f)
        fDryMix = 1.0f;
    else
        fDryMix = dm;

    if (!_on || stream == 0)
        return;
}

void Reverb2FX::setWetMix(float wd)
{
    if (wd < 0.0f)
        fWetMix = 0.0f;
    else if (wd > 3.0f)
        fWetMix = 3.0f;
    else
        fWetMix = wd;

    if (!_on || stream == 0)
        return;
}

void Reverb2FX::setRoomSize(float rSize)
{
    if (rSize < 0.0f)
        fRoomSize = 0.0f;
    else if (rSize > 1.0f)
        fRoomSize = 1.0f;
    else
        fRoomSize = rSize;

    if (!_on || stream == 0)
        return;
}

void Reverb2FX::setDamp(float dp)
{
    if (dp < 0.0f)
        fDamp = 0.0f;
    else if (dp > 1.0f)
        fDamp = 1.0f;
    else
        fDamp = dp;

    if (!_on || stream == 0)
        return;
}

void Reverb2FX::setWidth(float wth)
{
    if (wth < 0.0f)
        fWidth = 0.0f;
    else if (wth > 1.0f)
        fWidth = 1.0f;
    else
        fWidth = wth;

    if (!_on || stream == 0)
        return;
}

QList<float> Reverb2FX::params()
{
    QList<float> params;
    params.append(fDryMix);
    params.append(fWetMix);
    params.append(fRoomSize);
    params.append(fDamp);
    params.append(fWidth);
    return params;
}

void Reverb2FX::setParams(const QList<float> &params)
{
    if (params.count() != 5)
        return;

    setDryMix(params[0]);
    setWetMix(params[1]);
    setRoomSize(params[2]);
    setDamp(params[3]);
    setWidth(params[4]);
}

void Reverb2FX::setStreamHandle(DWORD stream)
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

void Reverb2FX::setBypass(bool b)
{
    if (b)
        this->off();
    else
        this->on();
}

void Reverb2FX::reset()
{
    setDryMix(0.5f);
    setWetMix(2.0f);
    setRoomSize(0.5f);
    setDamp(0.5f);
    setWidth(1.0f);
}

void Reverb2FX::setSampleRate(double sampleRate)
{
    mSr = sampleRate;
    mVerb.setSampleRate(sampleRate);
}

void Reverb2FX::processBlock(float *left, float *right, int len)
{
    // BASS freeverb params map straight onto our Freeverb (wet/dry are linear
    // gains; undo Freeverb's internal SCALE_WET/SCALE_DRY so levels match).
    float room = fRoomSize; if (room < 0) room = 0; if (room > 1) room = 1;
    float damp = fDamp;     if (damp < 0) damp = 0; if (damp > 1) damp = 1;
    float wid  = fWidth;    if (wid  < 0) wid  = 0; if (wid  > 1) wid  = 1;
    mVerb.setParams(room, damp, fWetMix / 3.0f, fDryMix / 2.0f, wid);
    mVerb.process(left, right, len);
}
