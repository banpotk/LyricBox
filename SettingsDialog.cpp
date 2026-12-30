#include "SettingsDialog.h"
#include "ui_SettingsDialog.h"

#include <QApplication>
#include <QDir>
#include <QFileDialog>
#include <QMessageBox>
#include <QStyle>
#include <QStyleFactory>
#include <QFontDialog>
#include <QColorDialog>
#include <QTimer>

#include "Config.h"
#include "Utils.h"
#include "Midi/MidiHelper.h"
#include "Dialogs/MapSoundfontDialog.h"
#include "Dialogs/MapChannelDialog.h"
#include "Dialogs/AdvancedFluidSynthDialog.h"
#include "Dialogs/Equalizer31BandDialog.h"
#include "Dialogs/Chorus2Dialog.h"
#include "Dialogs/Reverb2Dialog.h"

#if __has_include("Midi/HNKFile.h")
#define have_hnk 1
#else
#define have_hnk 0
#endif
#if __has_include("Midi/EMKFile.h")
#define have_emk 1
#else
#define have_emk 0
#endif
#if __has_include("Midi/SMDFile.h")
#define have_smd 1
#else
#define have_smd 0
#endif
#if __has_include("Midi/MKKFile.h")
#define have_mkk 1
#else
#define have_mkk 0
#endif

SettingsDialog::SettingsDialog(QWidget *parent, MainWindow *m) :
    QDialog(parent),
    ui(new Ui::SettingsDialog)
{
    ui->setupUi(this);
    this->mainWin = m;
    settings = new QSettings(CONFIG_APP_FILE_PATH, QSettings::IniFormat);
    db = mainWin->database();


    { // ทั่วไป
        ui->chbRemoveFromList->setChecked( mainWin->removeFromPlaylist() );
        ui->chbAutoPlaynext->setChecked( mainWin->autoPlayNext() );

        ui->spinSearch->setValue( mainWin->searchTimeout() );
        ui->spinPlaylist->setValue( mainWin->playlistTimout() );

        { // Appearance / Theme (เก็บใน LyricBox.conf เหมือนค่าตั้งค่าอื่น ๆ)
            QString theme = settings->value("Theme", "System").toString();
            int themeIndex = (theme == "Light") ? 1 : (theme == "Dark") ? 2 : 0;
            ui->cbTheme->setCurrentIndex(themeIndex);
        }

//        int bg = settings->value("BackgroundType", 0).toInt();
//        QString color = settings->value("BackgroundColor", "#525252").toString();
//        QString img = settings->value("BackgroundImage", "").toString();

#if !have_hnk && !have_emk && !have_smd && !have_mkk
    	ui->leHNKPath->setVisible(false);
	    ui->btnHNKPath->setVisible(false);
	    ui->label_22->setVisible(false);
	    ui->leEMKPath->setVisible(false);
	    ui->btnEMKPath->setVisible(false);
	    ui->label_26->setVisible(false);
	    ui->btnUpdateEMK->setVisible(false);
	    ui->leSMDPath->setVisible(false);
	    ui->btnSMDPath->setVisible(false);
	    ui->label_27->setVisible(false);
	    ui->btnUpdateSMD->setVisible(false);
	    ui->leMKKPath->setVisible(false);
	    ui->btnMKKPath->setVisible(false);
	    ui->label_28->setVisible(false);
	    ui->btnUpdateMKK->setVisible(false);
	    ui->btnUpdateHNK->setVisible(false);
#endif

        ui->lbBgColor->setText(mainWin->backgroundWidget()->backgroundColor().name());
        ui->lbBgColor->setStyleSheet("background-color : " + ui->lbBgColor->text());
        ui->leBgImgPath->setText(mainWin->backgroundWidget()->backgroundImage());
        ui->sliderBgTransparency->setValue(mainWin->backgroundWidget()->backgroundTransparency());
        ui->lbBgTransparencyValue->setText(QString::number(ui->sliderBgTransparency->value()) + "%");
        switch (mainWin->backgroundWidget()->backgroundType()) {
        case Background::Color:
            ui->radioBgColor->setChecked(true);
            setBackgroundControls(true, false, false);
            break;
        case Background::Image:
            ui->radioBgImg->setChecked(true);
            setBackgroundControls(false, true, false);
            break;
        case Background::Transparent:
            ui->radioBgTransparent->setChecked(true);
            setBackgroundControls(false, false, true);
            break;
        default:
            break;
        }

        connect(ui->spinSearch, SIGNAL(valueChanged(int)), this, SLOT(onSpinSearchValueChanged(int)));
        connect(ui->spinPlaylist, SIGNAL(valueChanged(int)), this, SLOT(onSpinPlaylistValueChanged(int)));

        connect(ui->radioBgColor, SIGNAL(toggled(bool)), this, SLOT(onRadioBgColorToggled(bool)));
        connect(ui->radioBgImg, SIGNAL(toggled(bool)), this, SLOT(onRadioBgImgToggled(bool)));
        connect(ui->radioBgTransparent, SIGNAL(toggled(bool)), this, SLOT(onRadioBgTransparentToggled(bool)));
        connect(ui->sliderBgTransparency, SIGNAL(valueChanged(int)), this, SLOT(onSliderBgTransparencyValueChanged(int)));


        // playlist
        //connect(ui->chbRemoveFromList, SIGNAL(toggled(bool)), this, SLOT(on_chbRemoveFromList_toggled(bool)));

        // background
        //connect(ui->radioBgColor, SIGNAL(toggled(bool)), this, SLOT(on_radioBgColor_toggled(bool)));
        //connect(ui->radioBgImg, SIGNAL(toggled(bool)), this, SLOT(on_radioBgImg_toggled(bool)));
    }


    // Lyrics
    {
        QFont font = mainWin->lyricsWidget()->textFont();
        setLabelFontInfo(&font);

        int l1y = mainWin->lyricsWidget()->line1Y();
        int l2y = mainWin->lyricsWidget()->line2Y();
        int anmtTime = mainWin->lyricsWidget()->animationTime();
        bool autosize = mainWin->lyricsWidget()->isAutoFontSize();
        ui->spinLint1Y->setValue(l1y);
        ui->spinLint2Y->setValue(l2y);
        ui->spinAnmtTime->setValue(anmtTime);
        ui->chbLyrAutoSize->setChecked(autosize);

        LinePosition l1 = mainWin->lyricsWidget()->line1Position();
        LinePosition l2 = mainWin->lyricsWidget()->line2Position();
        ui->cbLine1X->setCurrentIndex(static_cast<int>(l1));
        ui->cbLine2X->setCurrentIndex(static_cast<int>(l2));

        QString textColor =  mainWin->lyricsWidget()->textColor().name();
        QString textBorderColor = mainWin->lyricsWidget()->textBorderColor().name();
        QString textBorderOutColor = mainWin->lyricsWidget()->textBorderOutColor().name();
        int tW = mainWin->lyricsWidget()->textBorderWidth();
        int tOW = mainWin->lyricsWidget()->textBorderOutWidth();
        ui->lbTextColor->setText(textColor);
        ui->lbTextColor->setStyleSheet("background-color : " + textColor);
        ui->lbTextBorderColor->setText(textBorderColor);
        ui->lbTextBorderColor->setStyleSheet("background-color : " + textBorderColor);
        ui->lbTextBorderOutColor->setText(textBorderOutColor);
        ui->lbTextBorderOutColor->setStyleSheet("background-color : " + textBorderOutColor);
        ui->spinTextBorderWidth->setValue(tW);
        ui->spinTextBorderOutWidth->setValue(tOW);


        QString curColor =  mainWin->lyricsWidget()->curColor().name();
        ui->lbCurColor->setStyleSheet("background-color : " + curColor);
        ui->lbCurColor->setText(curColor);

        QString curBorderColor =  mainWin->lyricsWidget()->curBorderColor().name();
        QString curBorderOutColor = mainWin->lyricsWidget()->curBorderOutColor().name();
        ui->lbCurBorderColor->setStyleSheet("background-color : " + curBorderColor);
        ui->lbCurBorderColor->setText(curBorderColor);
        ui->lbCurBorderOutColor->setStyleSheet("background-color : " + curBorderOutColor);
        ui->lbCurBorderOutColor->setText(curBorderOutColor);

        int w = mainWin->lyricsWidget()->curBorderWidth();
        int w2 = mainWin->lyricsWidget()->curBorderOutWidth();
        ui->spinCurBorderWidth->setValue(w);
        ui->spinCurBorderOutWidth->setValue(w2);

        connect(ui->spinLint1Y, SIGNAL(valueChanged(int)),
                this, SLOT(onSpinLine1YValueChanged(int)));
        connect(ui->spinLint2Y, SIGNAL(valueChanged(int)),
                this, SLOT(onSpinLine2YValueChanged(int)));
        connect(ui->spinAnmtTime, SIGNAL(valueChanged(int)),
                this, SLOT(onSpinAnmtTimeValueChanged(int)));
        connect(ui->chbLyrAutoSize, SIGNAL(toggled(bool)),
                this, SLOT(onChbLyrAutoSizeToggled(bool)));

        connect(ui->spinTextBorderWidth, SIGNAL(valueChanged(int)),
                this, SLOT(onSpinTextBorderWidthValueChanged(int)));
        connect(ui->spinTextBorderOutWidth, SIGNAL(valueChanged(int)),
                this, SLOT(onSpinTextBorderOutWidthValueChanged(int)));

        connect(ui->spinCurBorderWidth, SIGNAL(valueChanged(int)),
                this, SLOT(onSpinCurBorderWidthValueChanged(int)));
        connect(ui->spinCurBorderOutWidth, SIGNAL(valueChanged(int)),
                this, SLOT(onSpinCurBorderOutWidthValueChanged(int)));
    }


    // Database
    ui->leNCNPath->setText(db->ncnPath());
    ui->leHNKPath->setText(db->hnkPath());
    ui->leEMKPath->setText(db->emkPath());
    ui->leSMDPath->setText(db->smdPath());
    ui->leMKKPath->setText(db->mkkPath());
    ui->leKARPath->setText(db->karPath());
    ui->lbCountSongsValue->setText(tr("%1 เพลง").arg(db->count()));

    if (db->isRunning())
    {
        ui->barUpdateSongs->setMaximum(db->updateCount());
        ui->btnUpdateSongs->setEnabled(false);
        ui->btnUpdateNCN->setEnabled(false);
        ui->btnUpdateHNK->setEnabled(false);
        ui->btnUpdateEMK->setEnabled(false);
        ui->btnUpdateSMD->setEnabled(false);
        ui->btnUpdateMKK->setEnabled(false);
        ui->btnUpdateKAR->setEnabled(false);
        ui->btnNCNPath->setEnabled(false);
        ui->btnHNKPath->setEnabled(false);
        ui->btnEMKPath->setEnabled(false);
        ui->btnSMDPath->setEnabled(false);
        ui->btnMKKPath->setEnabled(false);
        ui->btnKARPath->setEnabled(false);
        ui->lbCountSongsText->setEnabled(false);
        ui->lbCountSongsValue->setEnabled(false);
        ui->btnClearSongList->setEnabled(false);

        // เปิดไดอะล็อกซ้ำระหว่างกำลังอัปเดตอยู่: แสดงสถานะในปุ่มอัปเดตให้ตรงกัน
        ui->btnUpdateSongs->setText(tr("กำลังปรับปรุง"));
        ui->btnUpdateNCN->setText(tr("กำลังปรับปรุง"));
        ui->btnUpdateHNK->setText(tr("กำลังปรับปรุง"));
        ui->btnUpdateEMK->setText(tr("กำลังปรับปรุง"));
        ui->btnUpdateSMD->setText(tr("กำลังปรับปรุง"));
        ui->btnUpdateMKK->setText(tr("กำลังปรับปรุง"));
        ui->btnUpdateKAR->setText(tr("กำลังปรับปรุง"));
    }
    else
    {
        ui->lbUpdateText->hide();
        ui->lbUpdateValue->hide();
    }

    connect(db, SIGNAL(updateCountChanged(int)), ui->barUpdateSongs, SLOT(setMaximum(int)));
    connect(db, SIGNAL(updatePositionChanged(int)), ui->barUpdateSongs, SLOT(setValue(int)));
    connect(db, SIGNAL(updateSongNameChanged(QString)), ui->lbUpdateValue, SLOT(setText(QString)));
    connect(db, SIGNAL(finished()), this, SLOT(on_upDbUpdateFinished()));


    // Device
    initDeviceTab();


    { // Synth tab
        MidiSynthesizer *synth =  mainWin->midiPlayer()->midiSynthesizer();

        ui->chbSfLoadAll->setChecked(synth->isLoadAllSoundfont());
        ui->listsfFiles->addItems(synth->soundfontFiles());

        if (synth->equalizer31BandFXs()[0]->isOn())
            ui->btnEq->setIcon(QIcon(":/Icons/circle_green.png"));
        else
            ui->btnEq->setIcon(QIcon(":/Icons/circle_red.png"));

        if (synth->reverbFXs()[0]->isOn())
            ui->btnReverb->setIcon(QIcon(":/Icons/circle_green.png"));
        else
            ui->btnReverb->setIcon(QIcon(":/Icons/circle_red.png"));

        if (synth->chorusFXs()[0]->isOn())
            ui->btnChorus->setIcon(QIcon(":/Icons/circle_green.png"));
        else
            ui->btnChorus->setIcon(QIcon(":/Icons/circle_red.png"));


        connect(ui->sliderSfVolume, SIGNAL(valueChanged(int)),
                   this, SLOT(onSliderSfValueChanged(int)));

        connect(ui->listsfFiles, SIGNAL(currentRowChanged(int)),
                this, SLOT(onListSfCurrentRowChanged(int)));

        connect(ui->chbSfLoadAll, SIGNAL(toggled(bool)),
                this, SLOT(onChbSfLoadAllToggled(bool)));
    }

    // คืนขนาด/ตำแหน่งหน้าต่างจากที่บันทึกไว้ใน LyricBox.conf (ถ้ามี)
    restoreGeometry(settings->value("SettingsDialogGeometry").toByteArray());
}

