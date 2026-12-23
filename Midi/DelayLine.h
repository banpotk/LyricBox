#ifndef DELAYLINE_H
#define DELAYLINE_H

// Simple mono delay line with integer push and fractional (linear-interpolated)
// read, for the Linux float-buffer Echo/Chorus effects. Header-only.

#include <vector>

class DelayLine
{
public:
    void setMaxDelay(int maxSamples)
    {
        if (maxSamples < 1) maxSamples = 1;
        mBuf.assign(maxSamples + 4, 0.0f);
        mIdx = 0;
    }
    void clear() { std::fill(mBuf.begin(), mBuf.end(), 0.0f); mIdx = 0; }

    void push(float x)
    {
        mBuf[mIdx] = x;
        if (++mIdx >= (int)mBuf.size()) mIdx = 0;
    }

    // Read `delay` samples back (delay >= 1). Fractional for modulation.
    float read(float delay) const
    {
        int n = (int)mBuf.size();
        if (delay < 1) delay = 1;
        if (delay > n - 2) delay = n - 2;
        float rp = (float)mIdx - 1.0f - delay;
        while (rp < 0) rp += n;
        int i0 = (int)rp;
        float frac = rp - i0;
        int i1 = i0 + 1; if (i1 >= n) i1 -= n;
        return mBuf[i0] * (1.0f - frac) + mBuf[i1] * frac;
    }

private:
    std::vector<float> mBuf;
    int mIdx = 0;
};

#endif // DELAYLINE_H
