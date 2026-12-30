#include "MainWindow.h"
#include "ui_MainWindow.h"

#include <QTime>
#include <QMenu>
#include <QCloseEvent>
#include <QMessageBox>
#include <QDir>
#include <QDirIterator>
#include <QFileDialog>
#include <QTemporaryFile>
#include <QWindow>
#include <QScreen>
#include <QRegularExpression>

#include "Config.h"
#include "Utils.h"
#include "DrumPadsKey.h"
#include "SettingsDialog.h"
#include "Midi/MidiFile.h"
#if __has_include("Midi/HNKFile.h")
#include "Midi/HNKFile.h"
#define have_hnk 1
#else
#define have_hnk 0
#endif
#if __has_include("Midi/EMKFile.h")
#include "Midi/EMKFile.h"
#define have_emk 1
#else
#define have_emk 0
#endif
#if __has_include("Midi/SMDFile.h")
#include "Midi/SMDFile.h"
#define have_smd 1
#else
#define have_smd 0
#endif
#if __has_include("Midi/MKKFile.h")
#include "Midi/MKKFile.h"
#define have_mkk 1
#else
#define have_mkk 0
#endif
#include "Dialogs/AboutDialog.h"
#include "Dialogs/MapSoundfontDialog.h"
#include "MedleyLoader.h"
#include "Dialogs/MedleyDialog.h"
#include "Dialogs/HotkeysDialog.h"
#include "Dialogs/MapChannelDialog.h"
#include "Dialogs/BusDialog.h"
#include "Dialogs/SpeakerDialog.h"
#include "Dialogs/Equalizer31BandDialog.h"
#include "Dialogs/Chorus2Dialog.h"
#include "Dialogs/Reverb2Dialog.h"
#include "Dialogs/DeleteSongDialog.h"



