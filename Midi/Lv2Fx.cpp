#include "Midi/Lv2Fx.h"
#include "Midi/Lv2Host.h"

#include <lv2/core/lv2.h>
#include <cmath>

Lv2Fx::Lv2Fx(Lv2Host &host) : mHost(host) {}

Lv2Fx::~Lv2Fx()
{
    stopWorker();   // join the worker thread before the instances go away
    for (LilvInstance *inst : mInst) {
        if (inst) {
            lilv_instance_deactivate(inst);
            lilv_instance_free(inst);
        }
    }
}

bool Lv2Fx::load(const QString &uri, double sampleRate)
{
    mPlugin = mHost.plugin(uri);
    if (!mPlugin)
        return false;
    mUri = uri;
    mSampleRate = sampleRate;

    const Lv2PluginInfo *nfo = mHost.info(uri);
    mName = nfo ? nfo->name : uri;

    LilvWorld *w = mHost.world();
    LilvNode *nToggle  = lilv_new_uri(w, LV2_CORE__toggled);
    LilvNode *nInteger = lilv_new_uri(w, LV2_CORE__integer);

    const uint32_t n = lilv_plugin_get_num_ports(mPlugin);
    mCtrlVal.assign(n, 0.0f);   // one slot per port index (only control slots used)

    for (uint32_t i = 0; i < n; i++) {
        const LilvPort *port = lilv_plugin_get_port_by_index(mPlugin, i);
        const bool isIn  = lilv_port_is_a(mPlugin, port, mHost.nInput());
        const bool isOut = lilv_port_is_a(mPlugin, port, mHost.nOutput());

        if (lilv_port_is_a(mPlugin, port, mHost.nAudio())) {
            if (isIn)  mAudioIn.push_back(i);
            if (isOut) mAudioOut.push_back(i);
        } else if (lilv_port_is_a(mPlugin, port, mHost.nControl())) {
            mCtrlIdx.push_back(static_cast<int>(i));
            LilvNode *def = nullptr, *mn = nullptr, *mx = nullptr;
            lilv_port_get_range(mPlugin, port, &def, &mn, &mx);
            float fdef = def ? lilv_node_as_float(def) : 0.0f;
            float fmin = mn  ? lilv_node_as_float(mn)  : 0.0f;
            float fmax = mx  ? lilv_node_as_float(mx)  : 1.0f;
            mCtrlVal[i] = fdef;
            if (isIn) {
                Param p;
                LilvNode *pn = lilv_port_get_name(mPlugin, port);
                p.name = pn ? QString::fromUtf8(lilv_node_as_string(pn)) : QString("param");
                if (pn) lilv_node_free(pn);
                p.min = fmin; p.max = fmax; p.def = fdef; p.value = fdef;
                p.isToggle  = lilv_port_has_property(mPlugin, port, nToggle);
                p.isInteger = lilv_port_has_property(mPlugin, port, nInteger);
                mParams.push_back(p);
                mParamCtrl.push_back(static_cast<int>(mCtrlIdx.size()) - 1);
            }
            if (def) lilv_node_free(def);
            if (mn)  lilv_node_free(mn);
            if (mx)  lilv_node_free(mx);
        }
        // atom / other ports: connected to a scratch sink at run time.
    }

    lilv_node_free(nToggle);
    lilv_node_free(nInteger);

    const int aIn  = static_cast<int>(mAudioIn.size());
    const int aOut = static_cast<int>(mAudioOut.size());
    if (aIn < 1 || aOut < 1)
        return false;
    mMono = (aIn == 1 && aOut == 1);

    buildFeatureList(0);
    mInst[0] = lilv_plugin_instantiate(mPlugin, mSampleRate, mFeatureList[0]);
    if (!mInst[0])
        return false;
    if (mMono) {
        buildFeatureList(1);
        mInst[1] = lilv_plugin_instantiate(mPlugin, mSampleRate, mFeatureList[1]);
        if (!mInst[1])
            return false;
    }

    // Worker interface is plugin-level (same for both instances); start the
    // background worker only if the plugin actually exposes one.
    mWorkerIface = static_cast<const LV2_Worker_Interface *>(
        lilv_instance_get_extension_data(mInst[0], LV2_WORKER__interface));
    startWorker();

    // Connect control ports once (values persist in mCtrlVal, read each run).
    for (int c = 0; c < (int)mCtrlIdx.size(); c++) {
        for (LilvInstance *inst : mInst)
            if (inst)
                lilv_instance_connect_port(inst, mCtrlIdx[c], &mCtrlVal[mCtrlIdx[c]]);
    }

    ensureBuffers(1024);

    for (LilvInstance *inst : mInst)
        if (inst)
            lilv_instance_activate(inst);

    return true;
}

