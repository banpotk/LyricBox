#include "Midi/LadspaHost.h"
#include "Midi/LadspaFx.h"

#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QProcessEnvironment>

#include <dlfcn.h>

LadspaHost &LadspaHost::instance()
{
    static LadspaHost inst;
    return inst;
}

LadspaHost::LadspaHost()
{
    scan();
}

void LadspaHost::scan()
{
    QStringList dirs;
    const QString env = QProcessEnvironment::systemEnvironment().value("LADSPA_PATH");
    if (!env.isEmpty())
        dirs = env.split(':', Qt::SkipEmptyParts);
    else
        dirs << "/usr/lib64/ladspa" << "/usr/lib/ladspa"
             << "/usr/local/lib/ladspa" << QDir::homePath() + "/.ladspa";

    for (const QString &d : dirs)
        scanDir(d);
}

void LadspaHost::scanDir(const QString &dir)
{
    QDir qd(dir);
    if (!qd.exists())
        return;
    const QStringList sos = qd.entryList(QStringList() << "*.so", QDir::Files);
    for (const QString &so : sos) {
        const QString path = qd.absoluteFilePath(so);
        void *h = dlopen(path.toUtf8().constData(), RTLD_NOW | RTLD_LOCAL);
        if (!h) {
            // ข้ามไฟล์ที่โหลดไม่ได้ (เช่น dependency ของตัวปลั๊กอินขาด) ไม่ให้ทั้งโปรแกรมพัง
            const char *err = dlerror();
            qWarning() << "LyricBox: โหลด LADSPA plugin ไม่ได้, ข้ามไป:" << path
                       << (err ? err : "");
            continue;
        }
        auto fn = reinterpret_cast<LADSPA_Descriptor_Function>(dlsym(h, "ladspa_descriptor"));
        if (!fn) { dlclose(h); continue; }

        mDescFn.insert(path, fn);   // keep the handle mapped (never dlclose)
        for (unsigned long idx = 0; ; idx++) {
            const LADSPA_Descriptor *d = fn(idx);
            if (!d)
                break;
            int aIn = 0, aOut = 0;
            for (unsigned long p = 0; p < d->PortCount; p++) {
                const LADSPA_PortDescriptor pd = d->PortDescriptors[p];
                if (LADSPA_IS_PORT_AUDIO(pd)) {
                    if (LADSPA_IS_PORT_INPUT(pd))  aIn++;
                    if (LADSPA_IS_PORT_OUTPUT(pd)) aOut++;
                }
            }
            if (aIn >= 1 && aOut >= 1) {
                LadspaPluginInfo info;
                info.label = QString::fromUtf8(d->Label);
                info.path  = path;
                info.id    = path + "|" + info.label;
                info.name  = QString::fromUtf8(d->Name);
                info.audioIn = aIn;
                info.audioOut = aOut;
                mEffects.push_back(info);
            }
        }
    }
}

const LadspaPluginInfo *LadspaHost::info(const QString &id) const
{
    for (const LadspaPluginInfo &i : mEffects)
        if (i.id == id)
            return &i;
    return nullptr;
}

const LADSPA_Descriptor *LadspaHost::descriptor(const QString &id) const
{
    const int sep = id.lastIndexOf('|');
    if (sep < 0)
        return nullptr;
    const QString path = id.left(sep);
    const QString label = id.mid(sep + 1);
    auto it = mDescFn.find(path);
    if (it == mDescFn.end())
        return nullptr;
    LADSPA_Descriptor_Function fn = it.value();
    for (unsigned long idx = 0; ; idx++) {
        const LADSPA_Descriptor *d = fn(idx);
        if (!d)
            break;
        if (label == QString::fromUtf8(d->Label))
            return d;
    }
    return nullptr;
}

LadspaFx *LadspaHost::createFx(const QString &id, double sampleRate)
{
    const LADSPA_Descriptor *d = descriptor(id);
    if (!d)
        return nullptr;
    LadspaFx *fx = new LadspaFx();
    if (!fx->load(id, d, sampleRate)) {
        delete fx;
        return nullptr;
    }
    return fx;
}
