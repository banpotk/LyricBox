#include "ChannelMixer.h"
#include "ui_ChannelMixer.h"

#include "Midi/MidiHelper.h"
#include "Dialogs/SettingVuDialog.h"

#include <QPainter>
#include <QToolTip>
#include <QCursor>
#include <QSettings>
#include <QMenu>

#include "Config.h"


void BackgroundChMx::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setBrush(palette().color(QPalette::Text));
    p.drawRect(rect());
    p.end();
}

ChannelMixer::ChannelMixer(QWidget *parent) :
    QWidget(parent),
    ui(new Ui::ChannelMixer)
{
    ui->setupUi(this);

    player = nullptr;

    // ไม่มีพื้นหลังของตัวเอง: ให้พื้นหลังหลักของหน้าต่างทะลุผ่านหลังช่องทั้ง 16 ช่อง (ช่องชิดกัน ไม่มีแผงรอง)
    setAutoFillBackground(false);

    chs.append(ui->ch1);
    chs.append(ui->ch2);
    chs.append(ui->ch3);
    chs.append(ui->ch4);
    chs.append(ui->ch5);
    chs.append(ui->ch6);
    chs.append(ui->ch7);
    chs.append(ui->ch8);
    chs.append(ui->ch9);
    chs.append(ui->ch10);
    chs.append(ui->ch11);
    chs.append(ui->ch12);
    chs.append(ui->ch13);
    chs.append(ui->ch14);
    chs.append(ui->ch15);
    chs.append(ui->ch16);

    // vu color ==================
    QSettings st(CONFIG_APP_FILE_PATH, QSettings::IniFormat);
    LEDVu *vu = ui->ch1->vuBar();

    QString vBg     = st.value("ChMixVuBgColor", vu->backgroundColor().name()).toString();
    QString vOn1    = st.value("ChMixVuColorOn1", vu->ledColorOn1().name()).toString();
    QString vOn2    = st.value("ChMixVuColorOn2", vu->ledColorOn2().name()).toString();
    QString vOn3    = st.value("ChMixVuColorOn3", vu->ledColorOn3().name()).toString();
    QString vOff1   = st.value("ChMixVuColorOff1", vu->ledColorOff1().name()).toString();
    QString vOff2   = st.value("ChMixVuColorOff2", vu->ledColorOff2().name()).toString();
    QString vOff3   = st.value("ChMixVuColorOff3", vu->ledColorOff3().name()).toString();
    bool vShowPh    = st.value("ChMixVuShowPeakHold", true).toBool();
    int vPhTime     = st.value("ChMixVuPeakHoldMs", 500).toInt();
    // ===========================

    for (int i=0; i<16; i++) {
        chs[i]->setChannelNumber(i);
        connect(chs[i], SIGNAL(mouseHover(int)), ui->cbCh, SLOT(setCurrentIndex(int)));
        connect(chs[i], SIGNAL(sliderValueChanged(int,int)),
                this, SLOT(onChSliderValueChanged(int,int)));
        connect(chs[i], SIGNAL(muteChanged(int,bool)),
                this, SLOT(onChMuteChanged(int,bool)));
        connect(chs[i], SIGNAL(soloChanged(int,bool)),
                this, SLOT(onChSoloChanged(int,bool)));
        connect(chs[i], SIGNAL(mouseRightClicked(int,QPoint)),
                this, SLOT(onChMouseRightClicked(int,QPoint)));

        // set vu Color
        LEDVu *vb = chs[i]->vuBar();
        vb->setBackGroundColor(QColor(vBg));
        vb->setLedColorOn1(QColor(vOn1));
        vb->setLedColorOn2(QColor(vOn2));
        vb->setLedColorOn3(QColor(vOn3));
        vb->setLedColorOff1(QColor(vOff1));
        vb->setLedColorOff2(QColor(vOff2));
        vb->setLedColorOff3(QColor(vOff3));
        vb->setShowPeakHold(vShowPh);
        vb->setPeakHoldMs(vPhTime);
    }

    ui->cbInts->addItems(MidiHelper::GMInstrumentNumberNames());

    connect(ui->cbCh, SIGNAL(currentIndexChanged(int)), this, SLOT(showDeTail(int)));
    connect(ui->cbCh, SIGNAL(currentIndexChanged(int)), this, SLOT(onCbChChanged(int)));
    connect(ui->chbMuteVoice, SIGNAL(toggled(bool)), this, SLOT(onChbMuteVoiceToggled(bool)));
    connect(ui->chbLock, SIGNAL(toggled(bool)), this, SLOT(onChbLockToggled(bool)));
    connect(ui->chbLockAllVolumes, SIGNAL(toggled(bool)), this, SLOT(onChbLockAllVolumesToggled(bool)));

    connect(ui->cbInts, SIGNAL(activated(int)), this, SLOT(onCbIntsActivated(int)));
    connect(ui->dialPan, SIGNAL(valueChanged(int)), this, SLOT(onDialPanValueChanged(int)));
    connect(ui->dialReverb, SIGNAL(valueChanged(int)), this, SLOT(onDialReverbValueChanged(int)));
    connect(ui->dialChorus, SIGNAL(valueChanged(int)), this, SLOT(onDialChorusValueChanged(int)));

    connect(ui->btnSettingVu, SIGNAL(clicked()), this, SLOT(onBtnSettingVuClicked()));
    connect(ui->btnResetVolumes, SIGNAL(clicked()), this, SLOT(onBtnResetVolumesClicked()));

    // แถวล่าง: เอาเส้นกรอบของแต่ละ control ออก ให้ control ลอยบนพื้นของแถบข้อมูล
    // (stylesheet จากเฟรมแม่ไม่ทะลุถึง control ลูกในสไตล์ Fusion จึงต้องใส่ตรงตัว control เอง)
    // ตัวอักษรเป็นสีขาวสว่างเสมอเพื่อให้เห็นชัดบนพื้นแถบข้อมูลทุกธีม
    const auto comboSheet = "border: none; background: transparent; color: rgb(240, 240, 240);"
                            " QComboBox QAbstractItemView { background-color: rgb(45, 45, 45);"
                            " color: rgb(240, 240, 240);"
                            " selection-background-color: rgb(70, 130, 180); selection-color: rgb(255, 255, 255); }";
    ui->cbCh->setStyleSheet(comboSheet);
    ui->cbInts->setStyleSheet(comboSheet);
    // indicator ของ checkbox: กล่องพื้นสว่างเต็มใบขนาด 16px ให้เห็นชัดบนพื้นแถบข้อมูล
    // (กรอบเส้นอย่างเดียวบนพื้นเทาเข้มยังกลืนไปกับพื้น โดยเฉพาะสไตล์ที่ไม่ใช่ Fusion)
    // ห้ามใส่ background/border ที่ตัว QCheckBox เอง: ในสไตล์ Fusion จะทำให้ indicator หายทั้งก้อน
    // (ทดสอบแยกแล้ว: ใส่เฉพาะ color + กฎ ::indicator เท่านั้นกล่องติ๊กจึงแสดงปกติ)
    // stylesheet ของ checkbox ต้องมีเฉพาะกฎ ::indicator เท่านั้น: การใส่ color/background ที่ตัว widget
    // ทำให้พื้นของกล่องติ๊กโปร่งใสจนแทบมองไม่เห็น (พิสูจน์แยกต่างหากแล้ว) สีตัวอักษรใช้พาเลตต์ด้านล่างแทน
    const auto checkSheet = "QCheckBox::indicator { width: 16px; height: 16px;"
                            " border: 1px solid rgb(235, 235, 235); background: rgb(205, 205, 205); }"
                            " QCheckBox::indicator:checked { background: rgb(80, 160, 255); }"
                            " QCheckBox::indicator:hover { border: 1px solid rgb(255, 255, 255); }";
    ui->chbMuteVoice->setStyleSheet(checkSheet);
    ui->chbLock->setStyleSheet(checkSheet);
    ui->chbLockAllVolumes->setStyleSheet(checkSheet);
    // กำกับพาเลตต์ตัวอักษรเป็นสีสว่างด้วย เผื่อบางสไตล์ไม่ใช้สีตัวอักษรจาก stylesheet
    for (QCheckBox *cb : { ui->chbMuteVoice, ui->chbLock, ui->chbLockAllVolumes }) {
        QPalette pal = cb->palette();
        pal.setColor(QPalette::Text, QColor(240, 240, 240));
        pal.setColor(QPalette::WindowText, QColor(240, 240, 240));
        pal.setColor(QPalette::ButtonText, QColor(240, 240, 240));
        cb->setPalette(pal);
    }
    ui->btnSettingVu->setStyleSheet("border: none; background: transparent;");
    ui->btnResetVolumes->setStyleSheet("border: 1px solid rgb(140, 140, 140); border-radius: 3px;"
                                       " background: transparent; color: rgb(240, 240, 240);"
                                       " padding: 2px 4px;");
}