SettingsDialog::~SettingsDialog()
{
    settings->setValue("SettingsDialogGeometry", saveGeometry());

    MidiSynthesizer *synth = mainWin->midiPlayer()->midiSynthesizer();

    // setting soundfont volume
    settings->beginWriteArray("SynthSoundfontsVolume");
    for (int i=0; i<ui->listsfFiles->count(); i++) {
        settings->setArrayIndex(i);
        settings->setValue("SoundfontVolume", (int)(synth->soundfontVolume(i) * 100));
    }
    settings->endArray();

    delete settings;
    delete ui;
}

void SettingsDialog::setLabelFontInfo(QFont *font)
{
    QString fFamily = font->family();
    QString fSize = QString::number(font->pointSize());
    QString fStyle = "";

    switch (font->weight()) {
        case QFont::Thin:       fStyle = "Thin";        break;
        case QFont::ExtraLight: fStyle = "ExtraLight";  break;
        case QFont::Light:      fStyle = "Light";       break;
        case QFont::Normal:     fStyle = "Normal";      break;
        case QFont::Medium:     fStyle = "Medium";      break;
        case QFont::DemiBold:   fStyle = "DemiBold";    break;
        case QFont::Bold:       fStyle = "Bold";        break;
        case QFont::ExtraBold:  fStyle = "ExtraBold";   break;
        case QFont::Black:      fStyle = "Black";       break;
    }

    if (font->italic()) fStyle += " Italic";
    if (font->underline()) fStyle += " Underline";
    if (font->strikeOut()) fStyle += " StrikeOut";

    ui->leFont->setText(" " + fFamily + " " + fStyle + " " + fSize);
}