MainWindow::MainWindow(QWidget *parent) :
    QMainWindow(parent),
    ui(new Ui::MainWindow)
{

    // A transparent karaoke background needs an alpha-capable top-level
    // surface. Set this before the window is shown; changing it afterwards is
    // not reliably supported by Qt/window managers.
    setAttribute(Qt::WA_TranslucentBackground);

    // List audio device and Init BASS
    // FluidSynth backend: enumerate real PulseAudio/PipeWire sinks (no BASS, so
    // BASS never grabs the ALSA device). Keeps the same outDevices contract the
    // Settings combo + setDefaultDevice expect (index 0 = "No sound").
    int linuxDefaultDev = MidiSynthesizer::enumerateAudioDevices();


    bgWidget = new Background(this);
    // The lyrics are painted on top of the background widget. Keeping the
    // lyrics as a child of the background (instead of a sibling above it) makes
    // Qt repaint the background behind the lyrics whenever a text area is
    // repainted. Without that, a fractional-DPI repaint can leave unpainted
    // (transparent) pixel rows in the translucent surface, which show up as
    // thin lines of the desktop through the window.
    lyrWidget = new LyricsWidget(bgWidget);
    updateDetail = new Detail(this);

    ui->setupUi(this);


    settings = new QSettings(CONFIG_APP_FILE_PATH, QSettings::IniFormat);

    // lang
    QString lang = settings->value("Language", "th").toString();
    if (lang == "en")
        setEngLang();

    QString ncn = settings->value("NCNPath", QDir::currentPath() + "/Songs/NCN").toString();
#if have_hnk || have_emk || have_smd || have_mkk
    QString hnk = settings->value("HNKPath", QDir::currentPath() + "/Songs/HNK").toString();
#endif
    QString kar = settings->value("KARPath", QDir::currentPath() + "/Songs/KAR").toString();

    db = new SongDatabase();
    db->setNcnPath(ncn);
#if have_hnk || have_emk || have_smd || have_mkk
    db->setHNKPath(hnk);
    // โฟลเดอร์แยกต่อชนิด (ว่าง = ใช้โฟลเดอร์ HNK แทนโดยอัตโนมัติใน getter ของ SongDatabase)
    db->setEMKPath(settings->value("EMKPath", "").toString());
    db->setSMDPath(settings->value("SMDPath", "").toString());
    db->setMKKPath(settings->value("MKKPath", "").toString());
#endif
    db->setKarPath(kar);


    timer1 = new QTimer();
    timer2 = new QTimer();
    timer2->setSingleShot(true);

    positionTimer = new QTimer(this);
    positionTimer->setInterval(30);

    lyricsTimer = new QTimer(0);
    lyricsTimer->setInterval(30);

    detailTimer = new QTimer();
    detailTimer->setSingleShot(true);

    player = new MidiPlayer();

    locale = QLocale(QLocale::English, QLocale::UnitedStates);

    { // Channel Mixer
        bool lck = settings->value("ChMixLock", false).toBool();

        ui->chMix->setLock(lck);
        ui->chMix->setPlayer(player);

        if (lck) {
            ui->chMix->setLock(true);
            ui->chMix->show();
            ui->expandChMix->show();
        }
        else {
            ui->chMix->setLock(false);
            ui->chMix->hide();
            ui->expandChMix->hide();
        }

        connect(ui->chMix, SIGNAL(lockChanged(bool)), this, SLOT(onChMixLockChanged(bool)));
        connect(ui->chMix, SIGNAL(mouseLeaved()), this, SLOT(onChMixMouseLeaved()));
    }


    { // UI window size
        int sTime = settings->value("SearchTimeout", 5).toInt();
        int pTime = settings->value("PlaylistTimeout", 5).toInt();
        setSearchTimeout(sTime);
        setPlaylistTimeout(pTime);

        bool removeList  = settings->value("RemoveFromPlaylist", true).toBool();
        bool aPlayNext   = settings->value("AutoPlayNext", true).toBool();
        remove_playlist = removeList;
        auto_playnext = aPlayNext;

        int bg = settings->value("BackgroundType", 0).toInt();
        QString bgColor = settings->value("BackgroundColor", "#515151").toString();
        QString bgImg = settings->value("BackgroundImage", "").toString();
        int bgTransparency = settings->value("BackgroundTransparency", 50).toInt();
        bgWidget->setBackgroundType((Background::BackgroundType)bg);
        bgWidget->setBackgroundColor(bgColor);
        bgWidget->setBackgroundImage(bgImg);
        bgWidget->setBackgroundTransparency(bgTransparency);

        int w       = settings->value("WindowWidth", this->minimumWidth()).toInt();
        int h       = settings->value("WindowHeight", this->minimumHeight()).toInt();
        // อย่าให้ขนาดที่บันทึกไว้เกินจอปัจจุบัน (เช่นจอเล็ก 1024x600 ที่ย้ายมาใช้ทีหลัง)
        if (const QScreen *scr = QGuiApplication::primaryScreen()) {
            const QRect avail = scr->availableGeometry();
            w = qMin(w, avail.width());
            h = qMin(h, avail.height());
        }
        bool maximum= settings->value("WindowMaximized", false).toBool();
        bool full   = settings->value("WindowFullScreen", false).toBool();

        this->resize(w, h);
        if (maximum) {
            this->showMaximized();
        } else {
            if (full) {
                this->showFullScreen();
            }
        }
    }


    { // Player
        int oPort   = settings->value("MidiOut", 0).toInt();
        int iPort   = settings->value("MidiIn", -1).toInt();
        int vl      = settings->value("MidiVolume", 50).toInt();
        bool lDrum  = settings->value("MidiLockDrum", false).toBool();
        bool lSnare = settings->value("MidiLockSnare", false).toBool();
        bool lBass  = settings->value("MidiLockBass", false).toBool();
        int synBuf  = settings->value("SynthBuffer", 100).toInt();
        player->midiSynthesizer()->setBufferMs(synBuf);
        // Engine profile + ค่าขั้นสูงอยู่ใน FluidSynth.conf (โฟลเดอร์ Config เดียวกับ LyricBox.conf);
        // คีย์เก่า PerformanceMode ใน LyricBox.conf ถูกย้ายเป็น profile ที่นี่เมื่อเจอครั้งแรก
        {
            MidiSynthesizer *synth = player->midiSynthesizer();
            QSettings fs(CONFIG_FLUIDSYNTH_FILE_PATH, QSettings::IniFormat);
            fs.beginGroup("FluidSynth");
            if (!fs.contains("EngineProfile") && settings->contains("PerformanceMode")) {
                const bool perf = settings->value("PerformanceMode").toBool();
                fs.setValue("EngineProfile", perf ? "performance" : "quality");
                settings->remove("PerformanceMode");
            }
            if (fs.contains("EngineProfile")) {
                const QString k = fs.value("EngineProfile").toString();
                synth->setEngineProfile(
                    k == "performance" ? MidiSynthesizer::EngineProfile::Performance
                    : k == "custom"    ? MidiSynthesizer::EngineProfile::Custom
                                       : MidiSynthesizer::EngineProfile::Quality);
            }
            QMap<QString, QString> values;
            for (const QString &key : fs.childKeys()) {
                if (key != "EngineProfile")
                    values.insert(key, fs.value(key).toString());
            }
            fs.endGroup();
            synth->setAdvancedSettings(values);
        }
        player->setMidiOut(oPort);
        player->setMidiIn(iPort);
        player->setVolume(vl);

        if (lDrum) {
            int ldNum = settings->value("MidiLockDrumNumber", 0).toInt();
            player->setLockDrum(true, ldNum);
        }
        if (lSnare) {
            int lsNum = settings->value("MidiLockSnareNumber", 38).toInt();
            player->setLockSnare(true, lsNum);
        }
        if (lBass) {
            int lbNum = settings->value("MidiLockBassNumber", 32).toInt();
            player->setLockBass(true, lbNum);
        }

        // Midi Channel Mapper
        QList<int> ports = settings->value("MidiChannelMapper").value<QList<int>>();
        if (ports.count() == 16) {
            for (int i=0; i<16; i++) {
                player->setMapChannelOutput(i, ports[i]);
            }
        }

        connect(player, SIGNAL(finished()), this, SLOT(onPlayerThreadFinished()));
        connect(player, SIGNAL(bpmChanged(int)), ui->rhmWidget, SLOT(setBpm(int)));
        connect(player, SIGNAL(nextMedleyStarted()), lyricsTimer, SLOT(stop()));
        connect(player, SIGNAL(nextMedleyStarted()), this, SLOT(onNextMedleyStarted()));
        connect(player, SIGNAL(nextMedleyStarted()), this, SLOT(switchMedleyLyrics()));
        connect(player, SIGNAL(nextMedleyStarted()), this, SLOT(switchMedleyLyrics2()));
        connect(player, SIGNAL(nextMedleyAfterStarted()), lyricsTimer, SLOT(start()));
        connect(player, SIGNAL(nextMedleyAfterStarted()), this, SLOT(onNextMedleyAfterStarted()));
    }


    { // Synth
        MidiSynthesizer *synth = player->midiSynthesizer();

        // Audio out
        int aout = settings->value("SynthDefaultDevice", 1).toInt();
        // The saved index may be a stale BASS device number (sinks differ). If
        // it no longer maps to a sink, fall back to the system default sink.
        if (!synth->setDefaultDevice(aout))
            synth->setDefaultDevice(linuxDefaultDev);

        bool useFX = settings->value("SynthUseFXRC", false).toBool();
        synth->setUseFXRC(useFX);

        // Soundfonts and Soundfonts map
        // move to setup in main function (main.cpp)

        // Synth EQ -> move to SynthMixer
        // Synth chorus -> move to SynthMixer
        // Synth reverb -> move to SynthMixer

        // Create synth mixer
        synthMix = new SynthMixerDialog(this, this);
    }


    { // Lyrics
        const QString defaultLyricsFamily = "TH Sarabun New";
        QString family  = settings->value("LyricsFamily", defaultLyricsFamily).toString();
        int size        = settings->value("LyricsSize", 40).toInt();
        int weight      = settings->value("LyricsWeight", QFont::Bold).toInt();
        bool italic     = settings->value("LyricsItalic", false).toBool();
        bool strikeOut  = settings->value("LyricsStrikeOut", false).toBool();
        bool underline  = settings->value("LyricsUnderline", false).toBool();

        QString tColor  = settings->value("LyricsTextColor", "#f3f378").toString();
        QString tbColor = settings->value("LyricsTextBorderColor", "#000000").toString();
        QString toColor = settings->value("LyricsTextBorderOutColor", "#000000").toString();
        int     tbWidth = settings->value("LyricsTextBorderWidth", 3).toInt();
        int     toWidth = settings->value("LyricsTextBorderOutWidth", 2).toInt();

        QString cColor  = settings->value("LyricsCurColor", "#0000ff").toString();
        QString cbColor = settings->value("LyricsCurBorderColor", "#ffffff").toString();
        QString coColor = settings->value("LyricsCurBorderOutColor", "#000000").toString();
        int     cbWidth = settings->value("LyricsCurBorderWidth", 4).toInt();
        int     coWidth = settings->value("LyricsCurBorderOutWidth", 2).toInt();

        int     line1X  = settings->value("LyricsLine1X", 0).toInt();
        int     line2X  = settings->value("LyricsLine2X", 0).toInt();
        int     line1Y  = settings->value("LyricsLine1Y", 320).toInt();
        int     line2Y  = settings->value("LyricsLine2Y", 170).toInt();
        int     aTime   = settings->value("LyricsAnimationTime", 250).toInt();
        bool   autosize = settings->value("LyricsAutoFontSize", true).toBool();

        QFont f;
        f.setFamily(family);
        f.setPointSize(size);
        f.setWeight(static_cast<QFont::Weight>(weight));
        f.setItalic(italic);
        f.setStrikeOut(strikeOut);
        f.setUnderline(underline);

        lyrWidget->setTextFont(f);
        ui->songDetail->setTextFont(f);
        lyrWidget->setTextColor(QColor(tColor));
        lyrWidget->setTextBorderColor(QColor(tbColor));
        lyrWidget->setTextBorderOutColor(QColor(toColor));
        lyrWidget->setTextBorderWidth(tbWidth);
        lyrWidget->setTextBorderOutWidth(toWidth);

        lyrWidget->setCurColor(QColor(cColor));
        lyrWidget->setCurBorderColor(QColor(cbColor));
        lyrWidget->setCurBorderOutColor(QColor(coColor));
        lyrWidget->setCurBorderWidth(cbWidth);
        lyrWidget->setCurBorderOutWidth(coWidth);

        lyrWidget->setLine1Position(static_cast<LinePosition>(line1X));
        lyrWidget->setLine2Position(static_cast<LinePosition>(line2X));
        lyrWidget->setLine1Y(line1Y);
        lyrWidget->setLine2Y(line2Y);
        lyrWidget->setAnimationTime(aTime);
        lyrWidget->setAutoFontSize(autosize);
    }


    { // Init UI
        this->setWindowTitle(QApplication::applicationName() + "  " + QApplication::applicationVersion());

        Utils::LAST_OPEN_DIR = settings->value("LastOpenDir", QDir::homePath()).toString();

        updateDetail->hide();
        updateDetail->resize(250, 60);
        updateDetail->setText("กำลังปรับปรุงฐานข้อมูล");

        ui->detail->hide();
        ui->frameSearch->hide();
        ui->playlistWidget->hide();
        ui->songDetail->hide();
        ui->songMedley->hide();
        ui->sliderVolume->setValue(player->volume());

        // 249
        ui->playlistWidget->setMinimumHeight(305);
        ui->playlistWidget->setMaximumHeight(305);

        { // Playback control
            ui->btnPlay->setIconFiles(":/Icons/play-white", ":/Icons/play-blue");
            ui->btnPause->setIconFiles(":/Icons/pause-white", ":/Icons/pause-blue");
            ui->btnStop->setIconFiles(":/Icons/stop-white", ":/Icons/stop-blue");
            ui->btnPrevious->setIconFiles(":/Icons/previous-white", ":/Icons/previous-blue");
            ui->btnNext->setIconFiles(":/Icons/next-white", ":/Icons/next-blue");

            ui->btnVolumeMute->setIconFiles(":/Icons/volume-white", ":/Icons/volume-blue");
        }

        { // UI Font in linux
            QString fontName = "TH Sarabun New";
            QFont f = ui->lbSearch->font();
            f.setBold(true);
            f.setFamily(fontName);
            f.setPointSize(f.pointSize() - 12);

            ui->lbSearch->setFont(f);
            ui->lbArtist->setFont(f);
            ui->lbBtw->setFont(f);
            ui->lbId->setFont(f);
            ui->lbName->setFont(f);
            ui->lbTempoKey->setFont(f);
            ui->lbType->setFont(f);

            f.setPointSize(f.pointSize() - 4);
            ui->lbLyrics->setFont(f);
        }

        connect(db, SIGNAL(started()), updateDetail, SLOT(show()));
        connect(db, SIGNAL(finished()), this, SLOT(onDbUpdateFinished()));
        connect(db, SIGNAL(updatePositionChanged(int)), this, SLOT(onDbUpdateChanged(int)));

        connect(timer1, SIGNAL(timeout()), this, SLOT(showCurrentTime()));
        connect(timer2, SIGNAL(timeout()), this, SLOT(hideUIFrame()));

        connect(positionTimer, SIGNAL(timeout()), this, SLOT(onPositiomTimerTimeOut()));
        connect(lyricsTimer, SIGNAL(timeout()), this, SLOT(onLyricsTimerTimeOut()));

        connect(detailTimer, SIGNAL(timeout()), this, SLOT(onDetailTimerTimeout()));

        connect(ui->btnPause, SIGNAL(clicked()), this, SLOT(pause()));
        connect(ui->btnStop, SIGNAL(clicked()), this, SLOT(stop()));
        connect(ui->btnNext, SIGNAL(clicked()), this, SLOT(playNext()));
        connect(ui->btnPrevious, SIGNAL(clicked()), this, SLOT(playPrevious()));
        connect(ui->sliderPosition, SIGNAL(sliderPressed()), this, SLOT(onSliderPositionPressed()));
        connect(ui->sliderPosition, SIGNAL(sliderReleased()), this, SLOT(onSliderPositionReleased()));
        connect(ui->sliderVolume, SIGNAL(valueChanged(int)), this, SLOT(onSliderVolumeValueChanged(int)));

        timer1->start(1000);
    }

    // Menu
    connect(this, SIGNAL(customContextMenuRequested(const QPoint&)), this, SLOT(showContextMenu(const QPoint&)));

}

