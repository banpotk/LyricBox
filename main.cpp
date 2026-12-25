#include "MainWindow.h"

#include <QApplication>
#include <QFile>
#include <QSplashScreen>
#include <QDirIterator>
#include <QMetaType>
#include <QStyleFactory>
#include <QStyleHints>

#include "version.h"
#include "Config.h"
#include "Utils.h"

#include <QFontDatabase>

void registerMetaType();

void checkDatabase(QSplashScreen *splash, SongDatabase *db);
void loadSoundfonts(QSplashScreen *splash, MidiSynthesizer *synth);

int main(int argc, char *argv[])
{
#ifdef __linux__
    // ใช้ไดอะล็อกเปิด/เลือกไฟล์-โฟลเดอร์ของระบบ (GNOME/KDE ผ่าน xdg-desktop-portal)
    // แทนไดอะล็อกของ Qt เอง — ต้องตั้งก่อนสร้าง QApplication และเฉพาะตอนมี D-Bus session
    if (qgetenv("QT_QPA_PLATFORMTHEME").isEmpty() && !qgetenv("DBUS_SESSION_BUS_ADDRESS").isEmpty())
        qputenv("QT_QPA_PLATFORMTHEME", "xdgdesktopportal");
#endif
    QApplication a(argc, argv);

    QCoreApplication::setApplicationName(VER_PRODUCTNAME_STR);
    QCoreApplication::setApplicationVersion(VER_FILEVERSION_STR);
    QCoreApplication::setOrganizationName(VER_COMPANYNAME_STR);
    QCoreApplication::setOrganizationDomain(VER_COMPANYDOMAIN_STR);
    // ต้องตรงกับชื่อไฟล์ .desktop (AppImage + Flatpak) ไม่งั้น GNOME จับคู่หน้าต่างกับไอคอน/ชื่อแอปไม่ได้
    a.setDesktopFileName("com.itcountrythai.LyricBox");

    registerMetaType();

    QPixmap *pixmap = new QPixmap(":/Icons/App/splash.png");
    QSplashScreen *splash = new QSplashScreen(*pixmap);
    splash->show();
    qApp->processEvents();

    splash->showMessage("กำลังเริ่มโปรแกรม...", Qt::AlignBottom|Qt::AlignRight);
    qApp->processEvents();

    { // One-time migration: move the pre-rename data dir to the new name.
        if (QDir(QDir::homePath() + "/.HandyKaraoke").exists() &&
            !QDir(ALL_DATA_DIR_PATH).exists())
        {
            QDir::home().rename(".HandyKaraoke", ".LyricBox");
        }

        // Rename the old settings file so existing preferences are kept.
        QString oldConf = CONFIG_DIR_PATH + "/HandyKaraoke.conf";
        if (QFile::exists(oldConf) && !QFile::exists(CONFIG_APP_FILE_PATH))
            QFile::rename(oldConf, CONFIG_APP_FILE_PATH);
    }

    { // Config Dir
        QDir dir(TEMP_DIR_PATH);
        if (!dir.exists())
            dir.mkpath(TEMP_DIR_PATH);

        dir.setPath(ALL_DATA_DIR_PATH);
        if (!dir.exists())
            dir.mkpath(ALL_DATA_DIR_PATH);

        dir.setPath(CONFIG_DIR_PATH);
        if (!dir.exists())
            dir.mkpath(CONFIG_DIR_PATH);
    }

    { // set style
        // ค่า Theme/Fusion เก็บใน LyricBox.conf เหมือนค่าตั้งค่าอื่น ๆ
        // (เดิมเก็บใน Style.ini สัมพัทธ์กับโฟลเดอร์ปัจจุบัน ทำให้ค่าหาย/ไม่ถูกอ่านเมื่อเปิดจากโฟลเดอร์อื่น)
        QSettings conf(CONFIG_APP_FILE_PATH, QSettings::IniFormat);

        // โยกย้ายค่าจาก Style.ini แบบเดิม (ถ้ายังไม่มีใน LyricBox.conf) มาเก็บไว้ครั้งเดียว
        if (!conf.contains("Theme") && !conf.contains("Fusion")) {
            QSettings legacy("Style.ini", QSettings::IniFormat);
            if (legacy.contains("Theme"))
                conf.setValue("Theme", legacy.value("Theme"));
            if (legacy.contains("Fusion"))
                conf.setValue("Fusion", legacy.value("Fusion"));
            conf.sync();
        }

        const bool useFusion = conf.value("Fusion", true).toBool();

        // Theme: "System" (default) follows the OS light/dark preference,
        // "Light"/"Dark" force a fixed theme. Palette theming needs Fusion.
        const QString themePref = conf.value("Theme", "System").toString();

        // ค่า Light/Dark ที่ผู้ใช้เลือกชัด ๆ ต้องบังคับใช้ Fusion เพื่อให้พาเลตต์มีผลตามที่เลือก
        if (useFusion || themePref == "Light" || themePref == "Dark") {
            a.setStyle(QStyleFactory::create("Fusion"));

            Utils::applyTheme(themePref);

            // Follow live OS theme changes whenever the user is tracking the
            // system. Re-read the pref so switching to "System" at runtime
            // (via Settings) also starts following without a restart.
            QObject::connect(a.styleHints(), &QStyleHints::colorSchemeChanged, &a,
                             [](Qt::ColorScheme) {
                QSettings conf(CONFIG_APP_FILE_PATH, QSettings::IniFormat);
                if (conf.value("Theme", "System").toString() == "System")
                    Utils::applyTheme("System");
            });
        }
    }


    // Add font for linux
    QFontDatabase::addApplicationFont(":/Fonts/THSarabunNew/THSarabunNew Bold.ttf");
    //----------------------------------

    MainWindow w;
    w.setWindowIcon(QIcon(":/Icons/App/icon.png"));

    checkDatabase(splash, w.database());
    loadSoundfonts(splash, w.midiPlayer()->midiSynthesizer());

    splash->showMessage("Scanning LADSPA / LV2 plugins ...", Qt::AlignBottom|Qt::AlignRight);
    qApp->processEvents();
    w.midiPlayer()->midiSynthesizer()->scanPlugins();
    w.synthMixerDialog()->setFXToSynth();

    w.show();

    splash->finish(&w);

    delete splash;
    delete pixmap;

    return a.exec();
}

