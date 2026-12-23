#ifndef FREEVERB_H
#define FREEVERB_H

// Compact self-contained stereo Freeverb (public-domain algorithm by Jezar at
// Dreampoint). Used as the Linux float-buffer replacement for the BASS DX8
// reverb. Header-only; no external dependencies.

#include <vector>
#include <cmath>

class Freeverb
{
public:
    Freeverb() { setSampleRate(44100.0); setParams(0.5f, 0.5f, 1.0f/3.0f, 0.0f, 1.0f); }

    void setSampleRate(double sr)
    {
        if (sr <= 0) sr = 44100.0;
        double k = sr / 44100.0;
        static const int combT[NUM_COMBS]  = {1116,1188,1277,1356,1422,1491,1557,1617};
        static const int apT[NUM_ALLPASS]   = {556,441,341,225};
        for (int i = 0; i < NUM_COMBS; i++) {
            mCombL[i].setSize(int(combT[i]*k));
            mCombR[i].setSize(int((combT[i]+STEREO_SPREAD)*k));
        }
        for (int i = 0; i < NUM_ALLPASS; i++) {
            mApL[i].setSize(int(apT[i]*k), 0.5f);
            mApR[i].setSize(int((apT[i]+STEREO_SPREAD)*k), 0.5f);
        }
        mute();
    }

    // roomsize 0..1, damp 0..1, wet 0..1, dry 0..1, width 0..1
    void setParams(float roomsize, float damp, float wet, float dry, float width)
    {
        mRoom = roomsize * SCALE_ROOM + OFFSET_ROOM;
        float d = damp * SCALE_DAMP;
        mWet = wet * SCALE_WET;
        mDry = dry * SCALE_DRY;
        mWidth = width;
        for (int i = 0; i < NUM_COMBS; i++) {
            mCombL[i].setFeedback(mRoom); mCombL[i].setDamp(d);
            mCombR[i].setFeedback(mRoom); mCombR[i].setDamp(d);
        }
        updateWet();
    }

    void mute()
    {
        for (int i = 0; i < NUM_COMBS; i++)   { mCombL[i].mute(); mCombR[i].mute(); }
        for (int i = 0; i < NUM_ALLPASS; i++) { mApL[i].mute();  mApR[i].mute();  }
    }

    void process(float *left, float *right, int len)
    {
        for (int n = 0; n < len; n++) {
            float inL = left[n], inR = right[n];
            float input = (inL + inR) * GAIN;
            float outL = 0.f, outR = 0.f;
            for (int i = 0; i < NUM_COMBS; i++) {
                outL += mCombL[i].process(input);
                outR += mCombR[i].process(input);
            }
            for (int i = 0; i < NUM_ALLPASS; i++) {
                outL = mApL[i].process(outL);
                outR = mApR[i].process(outR);
            }
            left[n]  = outL*mWet1 + outR*mWet2 + inL*mDry;
            right[n] = outR*mWet1 + outL*mWet2 + inR*mDry;
        }
    }

private:
    static const int NUM_COMBS = 8;
    static const int NUM_ALLPASS = 4;
    static const int STEREO_SPREAD = 23;
    static constexpr float GAIN = 0.015f;
    static constexpr float SCALE_WET = 3.0f, SCALE_DRY = 2.0f, SCALE_DAMP = 0.4f;
    static constexpr float SCALE_ROOM = 0.28f, OFFSET_ROOM = 0.7f;

    struct Comb {
        std::vector<float> buf; int idx = 0; float store = 0, fb = 0, d1 = 0, d2 = 1;
        void setSize(int n) { if (n < 1) n = 1; buf.assign(n, 0.f); idx = 0; }
        void mute() { std::fill(buf.begin(), buf.end(), 0.f); store = 0; }
        void setFeedback(float f) { fb = f; }
        void setDamp(float d) { d1 = d; d2 = 1 - d; }
        float process(float in) {
            float out = buf[idx];
            store = out*d2 + store*d1;
            buf[idx] = in + store*fb;
            if (++idx >= (int)buf.size()) idx = 0;
            return out;
        }
    };
    struct Allpass {
        std::vector<float> buf; int idx = 0; float fb = 0.5f;
        void setSize(int n, float f) { if (n < 1) n = 1; buf.assign(n, 0.f); idx = 0; fb = f; }
        void mute() { std::fill(buf.begin(), buf.end(), 0.f); }
        float process(float in) {
            float bufout = buf[idx];
            float out = -in + bufout;
            buf[idx] = in + bufout*fb;
            if (++idx >= (int)buf.size()) idx = 0;
            return out;
        }
    };

    void updateWet() {
        mWet1 = mWet * (mWidth/2 + 0.5f);
        mWet2 = mWet * ((1 - mWidth)/2);
    }

    Comb mCombL[NUM_COMBS], mCombR[NUM_COMBS];
    Allpass mApL[NUM_ALLPASS], mApR[NUM_ALLPASS];
    float mRoom = 0.5f, mWet = 1.f, mDry = 0.f, mWidth = 1.f, mWet1 = 0.f, mWet2 = 0.f;
};

#endif // FREEVERB_H