MainWindow::~MainWindow()
{
    stop();



    delete synthMix;

    settings->setValue("LastOpenDir", Utils::LAST_OPEN_DIR);
    settings->setValue("MidiVolume", ui->sliderVolume->value());
    if (this->isFullScreen()) {
        settings->setValue("WindowFullScreen", true);
        settings->setValue("WindowMaximized", false);
    } else if (this->isMaximized()) {
        settings->setValue("WindowFullScreen", false);
        settings->setValue("WindowMaximized", true);
    } else {
        settings->setValue("WindowFullScreen", false);
        settings->setValue("WindowMaximized", false);
        settings->setValue("WindowWidth", this->width());
        settings->setValue("WindowHeight", this->height());
    }

    foreach (Song *s, playlist) {
        delete s;
    }

    if (medleyLoader != nullptr) {
        medleyLoader->wait();
    }

    delete player;

    delete detailTimer;

    delete lyricsTimer;
    delete positionTimer;
    delete timer2;
    delete timer1;

    delete db;
    delete settings;


    delete ui;

    delete updateDetail;
    delete lyrWidget;
    delete bgWidget;

}

void MainWindow::play(int index, int position)
{
    if (player->isUseMedley() && player->isPlayerPlaying()
            && index >= 0 && index < playlist.size()) {
        loadNextMedley(playlist[index]);
        connect(medleyLoader, &MedleyLoader::finished, [this, index](){
            MidiSequencer *seq = player->midiSequencer();
            seq->setEndTick(seq->midiFile()->tickFromBar(seq->currentBar() + 1));
            playingIndex = index - 1;
        });
        return;
    }

    stop();
    if (index == -1 && playingSong.id() != "")
    {
        lyrWidget->reset();
        lyrWidget->show();
        if (secondLyr != nullptr)
        {
            secondLyr->reset();
            secondLyr->show();
        }
        if (position > 0)
        {
            lyrWidget->setSeekPositionCursor(position);
            if (secondLyr != nullptr)
                secondLyr->setSeekPositionCursor(position);
        }


        if (position > 0)
            player->setPositionTick(position);

        player->play();
        positionTimer->start();
        lyricsTimer->start();
        return;
    }

    Song *s = playlist[index];
    playingSong = *s;
    playingIndex = index;

    if (remove_playlist) {
        delete s; // delete playlist in "index"
        playlist.removeAt(index);
        ui->playlistWidget->removeRow(index);
        playingIndex = -1;
    }


    // NCN File
    if (playingSong.songType() == "NCN")
    {
        QString p = db->ncnPath() + playingSong.path();
        if (!player->load(p, true)) {
            QMessageBox::warning(this, tr("ไม่สามารถเล่นเพลงได้"),
                                 tr("ไม่มีไฟล์ ") + p +
                                 tr("\nหรือไฟล์อาจเสียหายไม่สามารถอ่านได้"), QMessageBox::Ok);
            return;
        }

        QString curPath = db->getCurFilePath(p);
        if (curPath == "" || !QFile::exists(curPath)) {
            QMessageBox::warning(this, tr("ไม่สามารถเล่นเพลงได้"),
                                 tr("ไม่มีไฟล์ Cursor รหัส ") + playingSong.id() +
                                 tr("\nหรือไฟล์อาจเสียหายไม่สามารถอ่านได้"), QMessageBox::Ok);
            return;
        }

        QString lyrPath = db->getLyrFilePath(p);
        if (lyrPath == "" || !QFile::exists(lyrPath)) {
            QMessageBox::warning(this, tr("ไม่สามารถเล่นเพลงได้"),
                                 tr("ไม่มีไฟล์ Lyrics รหัส ") + playingSong.id() +
                                 tr("\nหรือไฟล์อาจเสียหายไม่สามารถอ่านได้"), QMessageBox::Ok);
            return;
        }

        lyrWidget->setLyrics(Utils::readLyrics(lyrPath),
            Utils::readCurFile(curPath, player->midiFile()->resorution()));

    }
#if have_hnk || have_emk || have_smd || have_mkk
    else if (playingSong.songType() == "HNK" || playingSong.songType() == "EMK"
          || playingSong.songType() == "SMD" || playingSong.songType() == "MKK")
    {
        // Both archive formats use the existing HNK song directory.
        QString p = db->archivePath(playingSong.songType()) + playingSong.path();
        if (!QFile::exists(p)) {
            QMessageBox::warning(this, tr("ไม่สามารถเล่นเพลงได้"),
                                 tr("ไม่มีไฟล์ ") + p, QMessageBox::Ok);
            return;
        }

        QFile archive(p);
        QByteArray midData, lyrData, curData;
        if (archive.open(QIODevice::ReadOnly)) {
#if have_hnk
            if (playingSong.songType() == "HNK") {
                midData = HNKFile::midData(&archive);
                lyrData = HNKFile::lyrData(&archive);
                curData = HNKFile::curData(&archive);
            }
#endif
#if have_emk
            if (playingSong.songType() == "EMK") {
                midData = EMKFile::midData(&archive);
                lyrData = EMKFile::lyrData(&archive);
                curData = EMKFile::curData(&archive);
            }
#endif
#if have_smd
            if (playingSong.songType() == "SMD") {
                midData = SMDFile::midData(&archive);
                lyrData = SMDFile::lyrData(&archive);
                curData = SMDFile::curData(&archive);
            }
#endif
#if have_mkk
            if (playingSong.songType() == "MKK") {
                midData = MKKFile::midData(&archive);
                lyrData = MKKFile::lyrData(&archive);
                curData = MKKFile::curData(&archive);
            }
#endif
        }

        QTemporaryFile mid(QDir::tempPath() + "/LyricBox-XXXXXX.mid");
        // CUR ขนาดเลขคี่ (พบบางไฟล์ HNK เช่น 11372): ไบต์สุดท้ายที่เกินคู่จะถูกข้ามตอนอ่านค่าเคอร์เซอร์
        // ไม่ถือว่าไฟล์เสียหาย ดังนั้นไม่เช็คขนาดคู่ตรงนี้
        if (midData.isEmpty() || lyrData.isEmpty() || curData.isEmpty()
            || !mid.open()
            || mid.write(midData) != midData.size() || !mid.flush()) {
            QMessageBox::warning(this, tr("ไม่สามารถเล่นเพลงได้"),
                                 tr("ไฟล์อาจเสียหายไม่สามารถอ่านได้"), QMessageBox::Ok);
            return;
        }
        mid.close();

        if (!player->load(mid.fileName(), true)) {
            QMessageBox::warning(this, tr("ไม่สามารถเล่นเพลงได้"),
                                 tr("ไฟล์อาจเสียหายไม่สามารถอ่านได้"), QMessageBox::Ok);
            return;
        }

        lyrWidget->setLyrics(Utils::readLyrics(lyrData),
            Utils::readCurFile(curData, player->midiFile()->resorution()));

    }
#endif
    else if (playingSong.songType() == "KAR")
    {
        // KAR file
        QString p = db->karPath() + playingSong.path();
        if (!QFile::exists(p)) {
            QMessageBox::warning(this, tr("ไม่สามารถเล่นเพลงได้"),
                                 tr("ไม่มีไฟล์ ") + p, QMessageBox::Ok);
            return;
        }

        if (!player->load(p, false)) {
            QMessageBox::warning(this, tr("ไม่สามารถเล่นเพลงได้"),
                                 tr("ไฟล์อาจเสียหายไม่สามารถอ่านได้"), QMessageBox::Ok);
            return;
        }

        lyrWidget->setLyrics(player->midiFile()->lyrics(), player->midiFile()->lyricsCursor());
    }
    else
    {
        return;
    }

    if (secondLyr != nullptr)
        secondLyr->setLyrics(lyrWidget->lyrData(), lyrWidget->curData());

    onPlayerDurationTickChanged(player->durationTick());
    onPlayerDurationMSChanged(player->durationMs());


    // RHM
    ui->rhmWidget->setBeat(MidiHelper::calculateBeats(player->midiFile()), player->beatCount());

    ui->frameSearch->hide();
    ui->playlistWidget->hide();
    ui->chMix->hide();
    ui->expandChMix->hide();

    // SongDetail
    ui->songDetail->setDetail(&playingSong);
    ui->songDetail->adjustSize();
    ui->songDetail->show();
    timer2->start(songDetail_timeout);

    player->setBpmSpeed(playingSong.bpmSpeed());
    player->setTranspose(playingSong.transpose());

    if (player->isUseMedley()) {
        player->midiSequencer()->setCutStartBar(playingSong.cutStartBar());
        player->midiSequencer()->setCutEndBar(playingSong.cutEndBar());

        lyrWidget->setSeekPositionCursor(player->positionTick());
        if (secondLyr != nullptr)
            secondLyr->setSeekPositionCursor(player->positionTick());
    }

    player->play();

    lyrWidget->show();

    if (secondLyr != nullptr)
        secondLyr->show();
    positionTimer->start();
    lyricsTimer->start();

    if (player->isUseMedley() && (playlist.size() > (playingIndex + 1))) {
        loadNextMedley(playlist[playingIndex + 1]);
    }
}

