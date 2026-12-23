#ifndef AUDIOEFFECT_H
#define AUDIOEFFECT_H

// Minimal interface the FluidSynth engine uses to run per-bucket DSP without
// depending on the BASS-based FX classes (or <bass.h>). On Linux the FX
// objects (ReverbFX, ...) implement this so the engine can process each
// instrument bucket's effect chain on float buffers inside renderBlock().

class AudioEffect
{
public:
    virtual ~AudioEffect() {}

    // Process one stereo block in place (len frames per channel).
    virtual void processBlock(float *left, float *right, int len) = 0;

    // True when the effect is enabled (on and not bypassed).
    virtual bool effectActive() const = 0;

    // Called before processing starts so the effect can size its buffers.
    virtual void setSampleRate(double sampleRate) { (void)sampleRate; }
};

#endif // AUDIOEFFECT_H