void registerMetaType()
{
    qRegisterMetaType<InstrumentType>("InstrumentType");

    //<QList<int>>("QList<int>");
    qRegisterMetaType<QList<int>>("QList<int>");

    //qRegisterMetaType<QList<uint>>("QList<uint>");
    qRegisterMetaType<QList<uint>>("QList<uint>");

    //qRegisterMetaType<QList<float>>("QList<float>");
    qRegisterMetaType<QList<float>>("QList<float>");

    //qRegisterMetaType<QList<bool>>("QList<bool>");
    qRegisterMetaType<QList<bool>>("QList<bool>");

    //qRegisterMetaType<QList<QList<float>>>("QList<QList<float>>");
    qRegisterMetaType<QList<QList<float>>>("QList<QList<float>>");

    qRegisterMetaType<QList<QByteArray>>("QList<QByteArray>>");
}

void checkDatabase(QSplashScreen *splash, SongDatabase *db)
{
    if (db->isNewVersion())
        return;

    splash->showMessage("กำลังปรับปรุงฐานข้อมูลเพลง", Qt::AlignBottom|Qt::AlignRight);
    qApp->processEvents();

    db->updateToNewVersion();
}

void loadSoundfonts(QSplashScreen *splash, MidiSynthesizer *synth)
{
    QSettings settings(CONFIG_APP_FILE_PATH, QSettings::IniFormat);

    synth->setLoadAllSoundfont(settings.value("SynthSoundfontsLoadAll", false).toBool());

    // set soundfont to synth
    QStringList sfList = settings.value("SynthSoundfonts", QStringList()).toStringList();
    settings.beginReadArray("SynthSoundfontsVolume");
    for (int i=0; i<sfList.count(); i++)
    {
        settings.setArrayIndex(i);
        int volume = settings.value("SoundfontVolume", 100).toInt();

        splash->showMessage("กำลังโหลด : " + QFileInfo(sfList.at(i)).fileName(), Qt::AlignBottom|Qt::AlignRight);
        qApp->processEvents();

        if (synth->addSoundfont(sfList.at(i)))
            synth->setSoundfontVolume(i, volume / 100.0f);
    }
    settings.endArray();


    // set Map soundfont
    for (int i = 0; i < SF_PRESET_COUNT; i++) {
        QString sfKey = "SynthSoundfontsMap";
        QString drKey = "SynthSoundfontsDrumMap";
        if (i > 0) {
            sfKey = sfKey + QString::number(i);
            drKey = drKey + QString::number(i);
        }
        QList<int> sfMap     = settings.value(sfKey).value<QList<int>>();
        QList<int> sfDrumMap = settings.value(drKey).value<QList<int>>();

        if (sfMap.count() == 0)
            sfMap = synth->getMapSoundfontIndex(i);
        if (sfDrumMap.count() == 0)
            sfDrumMap = synth->getDrumMapSfIndex(i);

        synth->setMapSoundfontIndex(i, sfMap, sfDrumMap);
    }
}

