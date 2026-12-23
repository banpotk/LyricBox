#include "FXDialogs/PluginFXDialog.h"


#include "BASSFX/PluginFX.h"
#include "Midi/PluginEffect.h"

#include <QVBoxLayout>
#include <QGridLayout>
#include <QScrollArea>
#include <QWidget>
#include <QLabel>
#include <QSlider>
#include <QCheckBox>
#include <cmath>

PluginFXDialog::PluginFXDialog(QWidget *parent, PluginFX *fx)
    : QDialog(parent), mFx(fx), mEffect(fx ? fx->pluginEffect() : nullptr)
{
    setWindowTitle(mEffect ? mEffect->pluginName() : QStringLiteral("Plugin"));
    buildParamUi(true);
}

PluginFXDialog::PluginFXDialog(QWidget *parent, PluginEffect *effect, const QString &title)
    : QDialog(parent), mFx(nullptr), mEffect(effect)
{
    setWindowTitle(title.isEmpty() ? (mEffect ? mEffect->pluginName()
                                              : QStringLiteral("Instrument")) : title);
    buildParamUi(false);
}

void PluginFXDialog::buildParamUi(bool withBypass)
{
    PluginEffect *pe = mEffect;

    QVBoxLayout *root = new QVBoxLayout(this);

    if (withBypass && mFx) {
        QCheckBox *bypass = new QCheckBox(tr("Bypass"), this);
        bypass->setChecked(!mFx->isOn());
        connect(bypass, SIGNAL(toggled(bool)), this, SLOT(onBypass(bool)));
        root->addWidget(bypass);
    }

    QScrollArea *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    QWidget *body = new QWidget(scroll);
    QGridLayout *grid = new QGridLayout(body);

    const std::vector<PluginEffect::Param> &params = pe ? pe->params()
                                                        : std::vector<PluginEffect::Param>();
    int r = 0;
    for (int i = 0; i < (int)params.size(); i++) {
        const PluginEffect::Param &p = params[i];
        grid->addWidget(new QLabel(p.name, body), r, 0);

        Row row; row.paramIndex = i; row.slider = nullptr; row.value = nullptr; row.check = nullptr;

        if (p.isToggle) {
            QCheckBox *cb = new QCheckBox(body);
            cb->setChecked(p.value >= 0.5f);
            cb->setProperty("row", mRows.size());
            connect(cb, SIGNAL(toggled(bool)), this, SLOT(onToggled(bool)));
            grid->addWidget(cb, r, 1);
            row.check = cb;
        } else {
            QSlider *s = new QSlider(Qt::Horizontal, body);
            s->setMinimum(0);
            s->setMaximum(SLIDER_STEPS);
            s->setProperty("row", mRows.size());
            QLabel *val = new QLabel(body);
            val->setMinimumWidth(70);
            row.slider = s; row.value = val;
            mRows.append(row);
            s->setValue(valueToSlider(mRows.size() - 1, p.value));
            val->setText(QString::number(p.value, 'g', 4));
            connect(s, SIGNAL(valueChanged(int)), this, SLOT(onSliderChanged(int)));
            grid->addWidget(s, r, 1);
            grid->addWidget(val, r, 2);
            r++;
            continue;
        }
        mRows.append(row);
        r++;
    }

    body->setLayout(grid);
    scroll->setWidget(body);
    root->addWidget(scroll);
    resize(420, 480);
}

float PluginFXDialog::sliderToValue(int rowIdx, int s) const
{
    const PluginEffect::Param &p = mEffect->params()[mRows[rowIdx].paramIndex];
    float v = p.min + (p.max - p.min) * (float(s) / SLIDER_STEPS);
    if (p.isInteger) v = std::round(v);
    return v;
}

int PluginFXDialog::valueToSlider(int rowIdx, float v) const
{
    const PluginEffect::Param &p = mEffect->params()[mRows[rowIdx].paramIndex];
    if (p.max <= p.min) return 0;
    int s = int(std::round((v - p.min) / (p.max - p.min) * SLIDER_STEPS));
    return qBound(0, s, SLIDER_STEPS);
}

void PluginFXDialog::onSliderChanged(int sliderValue)
{
    QObject *snd = sender();
    const int rowIdx = snd->property("row").toInt();
    if (rowIdx < 0 || rowIdx >= mRows.size())
        return;
    const Row &row = mRows[rowIdx];
    float v = sliderToValue(rowIdx, sliderValue);
    mEffect->setParam(row.paramIndex, v);
    if (row.value)
        row.value->setText(QString::number(v, 'g', 4));
}

void PluginFXDialog::onToggled(bool on)
{
    QObject *snd = sender();
    const int rowIdx = snd->property("row").toInt();
    if (rowIdx < 0 || rowIdx >= mRows.size())
        return;
    mEffect->setParam(mRows[rowIdx].paramIndex, on ? 1.0f : 0.0f);
}

void PluginFXDialog::onBypass(bool bypass)
{
    if (mFx)
        mFx->setBypass(bypass);
}

