#include "AdvancedFluidSynthDialog.h"
#include "ui_AdvancedFluidSynthDialog.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QHeaderView>
#include <QItemDelegate>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QPushButton>
#include <QSet>
#include <QRadioButton>
#include <QTableWidget>
#include <QTableWidgetItem>

#include <fluidsynth.h>
#include <cstring>
#include <thread>

// Keys the engine hardcodes itself (see FluidSynthEngine::open/createDriver);
// letting the user override them through the table would break the bucketed
// render (channels/groups) or the custom callback driver, so they are shown
// for information but kept read-only even in Custom mode.
static bool isLockedKey(const QString &name)
{
    static const char *locked[] = {
        "synth.sample-rate", "synth.midi-channels", "synth.audio-channels",
        "synth.audio-groups", "synth.reverb.active", "synth.chorus.active",
        "audio.driver", "audio.period-size", "audio.periods",
        "audio.pulseaudio.device", nullptr
    };
    for (int i = 0; locked[i]; i++)
        if (name == locked[i])
            return true;
    return false;
}

struct RowCtx {
    AdvancedFluidSynthDialog *dlg;
    fluid_settings_t *settings;
    int row;
};

// Editor kinds for the Current column, mirroring how QSynth's setup dialog
// constrains values (see its src/qsynthSetupForm.cpp):
//   StrOptions - string setting with a fixed option list -> QComboBox
//   Bool       - FLUID_HINT_TOGGLED int (0/1)            -> QComboBox เปิด/ปิด (0/1)
//   IntRange   - plain int with a declared [min,max]     -> QSpinBox
//   NumRange   - float with a declared [min,max]         -> QDoubleSpinBox
//   Text       - free-form string                        -> line edit
enum class EditKind { Text, StrOptions, Bool, Int, Num };

struct RowMeta {
    EditKind kind = EditKind::Text;
    QStringList options;       // StrOptions only
    int intMin = 0, intMax = 0;
    double numMin = 0, numMax = 0;
};

// Qt item delegate: constrained editors keep users from typing invalid
// values (the main mistake the free text editor allowed).
class SettingsItemDelegate : public QItemDelegate
{
public:
    explicit SettingsItemDelegate(QObject *parent) : QItemDelegate(parent) {}

    QWidget *createEditor(QWidget *parent, const QStyleOptionViewItem &option,
                          const QModelIndex &index) const override
    {
        const RowMeta *meta = metaFor(index);
        if (!meta)
            return QItemDelegate::createEditor(parent, option, index);
        switch (meta->kind) {
        case EditKind::StrOptions: {
            auto *cb = new QComboBox(parent);
            cb->addItems(meta->options);
            return cb;
        }
        case EditKind::Bool: {
            auto *cb = new QComboBox(parent);
            cb->addItem("0");
            cb->addItem("1");
            return cb;
        }
        case EditKind::Int: {
            auto *sb = new QSpinBox(parent);
            sb->setRange(meta->intMin, meta->intMax);
            return sb;
        }
        case EditKind::Num: {
            auto *sb = new QDoubleSpinBox(parent);
            sb->setRange(meta->numMin, meta->numMax);
            sb->setDecimals(4);
            return sb;
        }
        default:
            return QItemDelegate::createEditor(parent, option, index);
        }
    }

    void setEditorData(QWidget *editor, const QModelIndex &index) const override
    {
        const RowMeta *meta = metaFor(index);
        const QString text = index.model()->data(index).toString();
        if (!meta) {
            QItemDelegate::setEditorData(editor, index);
            return;
        }
        if (auto *cb = qobject_cast<QComboBox *>(editor)) {
            const int i = cb->findText(text);
            cb->setCurrentIndex(i >= 0 ? i : 0);
        } else if (auto *sb = qobject_cast<QSpinBox *>(editor)) {
            sb->setValue(text.toInt());
        } else if (auto *db = qobject_cast<QDoubleSpinBox *>(editor)) {
            db->setValue(text.toDouble());
        } else {
            QItemDelegate::setEditorData(editor, index);
        }
    }

    void setModelData(QWidget *editor, QAbstractItemModel *model,
                      const QModelIndex &index) const override
    {
        if (auto *cb = qobject_cast<QComboBox *>(editor)) {
            model->setData(index, cb->currentText());
        } else if (auto *sb = qobject_cast<QSpinBox *>(editor)) {
            model->setData(index, QString::number(sb->value()));
        } else if (auto *db = qobject_cast<QDoubleSpinBox *>(editor)) {
            model->setData(index, QString::number(db->value(), 'g', 6));
        } else {
            QItemDelegate::setModelData(editor, model, index);
        }
    }

private:
    static const RowMeta *metaFor(const QModelIndex &index)
    {
        // The RowMeta is stashed on the key cell's UserRole+2 during buildTable().
        const QModelIndex keyIndex = index.sibling(index.row(), 1);
        const QVariant v = keyIndex.data(Qt::UserRole + 2);
        return v.isValid() ? static_cast<const RowMeta *>(v.value<void *>()) : nullptr;
    }
};