void SettingsDialog::initDeviceTab()
{
    // Midi out device
    MidiPlayer *player = mainWin->midiPlayer();
    int dfd = player->midiOutPortNumber();


    for (QString d : MidiPlayer::midiDevices()) {
        ui->cbMidiOut->addItem(d);
    }
    ui->cbMidiOut->addItem("Midi Synthesizer (SoundFont)");
    if (dfd == -1)
        ui->cbMidiOut->setCurrentIndex( ui->cbMidiOut->count() - 1 );
    else
        ui->cbMidiOut->setCurrentIndex( dfd );


    // Midi In device
    ui->cbMidiIn->addItem("None");
    for (QString deviceName : MidiPlayer::midiInDevices()) {
        ui->cbMidiIn->addItem(deviceName);
    }
    ui->cbMidiIn->setCurrentIndex(player->midiInPortNumber()+1);


    // Audio devices
    // Block signals while populating: the auto-connected currentIndexChanged
    // slot would otherwise fire on the first addItem (index 0) and overwrite the
    // real saved/selected device with the first entry.
    ui->cbAudioOut->blockSignals(true);
    QStringList dvnames = MidiSynthesizer::audioDevices();
    int aSelected = 0;
    for (int i=1; i<dvnames.count(); i++)
    {
        ui->cbAudioOut->addItem(dvnames[i]);
        if (i == player->midiSynthesizer()->defaultDevice())
            aSelected = i-1;
    }
    ui->cbAudioOut->setCurrentIndex(aSelected);
    ui->cbAudioOut->blockSignals(false);


    { // lock drum, snare, bass
        ui->cbLockDrum->addItems(MidiHelper::drumKitNumberNames());
        ui->cbLockSnare->addItems(MidiHelper::snareNumberName());

        QStringList intsNames = MidiHelper::GMInstrumentNumberNames();
        for (int i=32; i<40; i++) {
            ui->cbLockBass->addItem(intsNames[i]);
        }

        ui->cbLockDrum->setCurrentIndex( player->lockDrumNumber() );
        ui->cbLockBass->setCurrentIndex( player->lockBassNumber() - 32 );
        if (player->lockSnareNumber() == 38)
            ui->cbLockSnare->setCurrentIndex(0);
        else
            ui->cbLockSnare->setCurrentIndex(1);

        // check lock or not
        if (player->isLockDrum())
            ui->chbLockDrum->setChecked(true);
        else
            ui->cbLockDrum->setEnabled(false);

        if (player->isLockSnare())
            ui->chbLockSnare->setChecked(true);
        else
            ui->cbLockSnare->setEnabled(false);

        if (player->isLockBass())
            ui->chbLockBass->setChecked(true);
        else
            ui->cbLockBass->setEnabled(false);
    }

    MidiSynthesizer *synth = player->midiSynthesizer();
    ui->chbSynthFx->setChecked(synth->isUseFXRC());
    // Engine profile + ค่าขั้นสูง อยู่ใน FluidSynth.conf (โหลดเข้า synth แล้วตอน startup
    // หรือโหลดซ้ำจากไฟล์ตรงนี้กรณีผู้ใช้แก้ไฟล์เอง) — checkbox โหมดประสิทธิภาพย้ายไปอยู่ใน
    // ไดอะล็อก "ตั้งค่า FluidSynth ขั้นสูง" แทนแล้ว

    // ค่า buffer ที่บันทึกไว้: แสดงทั้ง slider และ spin ให้ตรงกันก่อนต่อสัญญาณ
    {
        const int buf = settings->value("SynthBuffer", 100).toInt();
        ui->sliderBuffer->setValue(buf);
        ui->spinBuffer->setValue(buf);
    }

    connect(ui->chbLockDrum, SIGNAL(toggled(bool)), this, SLOT(onChbLockDrumToggled(bool)));
    connect(ui->chbLockSnare, SIGNAL(toggled(bool)), this, SLOT(onChbLockSnareToggled(bool)));
    connect(ui->chbLockBass, SIGNAL(toggled(bool)), this, SLOT(onChbLockBassToggled(bool)));

    connect(ui->chbSynthFx, SIGNAL(toggled(bool)), this, SLOT(onChbUseFXToggled(bool)));
    connect(ui->chbSynthFx, SIGNAL(toggled(bool)), this, SLOT(onChbUseFXToggled(bool)));
    connect(ui->btnAdvancedFluidSynth, &QPushButton::clicked, this, &SettingsDialog::on_btnAdvancedFluidSynth_clicked);
    connect(ui->sliderBuffer, SIGNAL(valueChanged(int)), this, SLOT(onSliderBufferValueChanged(int)));
    connect(ui->spinBuffer, SIGNAL(valueChanged(int)), this, SLOT(onSpinBufferValueChanged(int)));
}

void SettingsDialog::on_chbRemoveFromList_toggled(bool checked)
{
    settings->setValue("RemoveFromPlaylist", checked);
    mainWin->setRemoveFromPlaylist(checked);
}

void SettingsDialog::on_chbAutoPlaynext_toggled(bool checked)
{
    settings->setValue("AutoPlayNext", checked);
    mainWin->setAutoPlayNext(checked);
}

void SettingsDialog::onSpinSearchValueChanged(int i)
{
    settings->setValue("SearchTimeout", i);
    mainWin->setSearchTimeout(i);
}

void SettingsDialog::onSpinPlaylistValueChanged(int i)
{
    settings->setValue("PlaylistTimeout", i);
    mainWin->setPlaylistTimeout(i);
}

void SettingsDialog::on_cbTheme_currentIndexChanged(int index)
{
    const QString theme = (index == 1) ? "Light" : (index == 2) ? "Dark" : "System";

    // บันทึกใน LyricBox.conf (ไฟล์เดียวกับค่าตั้งค่าอื่น ๆ) ไม่ใช่ Style.ini แยกต่างหาก
    settings->setValue("Theme", theme);

    // การบังคับพาเลตต์ Light/Dark ต้องใช้สไตล์ Fusion: เปิดใช้ทันทีเมื่อผู้ใช้เลือกชัด ๆ
    if ((theme == "Light" || theme == "Dark")) {
        settings->setValue("Fusion", true);
        if (qApp->style()->objectName() != "fusion")
            qApp->setStyle(QStyleFactory::create("Fusion"));
    }
    settings->sync();

    // Apply immediately so the change is visible without restarting.
    Utils::applyTheme(theme);
}

void SettingsDialog::onRadioBgColorToggled(bool checked)
{
    if (checked) {
        setBackgroundControls(true, false, false);

        settings->setValue("BackgroundType", Background::Color);
        mainWin->backgroundWidget()->setBackgroundType(Background::Color);
        if (mainWin->secondMonitorDlg() != nullptr)
            mainWin->secondMonitorDlg()->backgroundWidget()->setBackgroundType(Background::Color);
    }
}

void SettingsDialog::onRadioBgImgToggled(bool checked)
{
    if (checked) {
        setBackgroundControls(false, true, false);

        settings->setValue("BackgroundType", Background::Image);
        mainWin->backgroundWidget()->setBackgroundType(Background::Image);
        if (mainWin->secondMonitorDlg() != nullptr)
            mainWin->secondMonitorDlg()->backgroundWidget()->setBackgroundType(Background::Image);
    }
}

void SettingsDialog::onRadioBgTransparentToggled(bool checked)
{
    if (checked) {
        setBackgroundControls(false, false, true);

        settings->setValue("BackgroundType", Background::Transparent);
        mainWin->backgroundWidget()->setBackgroundType(Background::Transparent);
        if (mainWin->secondMonitorDlg() != nullptr)
            mainWin->secondMonitorDlg()->backgroundWidget()->setBackgroundType(Background::Transparent);
    }
}

void SettingsDialog::onSliderBgTransparencyValueChanged(int value)
{
    ui->lbBgTransparencyValue->setText(QString::number(value) + "%");
    settings->setValue("BackgroundTransparency", value);
    mainWin->backgroundWidget()->setBackgroundTransparency(value);
    if (mainWin->secondMonitorDlg() != nullptr)
        mainWin->secondMonitorDlg()->backgroundWidget()->setBackgroundTransparency(value);
}

void SettingsDialog::setBackgroundControls(bool colorEnabled, bool imageEnabled, bool transparencyEnabled)
{
    ui->lbBgColorN->setEnabled(colorEnabled);
    ui->lbBgColor->setEnabled(colorEnabled);
    ui->btnBgColor->setEnabled(colorEnabled);

    ui->lbBgImgN->setEnabled(imageEnabled);
    ui->btnBgImg->setEnabled(imageEnabled);
    ui->leBgImgPath->setEnabled(imageEnabled);

    ui->lbBgTransparencyN->setEnabled(transparencyEnabled);
    ui->sliderBgTransparency->setEnabled(transparencyEnabled);
    ui->lbBgTransparencyValue->setEnabled(transparencyEnabled);
}