void ChannelMixer::saveVuSettings()
{
    QSettings st(CONFIG_APP_FILE_PATH, QSettings::IniFormat);
    LEDVu *vu = ui->ch1->vuBar();

    st.setValue("ChMixVuBgColor", vu->backgroundColor().name());
    st.setValue("ChMixVuColorOn1", vu->ledColorOn1().name());
    st.setValue("ChMixVuColorOn2", vu->ledColorOn2().name());
    st.setValue("ChMixVuColorOn3", vu->ledColorOn3().name());
    st.setValue("ChMixVuColorOff1", vu->ledColorOff1().name());
    st.setValue("ChMixVuColorOff2", vu->ledColorOff2().name());
    st.setValue("ChMixVuColorOff3", vu->ledColorOff3().name());
    st.setValue("ChMixVuShowPeakHold", vu->isShowPeakHold());
    st.setValue("ChMixVuPeakHoldMs", vu->peakHoldMs());
}

ChannelMixer::~ChannelMixer()
{
    saveVuSettings();

    chs.clear();
    delete ui;
}

void ChannelMixer::setLock(bool lock)
{
    if (this->lock == lock)
        return;

    this->lock = lock;

    disconnect(ui->chbLock, SIGNAL(toggled(bool)), this, SLOT(onChbLockToggled(bool)));
    ui->chbLock->setChecked(lock);
    connect(ui->chbLock, SIGNAL(toggled(bool)), this, SLOT(onChbLockToggled(bool)));
}