void MainWindow::pause()
{
    positionTimer->stop();
    lyricsTimer->stop();
    lyrWidget->stopAnimation();
    if (secondLyr != nullptr)
        secondLyr->stopAnimation();
    player->stop();

}

void MainWindow::resume()
{
    player->play();
    positionTimer->start();
    lyricsTimer->start();

}

void MainWindow::stop()
{
    positionTimer->stop();
    lyricsTimer->stop();
    player->stop(true);

    ui->sliderPosition->setValue(0);
    lyrWidget->hide();
    lyrWidget->reset();
    if (secondLyr != nullptr) {
        secondLyr->hide();
        secondLyr->reset();
    }
    ui->sliderPosition->setValue(0);
    onPlayerPositionMSChanged(0);

    ui->rhmWidget->reset();

}

void MainWindow::playNext()
{
    if (playlist.count() > 0 && playingIndex < playlist.count()-1) {
        play(playingIndex+1);
    } else {
        stop();
    }
}

void MainWindow::playPrevious()
{
    if (playingIndex > 0 && playlist.count() > 0) {
        play(playingIndex - 1);
    }
}

void MainWindow::showEvent(QShowEvent *event)
{
    QMainWindow::showEvent(event);


    if (firstShow)
    {
        firstShow = false;
    }
}

void MainWindow::mouseMoveEvent(QMouseEvent *event)
{
    if (ui->chMix->isLock())
        return;

    if (event->pos().y() < 70 && event->pos().x() < 700) {
        showChMix();
    }
}

void MainWindow::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
    bgWidget->resize(ui->centralWidget->size());
    lyrWidget->resize(ui->centralWidget->size());
    updateDetail->move(width() - 260, 70);
    emit resized(event->size());
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    synthMix->close();

    QMessageBox::StandardButton resBtn = QMessageBox::question(
                                            this, tr("ออกจากโปรแกรม"),
                                            tr("ท่านต้องการออกจากโปรแกรม?"),
                                            QMessageBox::Yes|QMessageBox::No);
    if (resBtn != QMessageBox::Yes) {
        event->ignore();
    } else {
        if (secondLyr != nullptr) {
            secondMonitor->close();
            delete secondMonitor;
            secondLyr = nullptr;
        }
        event->accept();
    }
}

