#ifndef PLUGINFXDIALOG_H
#define PLUGINFXDIALOG_H


// Generic parameter editor for a hosted LADSPA/LV2 effect. Builds one control
// per PluginEffect::Param (checkbox for toggles, slider otherwise) at runtime,
// so any plugin gets a usable UI without per-plugin code or suil.

#include <QDialog>
#include <QVector>

class PluginFX;
class PluginEffect;
class QSlider;
class QLabel;
class QCheckBox;

class PluginFXDialog : public QDialog
{
    Q_OBJECT
public:
    // Insert-effect editor (has a Bypass toggle bound to the FX).
    explicit PluginFXDialog(QWidget *parent, PluginFX *fx);
    // Bare-effect editor (e.g. an LV2 instrument): params only, no Bypass.
    PluginFXDialog(QWidget *parent, PluginEffect *effect, const QString &title);

private slots:
    void onSliderChanged(int sliderValue);
    void onToggled(bool on);
    void onBypass(bool bypass);

private:
    struct Row { int paramIndex; QSlider *slider; QLabel *value; QCheckBox *check; };
    void buildParamUi(bool withBypass);
    float sliderToValue(int i, int s) const;
    int   valueToSlider(int i, float v) const;

    PluginFX     *mFx = nullptr;      // set for insert effects (Bypass target)
    PluginEffect *mEffect = nullptr;  // the param source (always set)
    QVector<Row> mRows;
    static const int SLIDER_STEPS = 1000;
};

#endif // PLUGINFXDIALOG_H
