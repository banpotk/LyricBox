#ifndef DISTORTIONFX_H
#define DISTORTIONFX_H

#include "FX.h"

#include "Midi/Biquad.h"

class DistortionFX : public FX
{
public:
    DistortionFX(DWORD stream = 0, int priority = 1);
    ~DistortionFX();

    float gain() { return fGain; }
    float edge() { return fEdge; }
    float postEQCenterFrequency() { return fPostEQCenterFrequency; }
    float postEQBandwidth() { return fPostEQBandwidth; }
    float preLowpassCutoff() { return fPreLowpassCutoff; }

    void setGain(float g);
    void setEdge(float e);
    void setPostEQCenterFrequency(float p);
    void setPostEQBandwidth(float p);
    void setPreLowpassCutoff(float p);

    QList<float> params();
    void setParams(const QList<float> &params);
    void setStreamHandle(DWORD stream);
    void setBypass(bool b);
    void reset();

    void processBlock(float *left, float *right, int len) override;
    void setSampleRate(double sampleRate) override;

private:
    float fGain = -18.0f;
    float fEdge = 15.0f;
    float fPostEQCenterFrequency = 2400.0f;
    float fPostEQBandwidth = 2400.0f;
    float fPreLowpassCutoff = 8000.0f;

    double mSr = 44100.0;
    BiquadStereo mPreLP, mPostEQ;
};

#endif // DISTORTIONFX_H