// Column indices in the settings table.
enum {
    COL_NAME = 0,   // readable Thai label
    COL_KEY = 1,    // raw FluidSynth key, e.g. synth.polyphony
    COL_TYPE = 2,   // int / num / str / bool
    COL_CURRENT = 3,
    COL_DEFAULT = 4,
    COL_MIN = 5
};

// Plain-language Thai names for the keys users actually care about.
// Anything not listed falls back to the key's last component (e.g. "period-size").
static QString friendlyName(const QString &key)
{
    static const QMap<QString, QString> names = {
        {"synth.gain",                 "ระดับเสียงรวม (Gain)"},
        {"synth.polyphony",            "จำนวนเสียงสูงสุดพร้อมกัน (Polyphony)"},
        {"synth.cpu-cores",            "จำนวนเธรดเรนเดอร์ (CPU-cores)"},
        {"synth.sample-rate",          "อัตราตัวอย่างเสียง (Sample rate)"},
        {"synth.midi-channels",        "จำนวนช่อง MIDI"},
        {"synth.audio-channels",       "จำนวนช่องเสียงสังเคราะห์"},
        {"synth.audio-groups",         "จำนวนกลุ่มเสียง"},
        {"synth.effects-channels",     "ช่องเอฟเฟกต์เสียง"},
        {"synth.effects-groups",       "กลุ่มเอฟเฟกต์เสียง"},
        {"synth.reverb.active",        "เปิดใช้รีเวิร์บในตัว"},
        {"synth.reverb.engine",        "เครื่องยนต์รีเวิร์บ"},
        {"synth.reverb.room-size",     "ขนาดห้องรีเวิร์บ"},
        {"synth.reverb.damp",          "การดูดซับรีเวิร์บ"},
        {"synth.reverb.width",         "ความกว้างรีเวิร์บ"},
        {"synth.reverb.level",         "ระดับรีเวิร์บ"},
        {"synth.chorus.active",        "เปิดใช้คอรัสในตัว"},
        {"synth.chorus.nr",            "จำนวนสายคอรัส"},
        {"synth.chorus.level",         "ระดับคอรัส"},
        {"synth.chorus.speed",         "ความเร็วคอรัส"},
        {"synth.chorus.depth",         "ความลึกคอรัส"},
        {"synth.threadsafe-api",       "Thread-safe API"},
        {"audio.pipewire.media-category", "หมวด PipeWire"},
        {"audio.pipewire.media-role",     "บทบาท PipeWire"},
        {"audio.pipewire.media-type",     "ประเภท PipeWire"},
        {"synth.verbose",              "โหมดละเอียด (Verbose)"},
        {"synth.device-id",            "รหัสอุปกรณ์เสียง"},
        {"synth.min-note-length",      "ความยาวโน้ตต่ำสุด"},
        {"synth.default-soundfont",    "ซาวด์ฟอนต์เริ่มต้น"},
        {"synth.dynamic-sample-loading", "โหลดตัวอย่างแบบไดนามิก"},
        {"audio.driver",               "ไดรเวอร์เสียง"},
        {"audio.period-size",          "ขนาดช่วงบัฟเฟอร์ (Period size)"},
        {"audio.periods",              "จำนวนช่วงบัฟเฟอร์ (Periods)"},
        {"audio.sample-format",        "รูปแบบตัวอย่างเสียง"},
        {"audio.file.name",            "ชื่อไฟล์เสียง"},
        {"audio.file.format",          "รูปแบบไฟล์เสียง"},
        {"audio.input-channels",       "ช่องเสียงขาเข้า"},
        {"audio.output-channels",      "ช่องเสียงขาออก"},
        {"audio.alsa.device",          "อุปกรณ์ ALSA"},
        {"audio.oss.device",           "อุปกรณ์ OSS"},
        {"audio.jack.id",              "ชื่อไคลเอนต์ JACK"},
        {"audio.jack.auto-connect",    "เชื่อมต่อ JACK อัตโนมัติ"},
        {"audio.pulseaudio.device",    "อุปกรณ์ PulseAudio"},
        {"audio.pulseaudio.server",    "เซิร์ฟเวอร์ PulseAudio"},
        {"audio.pipewire.id",          "ชื่อโหนด PipeWire"},
        {"midi.driver",                "ไดรเวอร์ MIDI"},
        {"midi.alsa.device",           "อุปกรณ์ MIDI (ALSA)"},
        {"player.timing-source",       "แหล่งจับเวลาการเล่น"},
    };
    const auto it = names.find(key);
    if (it != names.end())
        return QCoreApplication::translate("AdvancedFluidSynthDialog", it.value().toUtf8().constData());
    const int dot = key.lastIndexOf('.');
    return dot >= 0 ? key.mid(dot + 1) : key;
}