void ChannelMixer::setPlayer(MidiPlayer *p)
{
    if (player != nullptr) {
        disconnect(player, SIGNAL(loaded()), this, SLOT(onPlayerLoaded()));
        disconnect(player, SIGNAL(sendedEvent(MidiEvent*)),
                   this, SLOT(onPlayerPlayingEvent(MidiEvent*)));
    }

    player = p;

    connect(player, SIGNAL(loaded()), this, SLOT(onPlayerLoaded()));
    connect(player, SIGNAL(sendedEvent(MidiEvent*)),
            this, SLOT(onPlayerPlayingEvent(MidiEvent*)));

    { // คืนค่า option ที่บันทึกไว้ใน config
        QSettings st(CONFIG_APP_FILE_PATH, QSettings::IniFormat);
        setMuteVoice(st.value("ChMixMuteVoice", false).toBool());
        ui->cbCh->setCurrentIndex(qBound(0, st.value("ChMixChannel", 0).toInt(), ui->cbCh->count() - 1));
        // ล็อกเสียงทั้งหมด: ตั้งแค่ช่องติ๊กไว้ก่อน การล็อกจริงเกิดใน onPlayerLoaded
        // หลังโหลดเพลงกำหนดระดับเริ่มต้นแล้ว (ไม่งั้นจะล็อกค่าเริ่มต้น 127 ของ Channel)
        disconnect(ui->chbLockAllVolumes, SIGNAL(toggled(bool)), this, SLOT(onChbLockAllVolumesToggled(bool)));
        ui->chbLockAllVolumes->setChecked(st.value("ChMixLockAllVolumes", false).toBool());
        connect(ui->chbLockAllVolumes, SIGNAL(toggled(bool)), this, SLOT(onChbLockAllVolumesToggled(bool)));
    }
}

void ChannelMixer::peak(int ch, int value)
{
    chs[ch]->peak(value);
}

bool ChannelMixer::isMuteVoice()
{
    return player->midiChannel()[8].isMute();
}

void ChannelMixer::setMuteVoice(bool mute)
{
    if (player == nullptr)
        return;

    ui->chbMuteVoice->setChecked(mute);
    player->setMute(8, mute);
    chs[8]->setMuteButton(mute);
}