void SettingsDialog::on_btnBgColor_clicked()
{
    QColor lC(ui->lbBgColor->text());
    QColor color = QColorDialog::getColor(lC, this, "Select Color",
                                          QColorDialog::DontUseNativeDialog);
    if (color.isValid()) {
        settings->setValue("BackgroundColor", color.name());
        ui->lbBgColor->setText(color.name());
        ui->lbBgColor->setStyleSheet("background-color : " + color.name());
        mainWin->backgroundWidget()->setBackgroundColor(color);
        if (mainWin->secondMonitorDlg() != nullptr)
            mainWin->secondMonitorDlg()->backgroundWidget()->setBackgroundColor(color);
    }
}

void SettingsDialog::on_btnBgImg_clicked()
{
    //QStringList filters;
    //filters << "Image files (*.png *.PNG *.jpg *.JPG)";
    QString f = QFileDialog::getOpenFileName(this, "Select File", Utils::LAST_OPEN_DIR,
                                             "Image files (*.png *.PNG *.jpg *.JPG)");
    if (f != "") {
        settings->setValue("BackgroundImage", f);
        ui->leBgImgPath->setText(f);
        mainWin->backgroundWidget()->setBackgroundImage(f);
        if (mainWin->secondMonitorDlg() != nullptr)
            mainWin->secondMonitorDlg()->backgroundWidget()->setBackgroundImage(f);

        Utils::LAST_OPEN_DIR = QFileInfo(f).dir().absolutePath();//QDir().absoluteFilePath(f);
    }
}

void SettingsDialog::on_btnNCNPath_clicked()
{
    QString path = QFileDialog::getExistingDirectory(this, tr("เลือกที่เก็บไฟล์เพลง NCN"), Utils::LAST_OPEN_DIR,
                                                    QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);

    if (path == "")
        return;

    Utils::LAST_OPEN_DIR = path;

    if (db->isNCNPath(path)) {
        settings->setValue("NCNPath", path);
        ui->leNCNPath->setText(path);
        db->setNcnPath(path);
    } else {
        QString title = tr("ที่เก็บเพลงไม่ถูกต้อง");
        QString msg = tr("ต้องมีโฟลเดอร์ Cursor, Lyrics, และ Song อยู่ในที่เก็บเพลง");
        QMessageBox::information(this, title, msg, QMessageBox::Ok);
    }

}

void SettingsDialog::on_btnHNKPath_clicked()
{
    QString path = QFileDialog::getExistingDirectory(
                this, tr("เลือกที่เก็บไฟล์เพลง HNK"), Utils::LAST_OPEN_DIR,
                QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);

    if (path == "")
        return;

    Utils::LAST_OPEN_DIR = path;

    ui->leHNKPath->setText(path);
    db->setHNKPath(path);
    settings->setValue("HNKPath", path);
}

void SettingsDialog::on_btnEMKPath_clicked()
{
    QString path = QFileDialog::getExistingDirectory(
                this, tr("เลือกที่เก็บไฟล์เพลง EMK"), Utils::LAST_OPEN_DIR,
                QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);

    if (path == "")
        return;

    Utils::LAST_OPEN_DIR = path;

    ui->leEMKPath->setText(path);
    db->setEMKPath(path);
    settings->setValue("EMKPath", path);
}

void SettingsDialog::on_btnSMDPath_clicked()
{
    QString path = QFileDialog::getExistingDirectory(
                this, tr("เลือกที่เก็บไฟล์เพลง SMD"), Utils::LAST_OPEN_DIR,
                QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);

    if (path == "")
        return;

    Utils::LAST_OPEN_DIR = path;

    ui->leSMDPath->setText(path);
    db->setSMDPath(path);
    settings->setValue("SMDPath", path);
}

void SettingsDialog::on_btnMKKPath_clicked()
{
    QString path = QFileDialog::getExistingDirectory(
                this, tr("เลือกที่เก็บไฟล์เพลง MKK"), Utils::LAST_OPEN_DIR,
                QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);

    if (path == "")
        return;

    Utils::LAST_OPEN_DIR = path;

    ui->leMKKPath->setText(path);
    db->setMKKPath(path);
    settings->setValue("MKKPath", path);
}

void SettingsDialog::on_btnKARPath_clicked()
{
    QString path = QFileDialog::getExistingDirectory(
                this, tr("เลือกที่เก็บไฟล์เพลง KAR"), Utils::LAST_OPEN_DIR,
                QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);

    if (path == "")
        return;

    Utils::LAST_OPEN_DIR = path;

    ui->leKARPath->setText(path);
    db->setKarPath(path);
    settings->setValue("KARPath", path);
}

void SettingsDialog::startSongUpdate(const QString &onlyType)
{
    if (db->isRunning())
        return;

    const bool hasNCN = db->isNCNPath(ui->leNCNPath->text());
    const bool hasKAR = !ui->leKARPath->text().isEmpty() && QDir(ui->leKARPath->text()).exists();
    bool hasArchives = false;
#if have_hnk || have_emk || have_smd || have_mkk
    hasArchives = (!ui->leHNKPath->text().isEmpty() && QDir(ui->leHNKPath->text()).exists())
               || (!ui->leEMKPath->text().isEmpty() && QDir(ui->leEMKPath->text()).exists())
               || (!ui->leSMDPath->text().isEmpty() && QDir(ui->leSMDPath->text()).exists())
               || (!ui->leMKKPath->text().isEmpty() && QDir(ui->leMKKPath->text()).exists());
#endif

    // ตรวจว่าโฟลเดอร์ของชนิดที่จะอัปเดตใช้งานได้ (onlyType ว่าง = อัปเดตทุกชนิด)
    bool usable = false;
    if (onlyType.isEmpty())
        usable = hasNCN || hasArchives || hasKAR;
    else if (onlyType == "NCN")
        usable = hasNCN;
    else if (onlyType == "KAR")
        usable = hasKAR;
    else {
        const QString &p = (onlyType == "EMK") ? ui->leEMKPath->text()
                         : (onlyType == "SMD") ? ui->leSMDPath->text()
                         : (onlyType == "MKK") ? ui->leMKKPath->text()
                                               : ui->leHNKPath->text();
        usable = !p.isEmpty() && QDir(p).exists();
    }

    if (!usable) {
        QString title = tr("ไม่สามารถปรับปรุงฐานข้อมูลได้");
        QString msg = tr("ไม่พบโฟลเดอร์เพลงที่ใช้งานได้"
                         "\nโปรดเลือกโฟลเดอร์ NCN, HNK, EMK, SMD, MKK หรือ KAR ให้ถูกต้อง");
        QMessageBox::information(this, title, msg, QMessageBox::Ok);
        return;
    }

    settings->setValue("NCNPath", ui->leNCNPath->text());
    settings->setValue("HNKPath", ui->leHNKPath->text());
    settings->setValue("EMKPath", ui->leEMKPath->text());
    settings->setValue("SMDPath", ui->leSMDPath->text());
    settings->setValue("MKKPath", ui->leMKKPath->text());
    settings->setValue("KARPath", ui->leKARPath->text());

    db->setNcnPath(ui->leNCNPath->text());
    db->setHNKPath(ui->leHNKPath->text());
    db->setEMKPath(ui->leEMKPath->text());
    db->setSMDPath(ui->leSMDPath->text());
    db->setMKKPath(ui->leMKKPath->text());
    db->setKarPath(ui->leKARPath->text());

    ui->lbUpdateText->show();
    ui->lbUpdateValue->show();

    // ปุ่มที่กดเปลี่ยนข้อความแสดงสถานะระหว่างทำงาน จนกว่าจะอัปเดตเสร็จ (คืนข้อความใน on_upDbUpdateFinished)
    if (auto *btn = qobject_cast<QPushButton *>(sender())) {
        mUpdatingBtn = btn;
        btn->setText(tr("กำลังปรับปรุง"));
    }

    ui->btnUpdateSongs->setEnabled(false);
    ui->btnUpdateNCN->setEnabled(false);
    ui->btnUpdateHNK->setEnabled(false);
    ui->btnUpdateEMK->setEnabled(false);
    ui->btnUpdateSMD->setEnabled(false);
    ui->btnUpdateMKK->setEnabled(false);
    ui->btnUpdateKAR->setEnabled(false);
    ui->btnClearSongList->setEnabled(false);
    ui->btnNCNPath->setEnabled(false);
    ui->btnHNKPath->setEnabled(false);
    ui->btnEMKPath->setEnabled(false);
    ui->btnSMDPath->setEnabled(false);
    ui->btnMKKPath->setEnabled(false);
    ui->btnKARPath->setEnabled(false);
    ui->lbCountSongsText->setEnabled(false);
    ui->lbCountSongsValue->setEnabled(false);

    db->setUpdateType(UpdateType::UpdateAll);
    db->setUpdateOnlyType(onlyType);
    mUpdateRan = true;
    db->start();
}