static void addRow(void *data, const char *name, int type)
{
    RowCtx *ctx = static_cast<RowCtx *>(data);
    QTableWidget *table = ctx->dlg->findChild<QTableWidget *>("tableSettings");
    const int r = ctx->row++;

    table->setRowCount(r + 1);
    auto setCell = [&](int col, const QString &text, bool editable) {
        auto *it = new QTableWidgetItem(text);
        it->setFlags(editable ? Qt::ItemIsSelectable | Qt::ItemIsEditable | Qt::ItemIsEnabled
                              : Qt::ItemIsSelectable | Qt::ItemIsEnabled);
        table->setItem(r, col, it);
    };

    const bool editable = !isLockedKey(QString::fromLatin1(name));

    setCell(COL_NAME, friendlyName(QString::fromLatin1(name)), false);
    setCell(COL_KEY, QString::fromLatin1(name), false);

    QString typeStr, current, deflt, minStr;
    RowMeta *meta = new RowMeta();
    switch (type) {
    case FLUID_INT_TYPE: {
        int v = 0, d = 0, mn = 0, mx = 0, hints = 0;
        fluid_settings_getint(ctx->settings, name, &v);
        fluid_settings_getint_default(ctx->settings, name, &d);
        fluid_settings_getint_range(ctx->settings, name, &mn, &mx);
        fluid_settings_get_hints(ctx->settings, name, &hints);
        const bool toggled = (hints & FLUID_HINT_TOGGLED) != 0;
        typeStr = toggled ? "bool" : "int";
        current = QString::number(v);
        deflt = QString::number(d);
        minStr = QString::number(mn);
        if (toggled) {
            meta->kind = EditKind::Bool;
        } else {
            meta->kind = EditKind::Int;
            meta->intMin = mn;
            meta->intMax = mx;
        }
        break;
    }
    case FLUID_NUM_TYPE: {
        double v = 0, d = 0, mn = 0, mx = 0;
        fluid_settings_getnum(ctx->settings, name, &v);
        fluid_settings_getnum_default(ctx->settings, name, &d);
        fluid_settings_getnum_range(ctx->settings, name, &mn, &mx);
        typeStr = "num";
        current = QString::number(v, 'g', 6);
        deflt = QString::number(d, 'g', 6);
        minStr = QString::number(mn, 'g', 6);
        meta->kind = EditKind::Num;
        meta->numMin = mn;
        meta->numMax = mx;
        break;
    }
    case FLUID_STR_TYPE: {
        char buf[1024] = {0};
        fluid_settings_copystr(ctx->settings, name, buf, sizeof(buf) - 1);
        // ค่า default: settings ที่เพิ่งสร้างใหม่ยังไม่มีการปรับแต่งใด ๆ ค่าปัจจุบันจึงเป็นค่า default
        typeStr = "str";
        current = QString::fromUtf8(buf);
        deflt = current;
        // Fixed option list (synth.reverb.engine, ...) -> combo.
        // Free-form strings (device names, file paths) stay text editors.
        if (fluid_settings_option_count(ctx->settings, name) > 0) {
            meta->kind = EditKind::StrOptions;
            struct OptCtx { QStringList *list; };
            OptCtx oc{&meta->options};
            fluid_settings_foreach_option(ctx->settings, name, &oc,
                [](void *data, const char *, const char *option) {
                    static_cast<OptCtx *>(data)->list->append(QString::fromUtf8(option));
                });
        }
        break;
    }
    default:
        typeStr = "?";
        break;
    }

    setCell(COL_TYPE, typeStr, false);
    setCell(COL_CURRENT, current, editable);
    setCell(COL_DEFAULT, deflt, false);
    setCell(COL_MIN, minStr, false);

    // Remember row lock state for updateEditability(); the raw key lives on the key cell.
    table->item(r, COL_CURRENT)->setData(Qt::UserRole, editable);
    table->item(r, COL_KEY)->setData(Qt::UserRole, QString::fromLatin1(name));
    table->item(r, COL_KEY)->setData(Qt::UserRole + 2, QVariant::fromValue(static_cast<void *>(meta)));
}