void ChannelMixer::showDeTail(int ch)
{
    disconnect(ui->cbInts, SIGNAL(activated(int)), this, SLOT(onCbIntsActivated(int)));
    disconnect(ui->dialPan, SIGNAL(valueChanged(int)), this, SLOT(onDialPanValueChanged(int)));
    disconnect(ui->dialReverb, SIGNAL(valueChanged(int)), this, SLOT(onDialReverbValueChanged(int)));
    disconnect(ui->dialChorus, SIGNAL(valueChanged(int)), this, SLOT(onDialChorusValueChanged(int)));

    if (ch == 9) {
        ui->cbInts->clear();
        ui->cbInts->addItems(MidiHelper::drumKitNumberNames());
    }
    else {
        ui->cbInts->clear();
        ui->cbInts->addItems(MidiHelper::GMInstrumentNumberNames());
    } 

    int i = player->midiChannel()[ch].instrument();
    int p = player->midiChannel()[ch].pan();
    int r = player->midiChannel()[ch].reverb();
    int c = player->midiChannel()[ch].chorus();

    ui->cbInts->setCurrentIndex(i);
    ui->dialPan->setValue(127-p);
    ui->dialReverb->setValue(r);
    ui->dialChorus->setValue(c);

    setPanToolTip(p);
    ui->dialReverb->setToolTip(tr("เสียงก้อง  %1").arg(r));
    ui->dialChorus->setToolTip(tr("เสียงประสาน  %1").arg(c));

    connect(ui->cbInts, SIGNAL(activated(int)), this, SLOT(onCbIntsActivated(int)));
    connect(ui->dialPan, SIGNAL(valueChanged(int)), this, SLOT(onDialPanValueChanged(int)));
    connect(ui->dialReverb, SIGNAL(valueChanged(int)), this, SLOT(onDialReverbValueChanged(int)));
    connect(ui->dialChorus, SIGNAL(valueChanged(int)), this, SLOT(onDialChorusValueChanged(int)));
}

void ChannelMixer::onPlayerLoaded()
{
    // ช่องที่ล็อคระดับเสียงไว้จะคงค่าเดิมข้ามเพลง (MidiPlayer::load) — สไลเดอร์ต้องแสดงค่านั้น ไม่ใช่ 100 เสมอ
    for (int i = 0; i < chs.size(); i++) {
        chs[i]->setSliderValue(player->midiChannel()[i].volume());
    }
    if (ui->chbLockAllVolumes->isChecked())
        onChbLockAllVolumesToggled(true);
    showDeTail(ui->cbCh->currentIndex());
}

void ChannelMixer::onPlayerPlayingEvent(MidiEvent *e)
{
    switch (e->eventType()) {
    case MidiEventType::NoteOn:
        // Every note is queued to the GUI thread; skip the meter update while
        // the mixer is hidden so playback hunts no GUI work per note.
        if (isVisible())
            chs[e->channel()]->peak(e->data2());
        break;
    case MidiEventType::Controller:
        if (e->data1() == 7) {
            chs[e->channel()]->setSliderValue(e->data2());
        }
        if (e->channel() == ui->cbCh->currentIndex()) {
            switch (e->data1()) {
            case 10:
            case 91:
            case 93:
                showDeTail(ui->cbCh->currentIndex());
                break;
            default:
                break;
            }
        }
        break;
    case MidiEventType::ProgramChange:
        if (e->channel() == ui->cbCh->currentIndex())
            showDeTail(ui->cbCh->currentIndex());
        break;
    default:
        break;
    }
}

void ChannelMixer::leaveEvent(QEvent *)
{
    if (ui->cbCh->isPopupVisible() || ui->cbInts->isPopupVisible())
        return;

    emit mouseLeaved();
}

void ChannelMixer::onChSliderValueChanged(int ch, int v)
{
    if (player == nullptr)
        return;

    player->setVolume(ch, v);
}

void ChannelMixer::onChMuteChanged(int ch, bool m)
{
    if (player == nullptr)
        return;

    player->setMute(ch, m);

    if (ch == 8) {
        disconnect(ui->chbMuteVoice, SIGNAL(toggled(bool)), this, SLOT(onChbMuteVoiceToggled(bool)));
        ui->chbMuteVoice->setChecked(m);
        connect(ui->chbMuteVoice, SIGNAL(toggled(bool)), this, SLOT(onChbMuteVoiceToggled(bool)));
    }
}