void Lv2Fx::ensureBuffers(int len)
{
    if (len <= mBufLen)
        return;
    mBufLen = len;
    mInL.assign(len, 0.0f);
    mInR.assign(len, 0.0f);
    mOutL.assign(len, 0.0f);
    mOutR.assign(len, 0.0f);
    mSilence.assign(len, 0.0f);
    mSink.assign(len, 0.0f);
}

void Lv2Fx::setSampleRate(double sampleRate)
{
    if (std::fabs(sampleRate - mSampleRate) < 1.0 || !mPlugin)
        return;
    // Re-instantiate at the new rate, preserving current parameter values.
    const QList<float> vals = paramValues();
    stopWorker();               // no work() in flight against the old instances
    for (LilvInstance *inst : mInst) {
        if (inst) { lilv_instance_deactivate(inst); lilv_instance_free(inst); }
    }
    mInst[0] = mInst[1] = nullptr;
    mWorkerIface = nullptr;
    mSampleRate = sampleRate;
    buildFeatureList(0);
    mInst[0] = lilv_plugin_instantiate(mPlugin, mSampleRate, mFeatureList[0]);
    if (mMono) {
        buildFeatureList(1);
        mInst[1] = lilv_plugin_instantiate(mPlugin, mSampleRate, mFeatureList[1]);
    }
    mWorkerIface = mInst[0] ? static_cast<const LV2_Worker_Interface *>(
        lilv_instance_get_extension_data(mInst[0], LV2_WORKER__interface)) : nullptr;
    startWorker();
    for (int c = 0; c < (int)mCtrlIdx.size(); c++)
        for (LilvInstance *inst : mInst)
            if (inst) lilv_instance_connect_port(inst, mCtrlIdx[c], &mCtrlVal[mCtrlIdx[c]]);
    for (LilvInstance *inst : mInst)
        if (inst) lilv_instance_activate(inst);
    setParamValues(vals);
}

void Lv2Fx::processBlock(float *left, float *right, int len)
{
    if (!_on || !mInst[0])
        return;
    ensureBuffers(len);

    if (mMono) {
        // Two instances keep independent state for L and R.
        std::copy(left,  left  + len, mInL.begin());
        std::copy(right, right + len, mInR.begin());
        lilv_instance_connect_port(mInst[0], mAudioIn[0],  mInL.data());
        lilv_instance_connect_port(mInst[0], mAudioOut[0], mOutL.data());
        lilv_instance_connect_port(mInst[1], mAudioIn[0],  mInR.data());
        lilv_instance_connect_port(mInst[1], mAudioOut[0], mOutR.data());
        lilv_instance_run(mInst[0], len);
        lilv_instance_run(mInst[1], len);
        if (mWorkerIface) applyWorkerResponses();
        std::copy(mOutL.begin(), mOutL.begin() + len, left);
        std::copy(mOutR.begin(), mOutR.begin() + len, right);
        return;
    }

    // Single instance: feed L/R into the first two audio inputs.
    std::copy(left,  left  + len, mInL.begin());
    std::copy(right, right + len, mInR.begin());
    for (int k = 0; k < (int)mAudioIn.size(); k++) {
        float *buf = (k == 0) ? mInL.data() : (k == 1) ? mInR.data() : mSilence.data();
        lilv_instance_connect_port(mInst[0], mAudioIn[k], buf);
    }
    for (int k = 0; k < (int)mAudioOut.size(); k++) {
        float *buf = (k == 0) ? mOutL.data() : (k == 1) ? mOutR.data() : mSink.data();
        lilv_instance_connect_port(mInst[0], mAudioOut[k], buf);
    }
    lilv_instance_run(mInst[0], len);
    if (mWorkerIface) applyWorkerResponses();

    std::copy(mOutL.begin(), mOutL.begin() + len, left);
    const bool stereoOut = mAudioOut.size() >= 2;
    std::copy((stereoOut ? mOutR : mOutL).begin(),
              (stereoOut ? mOutR : mOutL).begin() + len, right);
}

void Lv2Fx::setParam(int i, float v)
{
    if (i < 0 || i >= (int)mParams.size())
        return;
    Param &p = mParams[i];
    if (v < p.min) v = p.min;
    if (v > p.max) v = p.max;
    if (p.isToggle)  v = (v >= 0.5f) ? 1.0f : 0.0f;
    if (p.isInteger) v = std::round(v);
    p.value = v;
    mCtrlVal[mCtrlIdx[mParamCtrl[i]]] = v;
}

QList<float> Lv2Fx::paramValues() const
{
    QList<float> v;
    for (const Param &p : mParams)
        v.append(p.value);
    return v;
}