void SettingsDialog::on_btnUpdateSongs_clicked() { startSongUpdate(QString()); }
void SettingsDialog::on_btnUpdateNCN_clicked()  { startSongUpdate("NCN"); }
void SettingsDialog::on_btnUpdateHNK_clicked()  { startSongUpdate("HNK"); }
void SettingsDialog::on_btnUpdateEMK_clicked()  { startSongUpdate("EMK"); }
void SettingsDialog::on_btnUpdateSMD_clicked()  { startSongUpdate("SMD"); }
void SettingsDialog::on_btnUpdateMKK_clicked()  { startSongUpdate("MKK"); }
void SettingsDialog::on_btnUpdateKAR_clicked()  { startSongUpdate("KAR"); }

void SettingsDialog::on_btnClearSongList_clicked()
{
    QString title = tr("คำเตือน");
    QString msg = tr("ต้องการจะล้างรายการเพลงทั้งหมด ?");
    int ret = QMessageBox::warning(this, title, msg,
                               QMessageBox::Ok | QMessageBox::Cancel,
                               QMessageBox::Ok); 
    if(ret == QMessageBox::Ok) {
	db->clearSong();
        QString titleOK = tr("เสร็จสิ้น");
	QString msgOK = tr("ล้างรายการเพลงทั้งหมดเสร็จสิ้น");
        QMessageBox::information(this,titleOK,msgOK);
	ui->lbCountSongsValue->setText(tr("%1 เพลง").arg(db->count()));
    }
}

void SettingsDialog::on_upDbUpdateFinished()
{
    // คืนข้อความปุ่มอัปเดตกลับเป็นคำสั่งเดิม (ตอนทำงานปุ่มที่กดจะแสดง "กำลังปรับปรุง")
    ui->btnUpdateSongs->setText(tr("ปรับปรุง"));
    ui->btnUpdateNCN->setText(tr("ปรับปรุง"));
    ui->btnUpdateHNK->setText(tr("ปรับปรุง"));
    ui->btnUpdateEMK->setText(tr("ปรับปรุง"));
    ui->btnUpdateSMD->setText(tr("ปรับปรุง"));
    ui->btnUpdateMKK->setText(tr("ปรับปรุง"));
    ui->btnUpdateKAR->setText(tr("ปรับปรุง"));
    mUpdatingBtn = nullptr;

    ui->btnHNKPath->setEnabled(true);
    ui->btnEMKPath->setEnabled(true);
    ui->btnSMDPath->setEnabled(true);
    ui->btnMKKPath->setEnabled(true);
    ui->btnNCNPath->setEnabled(true);
    ui->btnKARPath->setEnabled(true);
    ui->btnUpdateNCN->setEnabled(true);
    ui->btnUpdateHNK->setEnabled(true);
    ui->btnUpdateEMK->setEnabled(true);
    ui->btnUpdateSMD->setEnabled(true);
    ui->btnUpdateMKK->setEnabled(true);
    ui->btnUpdateKAR->setEnabled(true);
    ui->lbCountSongsText->setEnabled(true);
    ui->lbCountSongsValue->setEnabled(true);
    ui->lbUpdateText->hide();
    ui->lbUpdateValue->hide();
    ui->btnUpdateSongs->setEnabled(true);

    // แจ้งเมื่อบันทึกเสร็จ (เฉพาะรอบที่เริ่มจากไดอะล็อกนี้)
    if (mUpdateRan) {
        mUpdateRan = false;
        QMessageBox::information(this, tr("ปรับปรุงเสร็จสิ้น"),
                                 tr("บันทึกข้อมูลเพลงลงฐานข้อมูลเสร็จสิ้น"));
    }
    ui->btnClearSongList->setEnabled(true);
    ui->lbCountSongsValue->setText(tr("%1 เพลง").arg(db->count()));
}

void SettingsDialog::on_btnMapChannel_clicked()
{
    MapChannelDialog d(this, mainWin->midiPlayer());
    d.setModal(true);
    d.adjustSize();
    d.setMinimumSize(d.size());
    d.exec();
}

void SettingsDialog::on_cbMidiOut_activated(int index)
{
    mainWin->stop();

    if (index == (ui->cbMidiOut->count() - 1)) {
        settings->setValue("MidiOut", -1);
        mainWin->midiPlayer()->setMidiOut(-1);
    } else {
        settings->setValue("MidiOut", index);
        mainWin->midiPlayer()->setMidiOut(index);
    }

    QList<int> ports;
    for (int i=0; i<16; i++) {
        ports.append(mainWin->midiPlayer()->midiChannel()[i].port());
    }
    settings->setValue("MidiChannelMapper", QVariant::fromValue(ports));
}

void SettingsDialog::on_cbMidiIn_activated(int index)
{
    mainWin->midiPlayer()->setMidiIn(index-1);
    settings->setValue("MidiIn", index-1);
}

void SettingsDialog::on_cbAudioOut_activated(int index)
{
    /*if (ui->cbAudioOut->currentText() == "Default") {
        BASS_SetDevice(-1);
        settings->setValue("AudioOut", -1);
        return;
    }*/
    MidiSynthesizer *synth = mainWin->midiPlayer()->midiSynthesizer();

    synth->setDefaultDevice(index+1);
    settings->setValue("SynthDefaultDevice", index+1);
    /*if (BASS_SetDevice(index) == BASS_OK) {
        settings->setValue("defaultAudioDevice", index);
    } else {
        QString title = "ไม่สามรถใช้อุปกรณ์เสียงที่เลือกได้";
        QString msg = "โปรดเลือกอุปกรณ์เสียงขาออกตัวอื่น หรือลองใหม่ในภายหลัง";
        QMessageBox::information(this, title, msg, QMessageBox::Ok);
        BASS_SetDevice(-1);
        ui->cbAudioOut->setCurrentIndex( BASS_GetDevice() );
    }*/
}

void SettingsDialog::onChbLockDrumToggled(bool checked)
{
    if (checked) {
        ui->cbLockDrum->setEnabled(true);
        mainWin->midiPlayer()->setLockDrum(true, ui->cbLockDrum->currentIndex());
    }
    else {
        ui->cbLockDrum->setEnabled(false);
        mainWin->midiPlayer()->setLockDrum(false);
    }

    settings->setValue("MidiLockDrum", checked);
}

void SettingsDialog::onChbLockSnareToggled(bool checked)
{
    if (checked) {
        ui->cbLockSnare->setEnabled(true);
        if (ui->cbLockSnare->currentIndex() == 0)
            mainWin->midiPlayer()->setLockSnare(true, 38);
        else
            mainWin->midiPlayer()->setLockSnare(true, 40);
    }
    else {
        ui->cbLockSnare->setEnabled(false);
        mainWin->midiPlayer()->setLockSnare(false);
    }

    settings->setValue("MidiLockSnare", checked);
}

void SettingsDialog::onChbLockBassToggled(bool checked)
{
    if (checked) {
        ui->cbLockBass->setEnabled(true);
        mainWin->midiPlayer()->setLockBass(true, ui->cbLockBass->currentIndex() + 32);
    }
    else {
        ui->cbLockBass->setEnabled(false);
        mainWin->midiPlayer()->setLockBass(false);
    }

    settings->setValue("MidiLockBass", checked);
}

