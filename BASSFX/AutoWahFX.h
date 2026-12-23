#ifndef AUTOWAHFX_H
#define AUTOWAHFX_H

#include "FX.h"

#include "Midi/Biquad.h"

class AutoWahFX : public FX
{
public:
    AutoWahFX(DWORD stream = 0, int priority = 1);
    ~AutoWahFX();

    float dryMix() { return fDryMix; }
    float wetMix() { return fWetMix; }
    float feedback() { return fFeedback; }
    float rate() { return fRate; }
    float range() { return fRange; }
    float freq() { return fFreq; }

    void setDryMix(float dm);
    void setWetMix(float wm);
    void setFeedback(float fb);
    void setRate(float r);
    void setRange(float r);
    void setFreq(float f);

    QList<float> params();
    void setParams(const QList<float> &params);
    void setStreamHandle(DWORD stream);
    void setBypass(bool b);
    void reset();

    void processBlock(float *left, float *right, int len) override;
    void setSampleRate(double sampleRate) override;

private:
    float fDryMix = 0.500f;
    float fWetMix = 1.500f;
    float fFeedback = 0.5f;
    float fRate = 2.0f;
    float fRange = 4.3f;
    float fFreq = 50.0f;

    double mSr = 44100.0;
    double mLfoPhase = 0.0;
    float  mFbL = 0.0f, mFbR = 0.0f;
    BiquadStereo mBp;
};

#endif // AUTOWAHFX_H