AdvancedFluidSynthDialog::AdvancedFluidSynthDialog(QWidget *parent)
    : QDialog(parent), ui(new Ui::AdvancedFluidSynthDialog)
{
    ui->setupUi(this);
    setWindowModality(Qt::WindowModal);
    resize(780, 520);
    // NOTE: do NOT set WA_DeleteOnClose here — the dialog is stack-allocated
    // by the caller (SettingsDialog), so auto-delete on close destroyed it
    // while its exec() loop was still on the stack (dialog reappearing /
    // needing a second close). Default (no auto-delete) is correct.

    ui->tableSettings->horizontalHeader()->setStretchLastSection(false);
    // Fixed, readable widths: ResizeToContents re-measures Thai labels and
    // truncated the key column in the packaged theme.
    ui->tableSettings->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    ui->tableSettings->setColumnWidth(COL_NAME, 230);
    ui->tableSettings->setColumnWidth(COL_KEY, 185);
    ui->tableSettings->setColumnWidth(COL_TYPE, 55);
    ui->tableSettings->setColumnWidth(COL_DEFAULT, 110);
    ui->tableSettings->setColumnWidth(COL_MIN, 70);
    ui->tableSettings->setSelectionBehavior(QAbstractItemView::SelectRows);
    ui->tableSettings->setAlternatingRowColors(true);
    ui->tableSettings->verticalHeader()->setVisible(false);
    ui->tableSettings->setItemDelegate(new SettingsItemDelegate(this));
    // Standard buttons of QDialog close reliably even with an editor open;
    // our custom OK/Cancel buttons are wired to the same slots.
    ui->buttonBox->button(QDialogButtonBox::Ok)->setDefault(true);

    buildTable();
    updateEditability();

    connect(ui->rbPerformance, &QRadioButton::toggled, this, &AdvancedFluidSynthDialog::onProfileToggled);
    connect(ui->rbQuality, &QRadioButton::toggled, this, &AdvancedFluidSynthDialog::onProfileToggled);
    connect(ui->rbCustom, &QRadioButton::toggled, this, &AdvancedFluidSynthDialog::onProfileToggled);
    connect(ui->buttonBox, &QDialogButtonBox::accepted, this, &AdvancedFluidSynthDialog::accept);
    connect(ui->buttonBox, &QDialogButtonBox::rejected, this, &AdvancedFluidSynthDialog::reject);
}

AdvancedFluidSynthDialog::~AdvancedFluidSynthDialog()
{
    // Free the per-row editor metadata stashed on the key cells.
    const QTableWidget *table = ui->tableSettings;
    for (int r = 0; r < table->rowCount(); r++) {
        const QVariant v = table->item(r, COL_KEY)->data(Qt::UserRole + 2);
        if (v.isValid())
            delete static_cast<RowMeta *>(v.value<void *>());
    }
    delete ui;
}

void AdvancedFluidSynthDialog::buildTable()
{
    fluid_settings_t *settings = new_fluid_settings();
    if (!settings)
        return;
    RowCtx ctx{this, settings, 0};
    fluid_settings_foreach(settings, &ctx, &addRow);
    delete_fluid_settings(settings);
}

void AdvancedFluidSynthDialog::setProfile(FluidSynthEngine::EngineProfile profile)
{
    switch (profile) {
    case FluidSynthEngine::EngineProfile::Performance: ui->rbPerformance->setChecked(true); break;
    case FluidSynthEngine::EngineProfile::Quality:     ui->rbQuality->setChecked(true); break;
    case FluidSynthEngine::EngineProfile::Custom:      ui->rbCustom->setChecked(true); break;
    }
    refreshCurrentValues();
    updateEditability();
}

FluidSynthEngine::EngineProfile AdvancedFluidSynthDialog::profile() const
{
    if (ui->rbPerformance->isChecked())
        return FluidSynthEngine::EngineProfile::Performance;
    if (ui->rbCustom->isChecked())
        return FluidSynthEngine::EngineProfile::Custom;
    return FluidSynthEngine::EngineProfile::Quality;
}

void AdvancedFluidSynthDialog::setValues(const QMap<QString, QString> &values)
{
    mInitialValues = values;
    QTableWidget *table = ui->tableSettings;
    for (int r = 0; r < table->rowCount(); r++) {
        const QString name = table->item(r, COL_KEY)->data(Qt::UserRole).toString();
        if (values.contains(name))
            table->item(r, COL_CURRENT)->setText(values[name]);
    }
}