void SettingsDialog::on_cbLockDrum_activated(int index)
{
    mainWin->midiPlayer()->setLockDrum(true, index);
    settings->setValue("MidiLockDrumNumber", index);
}

void SettingsDialog::on_cbLockSnare_activated(int index)
{
    int n = 38;
    if (index == 0)
        n = 38;
    else
        n = 40;

    mainWin->midiPlayer()->setLockSnare(true, n);
    settings->setValue("MidiLockSnareNumber", n);
}

void SettingsDialog::on_cbLockBass_activated(int index)
{
    mainWin->midiPlayer()->setLockBass(true, index + 32);
    settings->setValue("MidiLockBassNumber", index + 32);
}

void SettingsDialog::onChbUseFXToggled(bool checked)
{
    mainWin->midiPlayer()->midiSynthesizer()->setUseFXRC(checked);
    settings->setValue("SynthUseFXRC", checked);
}

// ----- Advanced FluidSynth settings (FluidSynth.conf, alongside LyricBox.conf) -----

static const char *profileKey(FluidSynthEngine::EngineProfile p)
{
    switch (p) {
    case FluidSynthEngine::EngineProfile::Performance: return "performance";
    case FluidSynthEngine::EngineProfile::Custom:      return "custom";
    default:                                           return "quality";
    }
}

static FluidSynthEngine::EngineProfile profileFromKey(const QString &k)
{
    if (k == "performance") return FluidSynthEngine::EngineProfile::Performance;
    if (k == "custom")      return FluidSynthEngine::EngineProfile::Custom;
    return FluidSynthEngine::EngineProfile::Quality;
}

void SettingsDialog::loadFluidSynthConf(MidiSynthesizer *synth)
{
    QSettings fs(CONFIG_FLUIDSYNTH_FILE_PATH, QSettings::IniFormat);
    fs.beginGroup("FluidSynth");
    if (fs.contains("EngineProfile"))
        synth->setEngineProfile(profileFromKey(fs.value("EngineProfile").toString()));
    QMap<QString, QString> values;
    for (const QString &k : fs.childKeys()) {
        if (k != "EngineProfile")
            values.insert(k, fs.value(k).toString());
    }
    fs.endGroup();
    synth->setAdvancedSettings(values);
}

bool SettingsDialog::saveFluidSynthConf(MidiSynthesizer *synth)
{
    QSettings fs(CONFIG_FLUIDSYNTH_FILE_PATH, QSettings::IniFormat);
    fs.beginGroup("FluidSynth");
    fs.remove("");
    fs.setValue("EngineProfile", profileKey(synth->engineProfile()));
    for (auto it = synth->advancedSettings().constBegin();
         it != synth->advancedSettings().constEnd(); ++it)
        fs.setValue(it.key(), it.value());
    fs.endGroup();
    fs.sync();
    return fs.status() == QSettings::NoError;
}

void SettingsDialog::on_btnAdvancedFluidSynth_clicked()
{
    // Re-entry guard: a stale/queued click on this button must not open a
    // second dialog while one is already up (symptom: dialog closes then
    // immediately reappears, needing a second close).
    static bool sAdvancedOpen = false;
    if (sAdvancedOpen)
        return;
    sAdvancedOpen = true;

    // Disconnect the button while the dialog runs so no queued click can
    // re-trigger this slot the moment exec() returns.
    disconnect(ui->btnAdvancedFluidSynth, &QPushButton::clicked, this,
               &SettingsDialog::on_btnAdvancedFluidSynth_clicked);

    MidiSynthesizer *synth = mainWin->midiPlayer()->midiSynthesizer();
    loadFluidSynthConf(synth); // โหลดล่าสุดจากไฟล์ (กรณีแก้ไฟล์เอง)

    FluidSynthEngine::EngineProfile newProfile = synth->engineProfile();
    QMap<QString, QString> newValues = synth->advancedSettings();
    int result = QDialog::Rejected;
    {
        AdvancedFluidSynthDialog dlg(this);
        // ค่าที่บันทึกต้องถูกใส่ก่อนเลือกโหมด ไม่งั้น refreshCurrentValues() จาก radio จะทับค่ากำหนดเองทิ้ง
        dlg.setValues(synth->advancedSettings());
        dlg.setProfile(synth->engineProfile());
        result = dlg.exec();
        if (result == QDialog::Accepted) {
            newProfile = dlg.profile();
            newValues = dlg.values();
        }
    } // dlg destroyed here, before any post-processing

    // Reconnect only after the dialog is gone.
    connect(ui->btnAdvancedFluidSynth, &QPushButton::clicked, this,
            &SettingsDialog::on_btnAdvancedFluidSynth_clicked);
    sAdvancedOpen = false;

    if (result != QDialog::Accepted)
        return;

    const bool changed = newProfile != synth->engineProfile()
                         || newValues != synth->advancedSettings();
    if (!changed)
        return;

    synth->setEngineProfile(newProfile);
    synth->setAdvancedSettings(newValues);
    saveFluidSynthConf(synth);
    // คุ้นเคยจาก LyricBox.conf: คีย์เก่า PerformanceMode ไม่ใช้แล้ว (profile อยู่ใน FluidSynth.conf แทน)
    settings->remove("PerformanceMode");

    // Defer stop/reopen to the next event-loop turn so nothing in this
    // click's call stack can be mistaken for a fresh button press.
    QTimer::singleShot(0, this, [this, synth] {
        if (!mainWin->midiPlayer()->isPlayerStopped())
            mainWin->stop();
        if (synth->isOpened()) {
            synth->close();
            synth->open();
        }
    });
}

void SettingsDialog::onSliderBufferValueChanged(int value)
{
    // ให้ spin แสดงค่าตรงกับ slider เสมอ (บล็อกสัญญาณกันวนกลับเข้า handler นี้ซ้ำ)
    ui->spinBuffer->blockSignals(true);
    ui->spinBuffer->setValue(value);
    ui->spinBuffer->blockSignals(false);

    MidiSynthesizer *synth = mainWin->midiPlayer()->midiSynthesizer();

    // ให้ engine ใช้ค่าบัฟเฟอร์ใหม่ตั้งแต่รอบ open ครั้งนี้ (เดิมค่าถูกบันทึกเฉย ๆ)
    synth->setBufferMs(value);

    if (!mainWin->midiPlayer()->isPlayerStopped())
        mainWin->stop();

    if (synth->isOpened()) {
        synth->close();
        synth->open();
    } else {
    }

    settings->setValue("SynthBuffer", value);
}

void SettingsDialog::onSpinBufferValueChanged(int value)
{
    // spin ค่า buffer: ปรับค่าผ่านเส้นทางบันทึก/ใช้งานเดียวกันกับ slider
    // (เดิม spin ไม่มี handler เลย ปรับแล้วไม่บันทึกและไม่มีผลใด ๆ)
    ui->sliderBuffer->blockSignals(true);
    ui->sliderBuffer->setValue(value);
    ui->sliderBuffer->blockSignals(false);

    onSliderBufferValueChanged(value);
}

void SettingsDialog::on_btnFont_clicked()
{
    bool ok;
    QFont f = QFontDialog::getFont(&ok, mainWin->lyricsWidget()->textFont(),
                                   this, "Select Font", QFontDialog::DontUseNativeDialog);
    if (ok) {
        settings->setValue("LyricsFamily", f.family());
        settings->setValue("LyricsSize", f.pointSize());
        settings->setValue("LyricsWeight", f.weight());
        settings->setValue("LyricsItalic", f.italic());
        settings->setValue("LyricsUnderline", f.underline());
        settings->setValue("LyricsStrikeOut", f.strikeOut());

        setLabelFontInfo(&f);

        mainWin->lyricsWidget()->setTextFont(f);
        if (mainWin->secondLyrics() != nullptr)
            mainWin->secondLyrics()->setTextFont(f);
        mainWin->setSongDetailFont(f);
    }
}

void SettingsDialog::onSpinLine1YValueChanged(int v)
{
    settings->setValue("LyricsLine1Y", v);
    mainWin->lyricsWidget()->setLine1Y(v);
    if (mainWin->secondLyrics() != nullptr)
        mainWin->secondLyrics()->setLine1Y(v);
}

