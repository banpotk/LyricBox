#ifndef FX_H
#define FX_H

#include "Midi/BassTypes.h"
#include "Midi/AudioEffect.h"

#include <QObject>

const int BUILTIN_FX_COUNT = 8;
const QString BUILTIN_FX_NAMES[] = {"Auto Wah", "Chorus", "Compressor", "Distortion",
                                    "Echo", "Equalizer 15 Band", "Equalizer 31 Band", "Reverb"};

enum class FXType {
    AutoWah,
    Chorus,
    Compressor,
    Distortion,
    Echo,
    EQ15Band,
    EQ31Band,
    Reverb,
    VSTEffects,
    Chorus2,
    Reverb2,
    Plugin      // LADSPA/LV2 hosted effect (Linux)
};

class FX
    : public AudioEffect
{
public:
    FX(int priority = 1);
    virtual ~FX();

    // Linux float-DSP hooks (see AudioEffect). Default: pass-through / off.
    // Effect subclasses that have a Linux DSP implementation override these.
    void processBlock(float *left, float *right, int len) override { (void)left;(void)right;(void)len; }
    bool effectActive() const override { return _on; }

    bool isOn() { return _on; }
    bool isBypass() { return !_on; }
    FXType fxType() { return type; }
    DWORD streamHandle() { return stream; }

    virtual HFX fxHandle() { return fx; }

    virtual uint uids();
    virtual int program() { return programIndex; }
    virtual void setProgram(int programIndex) { this->programIndex = programIndex; }

    virtual QByteArray chunk() { return QByteArray(); }
    virtual void setChunk(const QByteArray &) {}

    virtual QList<float> params() = 0;
    virtual void setParams(const QList<float> &params) = 0;
    virtual void setStreamHandle(DWORD stream) = 0;
    virtual void setBypass(bool b) = 0;
    virtual void reset() = 0;

    // ================================================================


protected:
    DWORD stream;
    HFX fx;
    int priority = 1;
    bool _on;
    uint _uids = 0;
    int programIndex = 0;
    FXType type = FXType::AutoWah;
};

#endif // FX_H