void MainWindow::keyPressEvent(QKeyEvent *event)
{
    if (ui->songMedley->isVisible()) {
        switch (event->key()) {
        case Qt::Key_Escape: {
            ui->songMedley->hide();
            timer2->start(playlist_timeout);
            break;
        }
        case Qt::Key_Enter:
        case Qt::Key_Return: {
            Song *s = playlist[ui->playlistWidget->currentRow()];
            s->setCutStartBar(ui->songMedley->cutStartBar());
            s->setCutEndBar(ui->songMedley->cutEndBar());
            this->setFocus();
            ui->songMedley->hide();
            timer2->start(playlist_timeout);

            if (ui->playlistWidget->currentRow() == playingIndex + 1) {
                MidiSequencer *seq = player->midiSequencerTemp();
                if (seq != nullptr) {
                    seq->setCutStartBar(s->cutStartBar());
                    seq->setCutEndBar(s->cutEndBar());
                }
            }
            break;
        }
        default:
            break;
        }
        return;
    }

    if (event->modifiers() == Qt::ControlModifier) {
        switch (event->key()) {
            case Qt::Key_Up:
                if (ui->frameSearch->isVisible())
                {
                    preSetTranspose(db->currentSong()->transpose() + 1);
                }
                else if (ui->playlistWidget->isVisible())
                {
                    int i = ui->playlistWidget->currentRow();
                    if (i < 0)
                        break;
                    Song *s = playlist[i];
                    s->setTranspose(s->transpose() + 1);
                    ui->playlistWidget->updateDetail(i, s);
                    timer2->start(playlist_timeout);
                }
                else
                {
                    ui->sliderVolume->setValue(ui->sliderVolume->value() + 5);
                }
                break;
            case Qt::Key_Down:
                if (ui->frameSearch->isVisible())
                {
                    preSetTranspose(db->currentSong()->transpose() - 1);
                }
                else if (ui->playlistWidget->isVisible())
                {
                    int i = ui->playlistWidget->currentRow();
                    if (i < 0)
                        break;
                    Song *s = playlist[i];
                    s->setTranspose(s->transpose() - 1);
                    ui->playlistWidget->updateDetail(i, s);
                    timer2->start(playlist_timeout);
                }
                else
                {
                    ui->sliderVolume->setValue(ui->sliderVolume->value() - 5);
                }
                break;
            case Qt::Key_Right:
                if (ui->frameSearch->isVisible())
                {
                    preSetBpmSpeed(db->currentSong()->bpmSpeed() + 1);
                }
                else if (ui->playlistWidget->isVisible())
                {
                    int i = ui->playlistWidget->currentRow();
                    if (i < 0)
                        break;
                    Song *s = playlist[i];
                    s->setBpmSpeed(s->bpmSpeed() + 1);
                    ui->playlistWidget->updateDetail(i, s);
                    timer2->start(playlist_timeout);
                }
                break;
            case Qt::Key_Left:
                if (ui->frameSearch->isVisible())
                {
                    preSetBpmSpeed(db->currentSong()->bpmSpeed() - 1);
                }
                else if (ui->playlistWidget->isVisible())
                {
                    int i = ui->playlistWidget->currentRow();
                    if (i < 0)
                        break;
                    Song *s = playlist[i];
                    s->setBpmSpeed(s->bpmSpeed() - 1);
                    ui->playlistWidget->updateDetail(i, s);
                    timer2->start(playlist_timeout);
                }
                break;
            case Qt::Key_X:
                if (ui->frameSearch->isVisible()) {
                    setFrameSearch( db->search("") );
                    ui->lbSearch->setText("_");
                    ui->frameSearch->show();
                    timer2->start(search_timeout);
                }
                break;
            case Qt::Key_Equal:
                if (ui->playlistWidget->isVisible()) {
                    int i = ui->playlistWidget->currentRow();
                    if (i >= ui->playlistWidget->rowCount() -1)
                        break;

                    playlist.swapItemsAt(i, i+1);
                    ui->playlistWidget->swapRow(i, i+1);
                    ui->playlistWidget->setCurrentRow(i+1);
                    timer2->start(playlist_timeout);
                    if (player->isUseMedley() && ((i == playingIndex + 1) || ((i + 1) == playingIndex + 1))
                            && (playlist.size() > playingIndex + 1)) {
                        loadNextMedley(playlist[playingIndex + 1]);
                    }
                }
                break;
            case Qt::Key_Minus:
                if (ui->playlistWidget->isVisible()) {
                    int i = ui->playlistWidget->currentRow();
                    if (i == 0)
                        break;

                    playlist.swapItemsAt(i, i-1);
                    ui->playlistWidget->swapRow(i, i-1);
                    ui->playlistWidget->setCurrentRow(i-1);
                    timer2->start(playlist_timeout);
                    if (player->isUseMedley() && ((i == playingIndex + 1) || ((i - 1) == playingIndex + 1))
                            && (playlist.size() > playingIndex + 1)) {
                        loadNextMedley(playlist[playingIndex + 1]);
                    }
                }
                break;
            case Qt::Key_S:
                if (ui->playlistWidget->isVisible())
                {
                    timer2->stop();
                    savePlaylist();
                    timer2->start(playlist_timeout);
                }
                break;
            case Qt::Key_O:
                if (ui->playlistWidget->isVisible())
                {
                    timer2->stop();
                    loadPlaylist();
                    timer2->start(playlist_timeout);
                }
                else
                    this->sendDrumPads(event, true);
                break;
        case Qt::Key_Delete:
            if (ui->frameSearch->isVisible()) {
                DeleteSongDialog dlg(this);
                dlg.setModal(true);
                dlg.adjustSize();
                dlg.setFixedSize(dlg.size());
                dlg.exec();

                if (dlg.removeConfirmed()) {
                    db->removeCurrentSong(dlg.removeFromStorage());
                    setFrameSearch( db->searchNext() );
                    if (ui->frameSearch->isVisible()) {
                        timer2->start(search_timeout);
                    }
                }
            }
            break;
            default:
                this->sendDrumPads(event, true);
                break;
        }
        return;
    }


    switch (event->key()) {
    case Qt::Key_Escape: {
        hideUIFrame();
        break;
    }
    case Qt::Key_F4: {
        if (player->isUseMedley()) {
            QMessageBox::StandardButton resBtn = QMessageBox::question(
                                                    this, tr("ปิดเมลเลย์"),
                                                    tr("ท่านต้องการปิดโหมดเมลเลย์?"),
                                                    QMessageBox::Yes|QMessageBox::No);
            if (resBtn == QMessageBox::Yes) {
                player->setUseMedley(false);
                ui->detail->setDetail(tr("เมดเลย์ "), tr("ปิด"));
                ui->detail->show();
                detailTimer->start(3000);
                if (this->width() < 1160 && ui->chMix->isVisible()) {
                    ui->lcdTime->hide();
                }
            }
        } else {
            MedleyDialog dlg(this, player);
            dlg.adjustSize();
            dlg.setFixedSize(dlg.size());
            dlg.setModal(true);
            dlg.exec();

            if (player->isUseMedley()) {
                ui->detail->setDetail(tr("เมดเลย์ "), tr("เปิด"));
                ui->detail->show();
                detailTimer->start(3000);
                if (this->width() < 1160 && ui->chMix->isVisible()) {
                    ui->lcdTime->hide();
                }
            }
        }
        break;
    }
    case Qt::Key_F5: {
        if (player->isPlayerPaused())
            resume();
        else
            play(-1);
        break;
    }
    case Qt::Key_F6: {
        pause();
        break;
    }
    case Qt::Key_F7: {
        stop();
        break;
    }
    case Qt::Key_F8: {
        playPrevious();
        break;
    }
    case Qt::Key_F9: {
        playNext();
        break;
    }
    case Qt::Key_Asterisk: {
        if (ui->chMix->isMuteVoice()) {
            ui->chMix->setMuteVoice(false);
            ui->detail->setDetail(tr("เสียงร้อง "), tr("เปิด"));
        } else {
            ui->chMix->setMuteVoice(true);
            ui->detail->setDetail(tr("เสียงร้อง "), tr("ปิด"));
        }
        ui->detail->show();
        detailTimer->start(3000);
        if (this->width() < 1160 && ui->chMix->isVisible()) {
            ui->lcdTime->hide();
        }
        break;
    }
    case Qt::Key_Insert: {
        if (ui->frameSearch->isVisible()) {
            preSetTranspose(db->currentSong()->transpose() + 1);
            break;
        }
        playingSong.setTranspose(player->transpose() + 1);
        player->setTranspose(player->transpose() + 1);
        int trp = player->transpose();
        QString t;
        if (trp > 0) t = "+" + QString::number(trp);
        else t = QString::number(trp);
        ui->songDetail->setDetail(&playingSong);
        ui->songDetail->adjustSize();
        ui->detail->setDetail(tr("คีย์เพลง "), t);
        ui->detail->show();
        detailTimer->start(3000);
        if (this->width() < 1160 && ui->chMix->isVisible()) {
            ui->lcdTime->hide();
        }
        break;
    }
    case Qt::Key_Delete: {
        if (ui->frameSearch->isVisible()) {
            preSetTranspose(db->currentSong()->transpose() - 1);
            break;
        }
        if (ui->playlistWidget->isVisible()) {
            int i = ui->playlistWidget->currentRow();
            if (i<0)
                break;
            delete playlist.at(i);
            playlist.removeAt(i);
            ui->playlistWidget->removeRow(i);

            if (playlist.size() == 0)
                player->unloadNextMedley();

            if (player->isUseMedley() && (i == playingIndex + 1) && (playlist.size() > playingIndex + 1))
                loadNextMedley(playlist[playingIndex + 1]);

            showPlaylist();
            timer2->start(playlist_timeout);
            break;
        }
        playingSong.setTranspose(player->transpose() - 1);
        player->setTranspose(player->transpose() - 1);
        int trp = player->transpose();
        QString t;
        if (trp > 0) t = "+" + QString::number(trp);
        else t = QString::number(trp);
        ui->songDetail->setDetail(&playingSong);
        ui->songDetail->adjustSize();
        ui->detail->setDetail(tr("คีย์เพลง "), t);
        ui->detail->show();
        detailTimer->start(3000);
        if (this->width() < 1160 && ui->chMix->isVisible()) {
            ui->lcdTime->hide();
        }
        break;
    }
    case Qt::Key_PageUp:
        if (ui->frameSearch->isVisible()) {
            preSetBpmSpeed(db->currentSong()->bpmSpeed() + 1);
        } else if (ui->playlistWidget->isVisible()) {
            int i = ui->playlistWidget->currentRow();
            if (i < 0)
                break;
            Song *s = playlist[i];
            s->setBpmSpeed(s->bpmSpeed() + 1);
            ui->playlistWidget->updateDetail(i, s);
            timer2->start(playlist_timeout);
        } else {
            addBpmSpeed(1);
        }
        break;
    case Qt::Key_PageDown:
        if (ui->frameSearch->isVisible()) {
            preSetBpmSpeed(db->currentSong()->bpmSpeed() - 1);
        } else if (ui->playlistWidget->isVisible()) {
            int i = ui->playlistWidget->currentRow();
            if (i < 0)
                break;
            Song *s = playlist[i];
            s->setBpmSpeed(s->bpmSpeed() - 1);
            ui->playlistWidget->updateDetail(i, s);
            timer2->start(playlist_timeout);
        } else {
            addBpmSpeed(-1);
        }
        break;
    case Qt::Key_Home:
        if (playingSong.id() != "") {
            play(-1);
        }
        break;
    case Qt::Key_End:
        if (auto_playnext) {
            playNext();
        } else {
            stop();
        }
        break;
    case Qt::Key_Up:
        if (ui->playlistWidget->isVisible()) {
            if (ui->playlistWidget->currentRow() > 0 )
                ui->playlistWidget->setCurrentRow( ui->playlistWidget->currentRow() - 1 );
            timer2->start(playlist_timeout);
        } else {
            ui->frameSearch->hide();
            if (ui->playlistWidget->currentRow() == -1)
                ui->playlistWidget->setCurrentRow(0);
            showPlaylist();
            ui->chMix->hide();
            ui->expandChMix->hide();
            timer2->start(playlist_timeout);
        }
        break;
    case Qt::Key_Down:
        if (ui->playlistWidget->isVisible()) {
            if (ui->playlistWidget->currentRow() < ui->playlistWidget->rowCount() - 1 )
                ui->playlistWidget->setCurrentRow( ui->playlistWidget->currentRow() + 1 );
            timer2->start(playlist_timeout);
        } else {
            ui->frameSearch->hide();
            if (ui->playlistWidget->currentRow() == -1)
                ui->playlistWidget->setCurrentRow(0);
            showPlaylist();
            ui->chMix->hide();
            ui->expandChMix->hide();
            timer2->start(playlist_timeout);
        }
        break;
    case Qt::Key_Right:
        if (ui->frameSearch->isVisible()) {
            if (searchBoxChangeBpm) {
                searchBoxChangeBpm = false;
                ui->lbSearch->setText(db->searchText() + "_");
            }
            setFrameSearch( db->searchNext() );
            timer2->start(search_timeout);
        } else {
            searchBoxChangeBpm = false;
            db->currentSong()->setBpmSpeed(0);
            db->currentSong()->setTranspose(0);
            ui->playlistWidget->hide();
            if (ui->lbId->text() == "")
                setFrameSearch( db->search("") );
            ui->lbSearch->setText("_");
            showFrameSearch();
            ui->chMix->hide();
            ui->expandChMix->hide();
            timer2->start(search_timeout);
        }
        break;
    case Qt::Key_Left:
        if (ui->frameSearch->isVisible()) {
            if (searchBoxChangeBpm) {
                searchBoxChangeBpm = false;
                ui->lbSearch->setText(db->searchText() + "_");
            }
            setFrameSearch( db->searchPrevious() );
            timer2->start(search_timeout);
        } else {
            searchBoxChangeBpm = false;
            db->currentSong()->setBpmSpeed(0);
            db->currentSong()->setTranspose(0);
            ui->playlistWidget->hide();
            if (ui->lbId->text() == "")
                setFrameSearch( db->search("") );
            ui->lbSearch->setText("_");
            showFrameSearch();
            ui->chMix->hide();
            ui->expandChMix->hide();
            timer2->start(search_timeout);
        }
        break;
    case Qt::Key_Tab:
        if (ui->frameSearch->isVisible()) {
            QString s = ui->lbSearch->text();
            s = s.replace(s.length() - 1, 1, "");
            setFrameSearch( db->nextType(s) );
            timer2->start(search_timeout);
        }
        break;
    case Qt::Key_Backspace:
        if (ui->frameSearch->isVisible()) {
            if (ui->lbSearch->text() == "_") {
                timer2->start(search_timeout);
                break;
            }
            QString s = ui->lbSearch->text();
            s = s.replace(s.length() - 2, 2, "");
            setFrameSearch( db->search(s) );
            ui->lbSearch->setText(s + "_");
            timer2->start(search_timeout);
        }
        break;
    case Qt::Key_Enter:
    case Qt::Key_Return:
        if (ui->frameSearch->isVisible()) {
            Song *s = db->currentSong();
            ui->playlistWidget->addSong(s);

            Song *songToAdd = new Song();
            *songToAdd = *s;

            if (player->isUseMedley()) {
                int medleySpeed = player->medleyBPM() - songToAdd->tempo();
                songToAdd->setBpmSpeed(songToAdd->bpmSpeed() + medleySpeed);
            }

            playlist.append(songToAdd);

            if (player->isUseMedley() && !player->isPlayerStopped()
                    && ((playlist.size() - 1 - playingIndex) == 1)) {
                loadNextMedley(songToAdd);
            }

            if (auto_playnext && playlist.count() == 1 && player->isPlayerStopped()) {
                play(0);
            } else {
                hideUIFrame();
            }
        }
        if (ui->playlistWidget->isVisible() && ui->playlistWidget->rowCount() > 0) {
            ui->playlistWidget->hide();
            play(ui->playlistWidget->currentRow());
        }
        break;
    case Qt::Key_Space:
        if (player->isUseMedley() && ui->playlistWidget->isVisible()
                && ui->playlistWidget->currentRow() >= 0) {
            timer2->stop();
            Song *s = playlist[ui->playlistWidget->currentRow()];
            ui->songMedley->setup(s->cutStartBar(), s->cutEndBar());
            ui->songMedley->show();
            break;
        }

        if (ui->frameSearch->isHidden()) {
            showSongDetail();
            timer2->start(songDetail_timeout);
            break;
        }
        [[fallthrough]];
    case Qt::Key_Plus:
        if (ui->playlistWidget->isVisible()) {
            int i = ui->playlistWidget->currentRow();
            if (i >= ui->playlistWidget->rowCount() -1)
                break;

            playlist.swapItemsAt(i, i+1);
            ui->playlistWidget->swapRow(i, i+1);
            ui->playlistWidget->setCurrentRow(i+1);
            timer2->start(playlist_timeout);
            if (player->isUseMedley() && ((i == playingIndex + 1) || ((i + 1) == playingIndex + 1))
                    && (playlist.size() > playingIndex + 1)) {
                loadNextMedley(playlist[playingIndex + 1]);
            }
            break;
        }
        [[fallthrough]];
    case Qt::Key_Minus:
        if (ui->playlistWidget->isVisible()) {
            int i = ui->playlistWidget->currentRow();
            if (i == 0)
                break;

            playlist.swapItemsAt(i, i-1);
            ui->playlistWidget->swapRow(i, i-1);
            ui->playlistWidget->setCurrentRow(i-1);
            timer2->start(playlist_timeout);
            if (player->isUseMedley() && ((i == playingIndex + 1) || ((i - 1) == playingIndex + 1))
                    && (playlist.size() > playingIndex + 1)) {
                loadNextMedley(playlist[playingIndex + 1]);
            }
            break;
        }
        [[fallthrough]];
    default:
        if (searchBoxChangeBpm) {
            ui->lbSearch->setText("_");
            searchBoxChangeBpm = false;
        }
        if (ui->frameSearch->isVisible()) {
            QString s = ui->lbSearch->text();
            s = s.replace(s.length() - 1, 1, "");
            ui->lbSearch->setText(s + event->text() + "_");
            setFrameSearch( db->search(s + event->text()) );
            timer2->start(search_timeout);
        } else {
            db->setSearchType(SearchType::ByAll);
            ui->lbSearch->setText(event->text() + "_");
            setFrameSearch( db->search(event->text() ));
            showFrameSearch();
            ui->chMix->hide();
            ui->expandChMix->hide();
            timer2->start(search_timeout);
        }
        break;
    }
}