void ChannelMixer::onChSoloChanged(int ch, bool s)
{
    if (player == nullptr)
        return;

    player->setSolo(ch, s);
}

void ChannelMixer::onChMouseRightClicked(int ch, const QPoint &)
{
    bool tempLock = lock;
    lock = true;

    QAction act(tr("ล็อคระดับเสียง"), this);
    act.setCheckable(true);
    act.setChecked(player->midiChannel()[ch].isLockVol());

    connect(&act, &QAction::triggered, [this, ch](bool checked){
        player->setLockVolume(ch, checked);
    });

    QMenu menu(this);
    menu.addAction(&act);
    menu.exec(QCursor::pos());

    lock = tempLock;
}

void ChannelMixer::onCbIntsActivated(int index)
{
    if (player == nullptr)
        return;

    player->setInstrument(ui->cbCh->currentIndex(), index);
}

void ChannelMixer::onDialPanValueChanged(int value)
{
    if (player == nullptr)
        return;

    player->setPan(ui->cbCh->currentIndex(), 127-value);
    setPanToolTip(player->midiChannel()[ui->cbCh->currentIndex()].pan());
    QToolTip::showText(QCursor::pos(), ui->dialPan->toolTip());
}

void ChannelMixer::onDialReverbValueChanged(int value)
{
    if (player == nullptr)
        return;

    player->setReverb(ui->cbCh->currentIndex(), value);
    ui->dialReverb->setToolTip(tr("เสียงก้อง  %1").arg(value));
    QToolTip::showText(QCursor::pos(), ui->dialReverb->toolTip());
}

void ChannelMixer::onDialChorusValueChanged(int value)
{
    if (player == nullptr)
        return;

    player->setChorus(ui->cbCh->currentIndex(), value);
    ui->dialChorus->setToolTip(tr("เสียงประสาน  %1").arg(value));
    QToolTip::showText(QCursor::pos(), ui->dialChorus->toolTip());
}

void ChannelMixer::setPanToolTip(int value)
{
    if (value > 64) { // left
        int v = value - 64;
        ui->dialPan->setToolTip(tr("ซ้าย  %1%").arg(100 * v / 63));
    }
    else if (value < 64) {
        int v = 63 - value;
        ui->dialPan->setToolTip(tr("ขวา  %1%").arg(100 * v / 63));
    }
    else {
        ui->dialPan->setToolTip(tr("กึ่งกลาง"));
    }
}

void ChannelMixer::onChbMuteVoiceToggled(bool checked)
{
    QSettings st(CONFIG_APP_FILE_PATH, QSettings::IniFormat);
    st.setValue("ChMixMuteVoice", checked);
    setMuteVoice(checked);
}

void ChannelMixer::onCbChChanged(int index)
{
    QSettings st(CONFIG_APP_FILE_PATH, QSettings::IniFormat);
    st.setValue("ChMixChannel", index);
}

void ChannelMixer::onChbLockToggled(bool checked)
{
    this->lock = checked;
    emit lockChanged(checked);
}

void ChannelMixer::onBtnSettingVuClicked()
{
    QList<LEDVu*> vus;
    for (ChMx *cm : chs)
        vus.append(cm->vuBar());

    SettingVuDialog dlg(this, vus);
    dlg.setWindowTitle(tr("ตั้งค่า LED Meter (ช่องสัญญาณมิกเซอร์)"));
    dlg.setModal(true);
    dlg.adjustSize();
    dlg.setFixedSize(dlg.size());
    dlg.exec();

    saveVuSettings();
}

void ChannelMixer::onBtnResetVolumesClicked()
{
    for (int i = 0; i < chs.size(); i++) {
        chs[i]->setSliderValue(100);
        if (player != nullptr)
            player->setVolume(i, 100);
    }
}

void ChannelMixer::onChbLockAllVolumesToggled(bool checked)
{
    QSettings st(CONFIG_APP_FILE_PATH, QSettings::IniFormat);
    st.setValue("ChMixLockAllVolumes", checked);

    if (player == nullptr)
        return;

    for (int i = 0; i < 16; i++)
        player->setLockVolume(i, checked);
}

void ChannelMixer::retranslate()
{
    ui->retranslateUi(this);
}