void SettingsDialog::onSpinLine2YValueChanged(int v)
{
    settings->setValue("LyricsLine2Y", v);
    mainWin->lyricsWidget()->setLine2Y(v);
    if (mainWin->secondLyrics() != nullptr)
        mainWin->secondLyrics()->setLine2Y(v);
}

void SettingsDialog::onSpinAnmtTimeValueChanged(int v)
{
    settings->setValue("LyricsAnimationTime", v);
    mainWin->lyricsWidget()->setAnimationTime(v);
    if (mainWin->secondLyrics() != nullptr)
        mainWin->secondLyrics()->setAnimationTime(v);
}

void SettingsDialog::onChbLyrAutoSizeToggled(bool checked)
{
    settings->setValue("LyricsAutoFontSize", checked);
    mainWin->lyricsWidget()->setAutoFontSize(checked);
    if (mainWin->secondLyrics() != nullptr)
        mainWin->secondLyrics()->setAutoFontSize(checked);
}

void SettingsDialog::on_cbLine1X_activated(int index)
{
    settings->setValue("LyricsLine1X", index);
    LinePosition p = static_cast<LinePosition>(index);
    mainWin->lyricsWidget()->setLine1Position(p);
    if (mainWin->secondLyrics() != nullptr)
        mainWin->secondLyrics()->setLine1Position(p);
}

void SettingsDialog::on_cbLine2X_activated(int index)
{
    settings->setValue("LyricsLine2X", index);
    LinePosition p = static_cast<LinePosition>(index);
    mainWin->lyricsWidget()->setLine2Position(p);
    if (mainWin->secondLyrics() != nullptr)
        mainWin->secondLyrics()->setLine2Position(p);
}

void SettingsDialog::on_btnTextColor_clicked()
{
    QColor lC = mainWin->lyricsWidget()->textColor();
    QColor color = QColorDialog::getColor(lC, this, "Select Color",
                                          QColorDialog::DontUseNativeDialog);

    if (color.isValid()) {
        QString cn = color.name();
        settings->setValue("LyricsTextColor", cn);
        ui->lbTextColor->setStyleSheet("background-color : " + cn);
        ui->lbTextColor->setText(cn);

        mainWin->lyricsWidget()->setTextColor(color);
        if (mainWin->secondLyrics() != nullptr)
            mainWin->secondLyrics()->setTextColor(color);
    }
}

void SettingsDialog::on_btnTextBorderColor_clicked()
{
    QColor lC = mainWin->lyricsWidget()->textBorderColor();
    QColor color = QColorDialog::getColor(lC, this, "Select Color",
                                          QColorDialog::DontUseNativeDialog);

    if (color.isValid()) {
        QString cn = color.name();
        settings->setValue("LyricsTextBorderColor", cn);
        ui->lbTextBorderColor->setStyleSheet("background-color : " + cn);
        ui->lbTextBorderColor->setText(cn);

        mainWin->lyricsWidget()->setTextBorderColor(color);
        if (mainWin->secondLyrics() != nullptr)
            mainWin->secondLyrics()->setTextBorderColor(color);
    }
}

void SettingsDialog::on_btnTextBorderOutColor_clicked()
{
    QColor lC = mainWin->lyricsWidget()->textBorderOutColor();
    QColor color = QColorDialog::getColor(lC, this, "Select Color",
                                          QColorDialog::DontUseNativeDialog);

    if (color.isValid()) {
        QString cn = color.name();
        settings->setValue("LyricsTextBorderOutColor", cn);
        ui->lbTextBorderOutColor->setStyleSheet("background-color : " + cn);
        ui->lbTextBorderOutColor->setText(cn);

        mainWin->lyricsWidget()->setTextBorderOutColor(color);
        if (mainWin->secondLyrics() != nullptr)
            mainWin->secondLyrics()->setTextBorderOutColor(color);
    }
}

void SettingsDialog::onSpinTextBorderWidthValueChanged(int arg1)
{
    settings->setValue("LyricsTextBorderWidth", arg1);
    mainWin->lyricsWidget()->setTextBorderWidth(arg1);
    if (mainWin->secondLyrics() != nullptr)
        mainWin->secondLyrics()->setTextBorderWidth(arg1);
}

void SettingsDialog::onSpinTextBorderOutWidthValueChanged(int arg1)
{
    settings->setValue("LyricsTextBorderOutWidth", arg1);
    mainWin->lyricsWidget()->setTextBorderOutWidth(arg1);
    if (mainWin->secondLyrics() != nullptr)
        mainWin->secondLyrics()->setTextBorderOutWidth(arg1);
}

void SettingsDialog::on_btnCurColor_clicked()
{
    QColor lC = mainWin->lyricsWidget()->curColor();
    QColor color = QColorDialog::getColor(lC, this, "Select Color",
                                          QColorDialog::DontUseNativeDialog);

    if (color.isValid()) {
        QString cn = color.name();
        settings->setValue("LyricsCurColor", cn);
        ui->lbCurColor->setStyleSheet("background-color : " + cn);
        ui->lbCurColor->setText(cn);

        mainWin->lyricsWidget()->setCurColor(color);
        if (mainWin->secondLyrics() != nullptr)
            mainWin->secondLyrics()->setCurColor(color);
    }
}

void SettingsDialog::on_btnCurBorderColor_clicked()
{
    QColor lC = mainWin->lyricsWidget()->curBorderColor();
    QColor color = QColorDialog::getColor(lC, this, "Select Color",
                                          QColorDialog::DontUseNativeDialog);

    if (color.isValid()) {
        QString cn = color.name();
        settings->setValue("LyricsCurBorderColor", cn);
        ui->lbCurBorderColor->setStyleSheet("background-color : " + cn);
        ui->lbCurBorderColor->setText(cn);

        mainWin->lyricsWidget()->setCurBorderColor(color);
        if (mainWin->secondLyrics() != nullptr)
            mainWin->secondLyrics()->setCurBorderColor(color);
    }
}

void SettingsDialog::on_btnCurBorderOutColor_clicked()
{
    QColor lC = mainWin->lyricsWidget()->curBorderOutColor();
    QColor color = QColorDialog::getColor(lC, this, "Select Color",
                                          QColorDialog::DontUseNativeDialog);

    if (color.isValid()) {
        QString cn = color.name();
        settings->setValue("LyricsCurBorderOutColor", cn);
        ui->lbCurBorderOutColor->setStyleSheet("background-color : " + cn);
        ui->lbCurBorderOutColor->setText(cn);

        mainWin->lyricsWidget()->setCurBorderOutColor(color);
        if (mainWin->secondLyrics() != nullptr)
            mainWin->secondLyrics()->setCurBorderOutColor(color);
    }
}

void SettingsDialog::onSpinCurBorderWidthValueChanged(int arg1)
{
    settings->setValue("LyricsCurBorderWidth", arg1);
    mainWin->lyricsWidget()->setCurBorderWidth(arg1);
    if (mainWin->secondLyrics() != nullptr)
        mainWin->secondLyrics()->setCurBorderWidth(arg1);
}

void SettingsDialog::onSpinCurBorderOutWidthValueChanged(int arg1)
{
    settings->setValue("LyricsCurBorderOutWidth", arg1);
    mainWin->lyricsWidget()->setCurBorderOutWidth(arg1);
    if (mainWin->secondLyrics() != nullptr)
        mainWin->secondLyrics()->setCurBorderOutWidth(arg1);
}

void SettingsDialog::on_btnSfAdd_clicked()
{
    QStringList sfFiles = QFileDialog::getOpenFileNames(this,
                                                        tr("Add Soundfont"),
                                                        Utils::LAST_OPEN_DIR,
                                                        "SoundFont (*.sf2 *.SF2 *.sfz *.SFZ)");

    if (sfFiles.count() > 0)
        Utils::LAST_OPEN_DIR = QFileInfo(sfFiles[0]).dir().absolutePath();

    MidiSynthesizer *synth = mainWin->midiPlayer()->midiSynthesizer();
    for (const QString &sf : sfFiles)
    {
        if (synth->addSoundfont(sf))
            ui->listsfFiles->addItem(sf);
        else
        {
            QString title = tr("ไฟล์ซาวด์ฟ้อนท์ไม่ถูกต้อง");
            QString msg = tr("ไม่สามารถอ่านไฟล์ ") + sf + tr(" ได้\nโปรดลองเลือกไฟล์อื่น");
            QMessageBox::warning(this, title, msg, QMessageBox::Ok);
        }
    }
    settings->setValue("SynthSoundfonts", QVariant::fromValue(synth->soundfontFiles()));

    for (int i = 0; i < SF_PRESET_COUNT; i++) {
        QString sfKey = "SynthSoundfontsMap";
        QString drKey = "SynthSoundfontsDrumMap";
        if (i > 0) {
            sfKey = sfKey + QString::number(i);
            drKey = drKey + QString::number(i);
        }
        settings->setValue(sfKey, QVariant::fromValue(synth->getMapSoundfontIndex(i)));
        settings->setValue(drKey, QVariant::fromValue(synth->getDrumMapSfIndex(i)));
    }
}

