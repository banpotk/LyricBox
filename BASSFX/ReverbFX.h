#ifndef REVERBFX_H
#define REVERBFX_H

#include "FX.h"

#include "Midi/Freeverb.h"

class ReverbFX : public FX
{
private:
    float fInGain = 0.0f;
    float fReverbMix = 0.0f;
    float fReverbTime = 1000.0f;
    float fHighFreqRTRatio = 0.001f;

    Freeverb mVerb;
    double   mSr = 44100.0;
    void applyLinuxParams();   // map DX8 params -> Freeverb params

public:
    ReverbFX(DWORD stream = 0, int priority = 1);
    ~ReverbFX();

    void on();
    void off();

    float inGain() { return fInGain; }
    float reverbMix() { return fReverbMix; }
    float reverbTime() { return fReverbTime; }
    float highFreqRTRatio() { return fHighFreqRTRatio; }

    void setInGain(float ig);
    void setReverbMix(float rm);
    void setReverbTime(float rt);
    void setHighFreqRTRatio(float hf);

    QList<float> params();
    void setParams(const QList<float> &params);
    void setStreamHandle(DWORD stream);
    void setBypass(bool b);
    void reset();

    void processBlock(float *left, float *right, int len) override;
    void setSampleRate(double sampleRate) override;
};

#endif // REVERBFX_H