void MainWindow::keyReleaseEvent(QKeyEvent *event)
{
    if (event->modifiers() == Qt::ControlModifier) {
        this->sendDrumPads(event, false);
    }
}

void MainWindow::updateShutdownRequest()
{
    qApp->quit();
}

void MainWindow::showFrameSearch()
{
    ui->chMix->hide();
    ui->expandChMix->hide();
    hideOverlay(ui->songDetail);
    hideOverlay(ui->playlistWidget);

    ui->frameSearch->show();
}

void MainWindow::showPlaylist()
{
    ui->chMix->hide();
    ui->expandChMix->hide();
    hideOverlay(ui->songDetail);
    hideOverlay(ui->frameSearch);

    ui->playlistWidget->show();
}

void MainWindow::showSongDetail()
{
    ui->chMix->hide();
    ui->expandChMix->hide();
    hideOverlay(ui->frameSearch);
    hideOverlay(ui->playlistWidget);

    ui->songDetail->show();
}

void MainWindow::setSongDetailFont(const QFont &f)
{
    ui->songDetail->setTextFont(f);
}


void MainWindow::showChMix()
{
    if (ui->playlistWidget->isVisible()
            || ui->frameSearch->isVisible()
            || ui->songDetail->isVisible())
    {
        return;
    }

    ui->chMix->show();
    ui->expandChMix->show();

    if (ui->detail->isVisible() && this->width() < 1160) {
        ui->lcdTime->hide();
    }
}

void MainWindow::onChMixMouseLeaved()
{
    if (ui->chMix->isLock())
        return;

    ui->chMix->hide();
    ui->expandChMix->hide();
}

void MainWindow::onChMixLockChanged(bool lock)
{
    if (lock) {
        settings->setValue("ChMixLock", true);
    } else {
        settings->setValue("ChMixLock", false);
    }
}

// The search box, playlist and song detail are painted on top of a translucent
// window. Hiding one only repaints the strip it covered, and with a fractional
// device pixel ratio that strip can be rounded a pixel short, leaving the last
// row of the panel (for example its border) on screen until something else
// happens to repaint it. Repaint the whole window so nothing stays behind.
void MainWindow::hideOverlay(QWidget *panel)
{
    if (!panel->isVisible())
        return;

    panel->hide();
    update();
}

// The progress popup has a 1 px border; hiding it must not leave that border
// on screen (see hideOverlay()).
void MainWindow::onDbUpdateFinished()
{
    hideOverlay(updateDetail);
}

void MainWindow::hideUIFrame()
{
    hideOverlay(ui->frameSearch);
    hideOverlay(ui->playlistWidget);
    hideOverlay(ui->songDetail);

    if (ui->chMix->isLock()) {
        ui->chMix->show();
        ui->expandChMix->show();
    }
}

void MainWindow::showCurrentTime()
{
    QTime time = QTime::currentTime();
    QString currentTime = locale.toString(time, "hh:mm:ss");
    ui->lcdTime->display(currentTime);
}

void MainWindow::setFrameSearch(Song *s)
{
    QString id = s->id();
    if ( s->songType() == "KAR")
    {
	QStringList texts = id.split(QRegularExpression("-"));
	if ( texts.size() > 0 )
		id = texts[0];
    }
    ui->lbId->setText(id);
    ui->lbName->setText(" : " + s->name());
    ui->lbBtw->setText("-");
    ui->lbArtist->setText(s->artist());
    if (s->key() != "")
        ui->lbTempoKey->setText(" (" + QString::number(s->tempo()) + "-" + s->key() + ")");
    else
        ui->lbTempoKey->setText(" (" + QString::number(s->tempo()) + ")");
    ui->lbType->setText("[" + s->songType() + "]");
    ui->lbLyrics->setText(s->lyrics().replace("\r\n", " "));

    if (s->artist().length() == 0) {
        ui->lbBtw->hide();
    }
    else
	{
	    ui->lbBtw->show();
    }
}