void Lv2Fx::setParamValues(const QList<float> &v)
{
    for (int i = 0; i < v.size() && i < (int)mParams.size(); i++)
        setParam(i, v[i]);
}

// ---- LV2 Worker (work:schedule) ----------------------------------------

void Lv2Fx::buildFeatureList(int slot)
{
    mWorkerSchedule[slot].handle        = &mCtx[slot];
    mWorkerSchedule[slot].schedule_work = &Lv2Fx::scheduleWork;
    mWorkerFeature[slot].URI  = LV2_WORKER__schedule;
    mWorkerFeature[slot].data = &mWorkerSchedule[slot];

    LV2_Feature *const *hostFeats = mHost.features();   // [map, unmap, null]
    int nf = 0;
    for (int i = 0; hostFeats[i] && nf < 6; i++)
        mFeatureList[slot][nf++] = const_cast<LV2_Feature *>(hostFeats[i]);
    mFeatureList[slot][nf++] = &mWorkerFeature[slot];
    mFeatureList[slot][nf]   = nullptr;
}

// Called by the plugin (audio thread) to schedule background work; we copy the
// blob and hand it to the worker thread, tagged with the instance slot.
LV2_Worker_Status Lv2Fx::scheduleWork(LV2_Worker_Schedule_Handle h,
                                      uint32_t size, const void *data)
{
    SchedCtx *ctx = static_cast<SchedCtx *>(h);
    Lv2Fx *self = ctx->self;
    {
        std::lock_guard<std::mutex> lk(self->mWorkMutex);
        self->mWorkRequests.emplace_back(
            ctx->slot,
            QByteArray(reinterpret_cast<const char *>(data), static_cast<int>(size)));
    }
    self->mWorkCv.notify_one();
    return LV2_WORKER_SUCCESS;
}

// Called by the plugin's work() (worker thread) to return a response, delivered
// to work_response() on the audio thread. Tagged with the instance slot.
LV2_Worker_Status Lv2Fx::workerRespond(LV2_Worker_Respond_Handle h,
                                       uint32_t size, const void *data)
{
    SchedCtx *ctx = static_cast<SchedCtx *>(h);
    Lv2Fx *self = ctx->self;
    std::lock_guard<std::mutex> lk(self->mRespMutex);
    self->mWorkResponses.emplace_back(
        ctx->slot,
        QByteArray(reinterpret_cast<const char *>(data), static_cast<int>(size)));
    return LV2_WORKER_SUCCESS;
}

void Lv2Fx::workerLoop()
{
    for (;;) {
        std::pair<int, QByteArray> req;
        {
            std::unique_lock<std::mutex> lk(mWorkMutex);
            mWorkCv.wait(lk, [this] { return mWorkerStop || !mWorkRequests.empty(); });
            if (mWorkerStop && mWorkRequests.empty())
                return;
            req = mWorkRequests.front();
            mWorkRequests.pop_front();
        }
        LilvInstance *inst = mInst[req.first];
        if (inst && mWorkerIface && mWorkerIface->work)
            mWorkerIface->work(lilv_instance_get_handle(inst),
                               &Lv2Fx::workerRespond, &mCtx[req.first],
                               static_cast<uint32_t>(req.second.size()),
                               req.second.constData());
    }
}

void Lv2Fx::applyWorkerResponses()
{
    if (!mWorkerIface)
        return;
    std::deque<std::pair<int, QByteArray>> resp;
    {
        std::lock_guard<std::mutex> lk(mRespMutex);
        resp.swap(mWorkResponses);
    }
    for (const auto &r : resp) {
        LilvInstance *inst = mInst[r.first];
        if (inst && mWorkerIface->work_response)
            mWorkerIface->work_response(lilv_instance_get_handle(inst),
                                        static_cast<uint32_t>(r.second.size()),
                                        r.second.constData());
    }
    if (mWorkerIface->end_run)
        for (LilvInstance *inst : mInst)
            if (inst)
                mWorkerIface->end_run(lilv_instance_get_handle(inst));
}

void Lv2Fx::startWorker()
{
    if (!mWorkerIface)      // only plugins that expose a worker interface need it
        return;
    mWorkerStop = false;
    mWorkerThread = std::thread(&Lv2Fx::workerLoop, this);
}

void Lv2Fx::stopWorker()
{
    if (!mWorkerThread.joinable())
        return;
    {
        std::lock_guard<std::mutex> lk(mWorkMutex);
        mWorkerStop = true;
    }
    mWorkCv.notify_one();
    mWorkerThread.join();
    mWorkRequests.clear();
    mWorkResponses.clear();
}
