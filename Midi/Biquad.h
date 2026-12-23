#ifndef BIQUAD_H
#define BIQUAD_H

// Small stereo biquad (Direct Form I) with RBJ cookbook coefficient designs.
// Shared by the Linux float-buffer FX (graphic EQ, filters). Header-only.

#include <cmath>

class BiquadStereo
{
public:
    void reset() { x1[0]=x2[0]=y1[0]=y2[0]=0; x1[1]=x2[1]=y1[1]=y2[1]=0; }

    // Peaking EQ at f0 with gain in dB and quality Q.
    void setPeaking(double fs, double f0, double gainDb, double Q)
    {
        if (f0 <= 0 || f0 >= fs*0.5) { setBypass(); return; }
        double A = std::pow(10.0, gainDb/40.0);
        double w0 = 2.0*M_PI*f0/fs;
        double cw = std::cos(w0), sw = std::sin(w0);
        double alpha = sw/(2.0*Q);
        double a0 =  1 + alpha/A;
        b0 = (1 + alpha*A)/a0;
        b1 = (-2*cw)/a0;
        b2 = (1 - alpha*A)/a0;
        a1 = (-2*cw)/a0;
        a2 = (1 - alpha/A)/a0;
    }

    void setLowpass(double fs, double f0, double Q)
    {
        if (f0 <= 0 || f0 >= fs*0.5) { setBypass(); return; }
        double w0 = 2.0*M_PI*f0/fs, cw = std::cos(w0), sw = std::sin(w0);
        double alpha = sw/(2.0*Q);
        double a0 = 1 + alpha;
        b0 = ((1 - cw)/2)/a0; b1 = (1 - cw)/a0; b2 = b0;
        a1 = (-2*cw)/a0; a2 = (1 - alpha)/a0;
    }

    void setHighpass(double fs, double f0, double Q)
    {
        if (f0 <= 0 || f0 >= fs*0.5) { setBypass(); return; }
        double w0 = 2.0*M_PI*f0/fs, cw = std::cos(w0), sw = std::sin(w0);
        double alpha = sw/(2.0*Q);
        double a0 = 1 + alpha;
        b0 = ((1 + cw)/2)/a0; b1 = -(1 + cw)/a0; b2 = b0;
        a1 = (-2*cw)/a0; a2 = (1 - alpha)/a0;
    }

    // Constant 0 dB peak bandpass.
    void setBandpass(double fs, double f0, double Q)
    {
        if (f0 <= 0 || f0 >= fs*0.5) { setBypass(); return; }
        double w0 = 2.0*M_PI*f0/fs, cw = std::cos(w0), sw = std::sin(w0);
        double alpha = sw/(2.0*Q);
        double a0 = 1 + alpha;
        b0 = alpha/a0; b1 = 0; b2 = -alpha/a0;
        a1 = (-2*cw)/a0; a2 = (1 - alpha)/a0;
    }

    void setBypass() { b0 = 1; b1 = b2 = a1 = a2 = 0; }

    inline void process(float *left, float *right, int len)
    {
        double lb0=b0,lb1=b1,lb2=b2,la1=a1,la2=a2;
        for (int c = 0; c < 2; c++) {
            float *buf = c ? right : left;
            double _x1=x1[c],_x2=x2[c],_y1=y1[c],_y2=y2[c];
            for (int i = 0; i < len; i++) {
                double x = buf[i];
                double y = lb0*x + lb1*_x1 + lb2*_x2 - la1*_y1 - la2*_y2;
                _x2=_x1; _x1=x; _y2=_y1; _y1=y;
                buf[i] = (float)y;
            }
            x1[c]=_x1; x2[c]=_x2; y1[c]=_y1; y2[c]=_y2;
        }
    }

private:
    double b0=1,b1=0,b2=0,a1=0,a2=0;
    double x1[2]={0,0},x2[2]={0,0},y1[2]={0,0},y2[2]={0,0};
};

#endif // BIQUAD_H