void MainWindow::showContextMenu(const QPoint &pos)
{
    if (ui->chMix->isVisible() && ui->chMix->rect().contains(pos))
        return;

    QMenu menu(tr("Context menu"), this);
    menu.setMinimumWidth(230);

    QAction actionSettings(tr("ตั้งค่า..."), this);
    QAction actionMappChanel(tr("แยกช่องสัญญาณ..."), this);
    QAction actionShowSynthMixDlg(tr("LyricBox Synth Mixer..."), this);
    QAction actionShowEqDlg(tr("อีควอไลเซอร์"), this);
    QAction actionShowChorusDlg(tr("เอฟเฟ็กต์เสียงประสาน"), this);
    QAction actionShowReverbDlg(tr("เอฟเฟ็กต์เสียงก้อง"), this);
    QAction actionMapSF(tr("ตารางเลือกใช้ซาวด์ฟ้อนท์..."), this);
    QAction actionHotkeys(tr("ปุ่มลัด..."), this);
    QAction actionSecondMonitor(tr("ระบบ 2 หน้าจอ"), this);
    QAction actionFullScreen(tr("เต็มหน้าจอ (ย่อ/ขยาย)"), this);
    QAction actionAbout(tr("เกี่ยวกับ..."), this);
    QAction actionAboutQt(tr("เกี่ยวกับ Qt..."), this);
    QAction actionExit(tr("ออกจากโปรแกรม"), this);

    if (secondLyr != nullptr) {
        actionSecondMonitor.setCheckable(true);
        actionSecondMonitor.setChecked(true);
    }

    connect(&actionSettings, SIGNAL(triggered()), this, SLOT(showSettingsDialog()));
    connect(&actionMappChanel, SIGNAL(triggered()), this, SLOT(showMapMidiChannelDialog()));
    connect(&actionShowSynthMixDlg, SIGNAL(triggered()), synthMix, SLOT(show()));
    connect(&actionShowEqDlg, SIGNAL(triggered()), this, SLOT(showEqDialog()));
    connect(&actionShowReverbDlg, SIGNAL(triggered()), this, SLOT(showReverbDialog()));
    connect(&actionShowChorusDlg, SIGNAL(triggered()), this, SLOT(showChorusDialog()));
    connect(&actionMapSF, SIGNAL(triggered()), this, SLOT(showMapSFDialog()));
    connect(&actionHotkeys, SIGNAL(triggered()), this, SLOT(showHotkeysDialog()));
    connect(&actionSecondMonitor, SIGNAL(triggered()), this, SLOT(showSecondMonitor()));
    connect(&actionFullScreen, SIGNAL(triggered()), this, SLOT(showFullScreenOrNormal()));
    connect(&actionAbout, SIGNAL(triggered()), this, SLOT(showAboutDialog()));
    connect(&actionAboutQt, SIGNAL(triggered()), this, SLOT(showAboutQtDialog()));
    connect(&actionExit, SIGNAL(triggered()), this, SLOT(close()));

    menu.addAction(&actionSettings);
    menu.addSeparator();
    menu.addAction(&actionMappChanel);
    menu.addSeparator();
    menu.addAction(&actionShowSynthMixDlg);

    // synth mixer tool
    {
        QMenu *m = menu.addMenu(tr("LyricBox Synth Mixer Tool"));

        QAction *act = m->addAction(tr("บัสกรุ๊ป..."));
        connect(act, SIGNAL(triggered()), this, SLOT(showBusGroupDialog()));

        act = m->addAction(tr("แยกอุปกรณ์เสียง/ลำโพง..."));
        connect(act, SIGNAL(triggered()), this, SLOT(showSpeakerDialog()));

    }

    menu.addAction(&actionShowEqDlg);
    menu.addAction(&actionShowChorusDlg);
    menu.addAction(&actionShowReverbDlg);
    menu.addAction(&actionMapSF);
    menu.addAction(&actionHotkeys);
    menu.addSeparator();
    menu.addAction(&actionSecondMonitor);
    menu.addAction(&actionFullScreen);
    menu.addSeparator();

    { // lang menu
        QMenu *m = menu.addMenu(tr("Language"));

        QAction *act = m->addAction("ไทย");
        act->setCheckable(true);
        act->setChecked(currentLang == "th");
        connect(act, SIGNAL(triggered()), this, SLOT(setThaiLang()));

        act = m->addAction("English");
        act->setCheckable(true);
        act->setChecked(currentLang == "en");
        connect(act, SIGNAL(triggered()), this, SLOT(setEngLang()));

        menu.addSeparator();
    }


    menu.addAction(&actionAbout);
    menu.addAction(&actionAboutQt);
    menu.addAction(&actionExit);

    menu.exec(mapToGlobal(pos));
}

void MainWindow::showSettingsDialog()
{
    SettingsDialog d(this, this);
    d.setModal(true);
    d.adjustSize();
    d.setMinimumSize(d.size());
    d.exec();
}

void MainWindow::showEqDialog()
{
    if (Equalizer31BandDialog::isOpenned())
        return;

    Equalizer31BandDialog *dlg = new Equalizer31BandDialog(
                this, player->midiSynthesizer()->equalizer31BandFXs());
    dlg->adjustSize();
    dlg->setFixedSize(dlg->size());
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->show();
}

void MainWindow::showChorusDialog()
{
    if (Chorus2Dialog::isOpenned())
        return;

    Chorus2Dialog *dlg = new Chorus2Dialog(this, player->midiSynthesizer()->chorusFXs());
    dlg->adjustSize();
    dlg->setFixedSize(dlg->size());
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->show();
}

void MainWindow::showReverbDialog()
{
    if (Reverb2Dialog::isOpenned())
        return;

    Reverb2Dialog *dlg = new Reverb2Dialog(this, player->midiSynthesizer()->reverbFXs());
    dlg->adjustSize();
    dlg->setFixedSize(dlg->size());
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->show();
}

void MainWindow::showMapMidiChannelDialog()
{
    MapChannelDialog dlg(this, player);
    dlg.setModal(true);
    dlg.adjustSize();
    dlg.setMinimumSize(dlg.size());
    dlg.exec();
}

void MainWindow::showBusGroupDialog()
{
    BusDialog dlg(this, synthMix->mixChannelMapPtr(), player->midiSynthesizer());
    dlg.setModal(true);
    dlg.adjustSize();
    dlg.setMinimumSize(dlg.size());
    dlg.exec();
}

void MainWindow::showSpeakerDialog()
{
    SpeakerDialog dlg(this, synthMix->mixChannelMapPtr(), this);
    dlg.setModal(true);
    dlg.adjustSize();
    dlg.setMinimumSize(dlg.size());
    dlg.exec();
}

void MainWindow::minimizeWindow()
{
    setWindowState(Qt::WindowMinimized);
}

void MainWindow::showMapSFDialog()
{
    MapSoundfontDialog msfDlg(this, player->midiSynthesizer());
    msfDlg.setModal(true);
    msfDlg.setMinimumSize(msfDlg.size());
    msfDlg.exec();
}

void MainWindow::showHotkeysDialog()
{
    HotkeysDialog dlg(this);
    dlg.setModal(true);
    dlg.setMinimumSize(dlg.size());
    dlg.exec();
}

void MainWindow::loadNextMedley(Song *song)
{
    if ((medleyLoader != nullptr) && medleyLoader->isRunning())
        medleyLoader->wait();

    medleyLoader = new MedleyLoader(this, song, db, player, lyrWidget, secondLyr);
    connect(medleyLoader, &MedleyLoader::finished, [this](){
        medleyLoader->deleteLater();
        medleyLoader = nullptr;
    });
    medleyLoader->start();
}

void MainWindow::switchMedleyLyrics()
{
    lyrWidget->hide();
    lyrWidget->switchToLyricsTemp();
    lyrWidget->setSeekPositionCursor(player->positionTick());
    lyrWidget->show();
}

void MainWindow::switchMedleyLyrics2()
{
    if (secondLyr != nullptr) {
        secondLyr->hide();
        secondLyr->switchToLyricsTemp();
        secondLyr->setSeekPositionCursor(player->positionTick());
        secondLyr->show();
    }
}

void MainWindow::onNextMedleyStarted()
{
    int index = playingIndex + 1;

    if (index < 0 || index >= playlist.size())
        return;

    playingSong = *playlist[index];

    if (remove_playlist && playlist.size() > 0) {
        delete playlist.takeAt(index);
        ui->playlistWidget->removeRow(index);
        playingIndex = -1;
    }

    positionTimer->stop();

    onPlayerDurationTickChanged(player->durationTick());
    onPlayerDurationMSChanged(player->durationMs());

    ui->rhmWidget->setBeat(MidiHelper::calculateBeats(player->midiFile()), player->beatCount());

    positionTimer->start();

    ui->frameSearch->hide();
    ui->playlistWidget->hide();
    ui->chMix->hide();
    ui->expandChMix->hide();

    // SongDetail
    ui->songDetail->setDetail(&playingSong);
    ui->songDetail->adjustSize();
    ui->songDetail->show();
    timer2->start(songDetail_timeout);
}

void MainWindow::onNextMedleyAfterStarted()
{
    if ((playingIndex + 1) < playlist.size())
        loadNextMedley(playlist[playingIndex + 1]);
}

void MainWindow::showSecondMonitor()
{
    if (secondLyr == nullptr) {
        this->stop();
        secondMonitor = new SecondMonitorDialog(this, lyrWidget);
        secondMonitor->setWindowTitle("หน้าจอที่สอง - LyricBox");
        secondMonitor->setWindowFlags(Qt::Dialog | Qt::CustomizeWindowHint | Qt::WindowTitleHint);

        Background *bg = secondMonitor->backgroundWidget();
        bg->setBackgroundType(bgWidget->backgroundType());
        bg->setBackgroundColor(bgWidget->backgroundColor());
        bg->setBackgroundImage(bgWidget->backgroundImage());
        bg->setBackgroundTransparency(bgWidget->backgroundTransparency());

        secondLyr = secondMonitor->lyrWidget();
        secondMonitor->show();

        if (qApp->screens().count() > 1) {
            secondMonitor->windowHandle()->setScreen(qApp->screens()[1]);
            secondMonitor->showFullScreen();
        }
    } else {
        secondLyr = nullptr;
        secondMonitor->close();
        delete secondMonitor;
        secondMonitor = nullptr;
    }
}

void MainWindow::showFullScreenOrNormal()
{
    if (this->isFullScreen()) {
        this->showNormal();
    } else {
        this->showFullScreen();
    }
}