void SettingsDialog::on_btnSfRemove_clicked()
{
    int i = ui->listsfFiles->currentRow();
    if (i < 0)
        return;

    delete ui->listsfFiles->takeItem(i);

    MidiSynthesizer *synth = mainWin->midiPlayer()->midiSynthesizer();
    synth->removeSoundfont(i);

    settings->setValue("SynthSoundfonts", QVariant::fromValue(synth->soundfontFiles()));

    for (int i = 0; i < SF_PRESET_COUNT; i++) {
        QString sfKey = "SynthSoundfontsMap";
        QString drKey = "SynthSoundfontsDrumMap";
        if (i > 0) {
            sfKey = sfKey + QString::number(i);
            drKey = drKey + QString::number(i);
        }
        settings->setValue(sfKey, QVariant::fromValue(synth->getMapSoundfontIndex(i)));
        settings->setValue(drKey, QVariant::fromValue(synth->getDrumMapSfIndex(i)));
    }
}

void SettingsDialog::on_btnSfUp_clicked()
{
    int i = ui->listsfFiles->currentRow();
    if (i <= 0)
        return;

    QListWidgetItem *item = ui->listsfFiles->takeItem(i);
    ui->listsfFiles->insertItem(i-1, item);
    ui->listsfFiles->setCurrentRow(i-1);

    MidiSynthesizer *synth = mainWin->midiPlayer()->midiSynthesizer();
    synth->swapSoundfont(i, i-1);

    settings->setValue("SynthSoundfonts", QVariant::fromValue(synth->soundfontFiles()));

    for (int i = 0; i < SF_PRESET_COUNT; i++) {
        QString sfKey = "SynthSoundfontsMap";
        QString drKey = "SynthSoundfontsDrumMap";
        if (i > 0) {
            sfKey = sfKey + QString::number(i);
            drKey = drKey + QString::number(i);
        }
        settings->setValue(sfKey, QVariant::fromValue(synth->getMapSoundfontIndex(i)));
        settings->setValue(drKey, QVariant::fromValue(synth->getDrumMapSfIndex(i)));
    }
}

void SettingsDialog::on_btnSfDown_clicked()
{
    int i = ui->listsfFiles->currentRow();
    if (i == (ui->listsfFiles->count() - 1) )
        return;

    QListWidgetItem *item = ui->listsfFiles->takeItem(i);
    ui->listsfFiles->insertItem(i+1, item);
    ui->listsfFiles->setCurrentRow(i+1);

    MidiSynthesizer *synth = mainWin->midiPlayer()->midiSynthesizer();
    synth->swapSoundfont(i, i+1);

    settings->setValue("SynthSoundfonts", QVariant::fromValue(synth->soundfontFiles()));

    for (int i = 0; i < SF_PRESET_COUNT; i++) {
        QString sfKey = "SynthSoundfontsMap";
        QString drKey = "SynthSoundfontsDrumMap";
        if (i > 0) {
            sfKey = sfKey + QString::number(i);
            drKey = drKey + QString::number(i);
        }
        settings->setValue(sfKey, QVariant::fromValue(synth->getMapSoundfontIndex(i)));
        settings->setValue(drKey, QVariant::fromValue(synth->getDrumMapSfIndex(i)));
    }
}

void SettingsDialog::onSliderSfValueChanged(int value)
{
    int i = ui->listsfFiles->currentRow();
    if (i == -1)
        return;

    MidiSynthesizer *synth = mainWin->midiPlayer()->midiSynthesizer();
    synth->setSoundfontVolume(i, value / 100.0f);
    ui->lbSfVolume->setText(QString::number(value));

    // บันทึกทันทีที่เลื่อน (เดิมบันทึกเฉพาะตอนปิดไดอะล็อก และค่าที่อ่านกลับเพี้ยนเป็น -100 จาก getter เดิม)
    settings->beginWriteArray("SynthSoundfontsVolume");
    for (int row = 0; row < ui->listsfFiles->count(); row++) {
        settings->setArrayIndex(row);
        settings->setValue("SoundfontVolume", (int)(synth->soundfontVolume(row) * 100));
    }
    settings->endArray();
    settings->sync();
}

void SettingsDialog::onListSfCurrentRowChanged(int currentRow)
{
    if (currentRow == -1)
        return;

    disconnect(ui->sliderSfVolume, SIGNAL(valueChanged(int)),
               this, SLOT(onSliderSfValueChanged(int)));

    MidiSynthesizer *synth = mainWin->midiPlayer()->midiSynthesizer();
    int v = synth->soundfontVolume(currentRow) * 100;
    ui->sliderSfVolume->setValue(v);
    ui->lbSfVolume->setText(QString::number(v));

    connect(ui->sliderSfVolume, SIGNAL(valueChanged(int)),
            this, SLOT(onSliderSfValueChanged(int)));
}

void SettingsDialog::onChbSfLoadAllToggled(bool value)
{
    mainWin->midiPlayer()->midiSynthesizer()->setLoadAllSoundfont(value);
    settings->setValue("SynthSoundfontsLoadAll", value);
}

void SettingsDialog::on_btnSfMap_clicked()
{
    MapSoundfontDialog msfDlg(this, mainWin->midiPlayer()->midiSynthesizer());
    msfDlg.setModal(true);
    msfDlg.setMinimumSize(msfDlg.size());
    msfDlg.exec();
}

void SettingsDialog::on_btnEq_clicked()
{
    if (Equalizer31BandDialog::isOpenned())
        return;

    MidiSynthesizer *synth = mainWin->midiPlayer()->midiSynthesizer();

    Equalizer31BandDialog eqdlg(this, synth->equalizer31BandFXs());
    eqdlg.setModal(true);
    eqdlg.adjustSize();
    eqdlg.setFixedSize(eqdlg.size());
    eqdlg.exec();

    if (synth->equalizer31BandFXs()[0]->isOn())
        ui->btnEq->setIcon(QIcon(":/Icons/circle_green.png"));
    else
        ui->btnEq->setIcon(QIcon(":/Icons/circle_red.png"));
}

void SettingsDialog::on_btnChorus_clicked()
{
    if (Chorus2Dialog::isOpenned())
        return;

    MidiSynthesizer *synth = mainWin->midiPlayer()->midiSynthesizer();

    Chorus2Dialog crDlg(this, synth->chorusFXs());
    crDlg.setModal(true);
    crDlg.adjustSize();
    crDlg.setFixedSize(crDlg.size());
    crDlg.exec();

    if (synth->chorusFXs()[0]->isOn())
        ui->btnChorus->setIcon(QIcon(":/Icons/circle_green.png"));
    else
        ui->btnChorus->setIcon(QIcon(":/Icons/circle_red.png"));
}

void SettingsDialog::on_btnReverb_clicked()
{
    if (Reverb2Dialog::isOpenned())
        return;

    MidiSynthesizer *synth = mainWin->midiPlayer()->midiSynthesizer();

    Reverb2Dialog rvDlg(this, synth->reverbFXs());
    rvDlg.setModal(true);
    rvDlg.adjustSize();
    rvDlg.setFixedSize(rvDlg.size());
    rvDlg.exec();

    if (synth->reverbFXs()[0]->isOn())
        ui->btnReverb->setIcon(QIcon(":/Icons/circle_green.png"));
    else
        ui->btnReverb->setIcon(QIcon(":/Icons/circle_red.png"));
}

void SettingsDialog::on_btnClose_clicked()
{
    close();
}
