#ifndef LV2FX_H
#define LV2FX_H

// One instantiated LV2 plugin, presented to the FluidSynth engine as an
// AudioEffect. Stereo plugins (>=2 audio in/out) use a single instance; mono
// plugins (1 in / 1 out) are instantiated twice so left/right keep independent
// filter state. Control input ports become live parameters.

#include <QString>
#include <QList>
#include <QByteArray>
#include <vector>
#include <deque>
#include <utility>
#include <mutex>
#include <thread>
#include <condition_variable>

#include <lilv/lilv.h>
#include <lv2/worker/worker.h>

#include "Midi/PluginEffect.h"

class Lv2Host;

class Lv2Fx : public PluginEffect
{
public:
    explicit Lv2Fx(Lv2Host &host);
    ~Lv2Fx() override;

    bool load(const QString &uri, double sampleRate);

    // AudioEffect / PluginEffect
    void processBlock(float *left, float *right, int len) override;
    bool effectActive() const override { return _on; }
    void setSampleRate(double sampleRate) override;

    void setBypass(bool b) override { _on = !b; }
    bool isOn() const { return _on; }
    QString pluginId() const override { return mUri; }
    QString pluginName() const override { return mName; }

    const std::vector<Param> &params() const override { return mParams; }
    void setParam(int i, float v) override;
    QList<float> paramValues() const override;
    void setParamValues(const QList<float> &v) override;

private:
    void connectPorts();
    void ensureBuffers(int len);

    // LV2 Worker (work:schedule): required by some effects (e.g. convolution
    // reverbs). Lv2Fx may run two instances (mono L/R), so each instance gets
    // its own schedule context/feature list and requests/responses carry the
    // slot (0 or 1).
    struct SchedCtx { Lv2Fx *self; int slot; };
    void buildFeatureList(int slot);
    static LV2_Worker_Status scheduleWork(LV2_Worker_Schedule_Handle h,
                                          uint32_t size, const void *data);
    static LV2_Worker_Status workerRespond(LV2_Worker_Respond_Handle h,
                                           uint32_t size, const void *data);
    void workerLoop();
    void startWorker();
    void stopWorker();
    void applyWorkerResponses();   // called on the audio thread after run()

    Lv2Host &mHost;
    QString mUri, mName;
    double  mSampleRate = 44100.0;
    bool    _on = false;
    bool    mMono = false;

    const LilvPlugin *mPlugin = nullptr;
    LilvInstance     *mInst[2] = { nullptr, nullptr };  // [0]=stereo or L, [1]=R (mono)

    std::vector<int> mAudioIn;    // port indices
    std::vector<int> mAudioOut;

    // control ports: values live here so plugins read them each run()
    std::vector<int>   mCtrlIdx;      // port index of each control (input+output)
    std::vector<float> mCtrlVal;      // backing storage per control port
    std::vector<Param> mParams;       // input controls only
    std::vector<int>   mParamCtrl;    // maps param i -> index into mCtrlIdx/mCtrlVal

    // scratch audio buffers
    std::vector<float> mInL, mInR, mOutL, mOutR, mSilence, mSink;
    int mBufLen = 0;

    // Per-instance worker feature (schedule handle differs per slot).
    SchedCtx            mCtx[2] = { {this, 0}, {this, 1} };
    LV2_Worker_Schedule mWorkerSchedule[2];
    LV2_Feature         mWorkerFeature[2];
    LV2_Feature        *mFeatureList[2][8] = { { nullptr }, { nullptr } };
    const LV2_Worker_Interface *mWorkerIface = nullptr;   // plugin-level, shared
    std::thread              mWorkerThread;
    std::mutex               mWorkMutex;
    std::condition_variable  mWorkCv;
    std::deque<std::pair<int, QByteArray>> mWorkRequests;  // audio -> worker
    std::mutex               mRespMutex;
    std::deque<std::pair<int, QByteArray>> mWorkResponses; // worker -> audio
    bool                     mWorkerStop = false;
};

#endif // LV2FX_H