QMap<QString, QString> AdvancedFluidSynthDialog::values() const
{
    QMap<QString, QString> out;
    const QTableWidget *table = ui->tableSettings;
    for (int r = 0; r < table->rowCount(); r++) {
        const QString name = table->item(r, COL_KEY)->data(Qt::UserRole).toString();
        const QString text = table->item(r, COL_CURRENT)->text();
        if (!table->item(r, COL_CURRENT)->data(Qt::UserRole).toBool())
            continue; // locked key
        if (text == table->item(r, COL_DEFAULT)->text())
            continue; // back at default: nothing to save
        if (mInitialValues.value(name) == text && mInitialValues.contains(name))
            continue; // unchanged
        out[name] = text;
    }
    return out;
}

void AdvancedFluidSynthDialog::updateEditability()
{
    const bool custom = ui->rbCustom->isChecked();
    QTableWidget *table = ui->tableSettings;
    for (int r = 0; r < table->rowCount(); r++) {
        QTableWidgetItem *cell = table->item(r, COL_CURRENT);
        if (!cell)
            continue;
        const bool editable = custom && cell->data(Qt::UserRole).toBool();
        cell->setFlags(editable ? (cell->flags() | Qt::ItemIsEditable)
                                : (cell->flags() & ~Qt::ItemIsEditable));
    }
}

QString AdvancedFluidSynthDialog::cellText(int row, int col) const
{
    const QTableWidgetItem *it = ui->tableSettings->item(row, col);
    return it ? it->text() : QString();
}

void AdvancedFluidSynthDialog::onProfileToggled(bool /*checked*/)
{
    refreshCurrentValues();
    updateEditability();
}

// Physical-core count, mirroring FluidSynthEngine::open()'s Performance rule.
static int physicalCores()
{
    QSet<QString> seen;
    const QDir sys("/sys/devices/system/cpu");
    const int logical = qMax(1, static_cast<int>(std::thread::hardware_concurrency()));
    for (const QString &cpu : sys.entryList(QStringList{"cpu[0-9]*"}, QDir::Dirs)) {
        auto readAll = [&](const char *name) {
            QFile f(sys.filePath(cpu + "/topology/" + name));
            return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed() : QString();
        };
        const QString core = readAll("core_id");
        if (!core.isEmpty())
            seen.insert(readAll("physical_package_id") + ":" + core);
    }
    return seen.isEmpty() ? logical : seen.size();
}

// Rewrite the Current column from the selected profile, mirroring what
// FluidSynthEngine::open() actually applies (see its comments):
//   Performance: cubic->linear is an API call (no table key), so the visible
//                levers are polyphony 256 and cpu-cores = physical cores.
//   Quality:     library defaults (polyphony 256, cpu-cores 1).
//   Custom:      saved values (mInitialValues), else defaults.
void AdvancedFluidSynthDialog::refreshCurrentValues()
{
    const auto prof = profile();
    QTableWidget *table = ui->tableSettings;
    for (int r = 0; r < table->rowCount(); r++) {
        QTableWidgetItem *cur = table->item(r, COL_CURRENT);
        QTableWidgetItem *def = table->item(r, COL_DEFAULT);
        QTableWidgetItem *keyItem = table->item(r, COL_KEY);
        if (!cur || !def || !keyItem)
            continue;
        const QString key = keyItem->data(Qt::UserRole).toString();
        QString text = def->text(); // library default

        if (prof == FluidSynthEngine::EngineProfile::Custom) {
            if (mInitialValues.contains(key))
                text = mInitialValues[key];
        } else if (prof == FluidSynthEngine::EngineProfile::Performance) {
            if (key == "synth.polyphony")
                text = "256";
            else if (key == "synth.cpu-cores")
                text = QString::number(qBound(1, physicalCores(), 8));
        }
        cur->setText(text);
    }
}

// Commit the open cell editor first: with currentIndexChanged-driven
// editors (combo/spin), clicking OK/Cancel while editing used to close
// the editor instead of the dialog (the "needs two clicks" symptom).
void AdvancedFluidSynthDialog::accept()
{
    if (mClosing)
        return;
    mClosing = true;
    if (auto *editor = ui->tableSettings->focusWidget())
        editor->clearFocus();
    if (QTableWidgetItem *cur = ui->tableSettings->currentItem())
        ui->tableSettings->closePersistentEditor(cur);
    QDialog::accept();
}

void AdvancedFluidSynthDialog::reject()
{
    if (mClosing)
        return;
    mClosing = true;
    if (auto *editor = ui->tableSettings->focusWidget())
        editor->clearFocus();
    if (QTableWidgetItem *cur = ui->tableSettings->currentItem())
        ui->tableSettings->closePersistentEditor(cur);
    QDialog::reject();
}