void MainWindow::setThaiLang()
{
    if (currentLang == "th")
        return;

    if (QApplication::removeTranslator(&translator)) {
        QApplication::processEvents();
        currentLang = "th";
        settings->setValue("Language", currentLang);
    }
}

void MainWindow::setEngLang()
{
    if (currentLang == "en")
        return;

    QString path = QApplication::applicationDirPath() + "/languages/en.qm";

    if (!QFileInfo::exists(path))
        path = ":/languages/en.qm";

    if (translator.load(path)) {
        QApplication::installTranslator(&translator);
        QApplication::processEvents();
        currentLang = "en";
        settings->setValue("Language", currentLang);
    }
}

void MainWindow::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::LanguageChange) {
        ui->retranslateUi(this);
    }
    QMainWindow::changeEvent(event);
}

void MainWindow::showAboutDialog()
{
    AboutDialog d(this);
    d.setModal(true);
    d.adjustSize();
    d.setFixedSize(d.size());
    d.exec();
}

void MainWindow::showAboutQtDialog()
{
    QMessageBox::aboutQt(this);
}

void MainWindow::onPositiomTimerTimeOut()
{
    int tick = player->positionTick();
    ui->sliderPosition->setValue(tick);
    onPlayerPositionMSChanged(player->positionMs());
    ui->rhmWidget->setCurrentBeat( player->currentBeat() );
}

void MainWindow::onLyricsTimerTimeOut()
{
    lyrWidget->setPositionCursor(player->positionTick() + 25);
    if (secondLyr != nullptr)
        secondLyr->setPositionCursor(player->positionTick() + 25);
}

void MainWindow::onPlayerDurationMSChanged(qint64 d)
{
    QDateTime t = QDateTime::fromMSecsSinceEpoch(d);
    ui->lbDuration->setText( locale.toString(t, "mm:ss") );
}

void MainWindow::onPlayerPositionMSChanged(qint64 p)
{
    QDateTime t = QDateTime::fromMSecsSinceEpoch(p);
    ui->lbPosition->setText( locale.toString(t, "mm:ss") );
}

void MainWindow::onPlayerDurationTickChanged(int d)
{
    ui->sliderPosition->setMaximum(d);
}

void MainWindow::onSliderPositionPressed()
{
    playAfterSeek = player->isPlayerPlaying();
    pause();
}

void MainWindow::onSliderPositionReleased()
{
    if (player->isPlayerStopped()) {
        ui->sliderPosition->setValue(0);
        return;
    }


    player->setPositionTick(ui->sliderPosition->value());
    lyrWidget->setSeekPositionCursor(ui->sliderPosition->value());
    if (secondLyr != nullptr)
        secondLyr->setSeekPositionCursor(ui->sliderPosition->value());
    onPlayerPositionMSChanged(player->positionMs());

    // Seek beat
    ui->rhmWidget->setCurrentBeat(player->currentBeat());

    if (playAfterSeek) resume();
}

void MainWindow::on_btnVolumeMute_clicked()
{
    if (ui->sliderVolume->isEnabled()) {
        ui->sliderVolume->setEnabled(false);
        ui->btnVolumeMute->setIconFiles(":/Icons/volume-mute-white", ":/Icons/volume-mute-blue");
        player->setVolume(0);
    } else {
        ui->sliderVolume->setEnabled(true);
        ui->btnVolumeMute->setIconFiles(":/Icons/volume-white", ":/Icons/volume-blue");
        player->setVolume(ui->sliderVolume->value());
    }
}

void MainWindow::on_btnPlay_clicked()
{
    if (player->isPlayerPaused()) {
        resume();
    } else {
        if (playingSong.id() != "")
            play(-1);
    }
}


void MainWindow::onSliderVolumeValueChanged(int value)
{
    player->setVolume(value);

    ui->detail->setDetail(tr("ระดับเสียง"), QString::number(value));
    ui->detail->show();
    detailTimer->start(3000);
    if (this->width() < 1160 && ui->chMix->isVisible()) {
        ui->lcdTime->hide();
    }
}

void MainWindow::onPlayerThreadFinished()
{
    if (player->isPlayerFinished()) {
        playNext();
    }
}

void MainWindow::onDbUpdateChanged(int v)
{
    int p = (100 * v / db->updateCount());
    if (p < 0) p = 0;
    updateDetail->setValue(QString::number(p) + "%");
}

void MainWindow::onDetailTimerTimeout()
{
     ui->detail->hide();
     ui->lcdTime->show();
}

void MainWindow::addBpmSpeed(int speed)
{
    int bpm = player->currentBpm() + speed;
    int bpmSp = player->bpmSpeed() + speed;

    player->setBpmSpeed(bpmSp);

    if (playingSong.id() != "")
        playingSong.setBpmSpeed(bpmSp);
    ui->songDetail->setDetail(&playingSong);
    ui->songDetail->adjustSize();

    QString value = QString::number(bpm);
    if (bpmSp != 0) {
        value += bpmSp > 0 ? " (+" : " (";
        value += QString::number(bpmSp) + ")";
    }

    ui->detail->setDetail(tr("ความเร็ว"), value);
    ui->detail->show();
    detailTimer->start(3000);
    if (this->width() < 1160 && ui->chMix->isVisible()) {
        ui->lcdTime->hide();
    }
}

void MainWindow::preSetBpmSpeed(int speed)
{
    Song *song = db->currentSong();
    song->setBpmSpeed(speed);
    searchBoxChangeBpm = true;

    QString s;
    if (speed > 0)
        s = "+" + QString::number(speed);
    else
        s = QString::number(speed);

    ui->lbSearch->setText(tr("ความเร็ว : ") + QString::number(song->tempo() + speed) + " (" + s + ")");
    timer2->start(search_timeout);
}

void MainWindow::preSetTranspose(int transpose)
{
    Song *song = db->currentSong();
    song->setTranspose(transpose);
    searchBoxChangeBpm = true;

    QString s;
    if (transpose > 0)
        s = "+" + QString::number(transpose);
    else
        s = QString::number(transpose);


    ui->lbSearch->setText(tr("คีย์เพลง : ") + s );
    timer2->start(search_timeout);
}

void MainWindow::sendDrumPads(QKeyEvent *key, bool noteOn)
{
    MidiEvent e;
    e.setChannel(9);

    if (noteOn) {
        e.setData2(100);
        e.setEventType(MidiEventType::NoteOn);
    } else {
        e.setData2(0);
        e.setEventType(MidiEventType::NoteOff);
    }

    switch (key->key()) {
        case DrumPadsKey::bassDrum:
            e.setData1(36);
            player->sendEvent(&e);
            break;
        case DrumPadsKey::snare:
            e.setData1(38);
            player->sendEvent(&e);
            break;
        case DrumPadsKey::hihatClose:
            e.setData1(42);
            player->sendEvent(&e);
            break;
        case DrumPadsKey::hihatOpen:
            e.setData1(46);
            player->sendEvent(&e);
            break;
        case DrumPadsKey::cowbell:
            e.setData1(56);
            player->sendEvent(&e);
            break;
        case DrumPadsKey::tambourine:
            e.setData1(54);
            player->sendEvent(&e);
            break;
        case DrumPadsKey::tom1:
            e.setData1(50);
            player->sendEvent(&e);
            break;
        case DrumPadsKey::tom2:
            e.setData1(48);
            player->sendEvent(&e);
            break;
        case DrumPadsKey::crashCymbal:
            e.setData1(49);
            player->sendEvent(&e);
            break;
        default:
            break;
    }
}

void MainWindow::savePlaylist()
{
    if (playlist.count() == 0)
        return;

    QString fileName = QFileDialog::getSaveFileName(this, tr("บันทึกรายการเล่น"),
                                                    Utils::LAST_OPEN_DIR,
                                                    LYRICBOX_PLAYLIST_FILTER_TEXT);

    if (fileName == "")
        return;

    Utils::LAST_OPEN_DIR = QFileInfo(fileName).dir().absolutePath();

    if (!Utils::savePlaylist(fileName, playlist))
    {
        QMessageBox::critical(this, tr("บันทึกรายการเล่นล้มเหลว"),
                              tr("ไม่สามารถบันทึกรายการเล่นได้\nโปรดลองอีกครั้ง"));
    }
}

void MainWindow::loadPlaylist()
{
    QString fileName = QFileDialog::getOpenFileName(this, tr("เปิดรายการเล่น"),
                                                    Utils::LAST_OPEN_DIR,
                                                    LYRICBOX_PLAYLIST_FILTER_TEXT);

    if (fileName == "")
        return;

    Utils::LAST_OPEN_DIR = QFileInfo(fileName).dir().absolutePath();

    QList<Song*> songs;
    if (Utils::loadPlaylist(fileName, songs))
    {
        for (Song *s : playlist)
            delete s;
        playlist.clear();
        playlist = songs;
        ui->playlistWidget->setPlaylist(playlist);
        playingIndex = -1;
    }
    else
    {
        QMessageBox::critical(this, tr("เปิดรายการเล่นล้มเหลว"),
                              tr("ไม่สามารถเปิดรายการเล่นได้\nโปรดลองอีกครั้ง"));
    }
}
