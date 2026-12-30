#ifndef ADVANCEDFLUIDSYNTHDIALOG_H
#define ADVANCEDFLUIDSYNTHDIALOG_H

#include <QDialog>
#include <QMap>
#include <QString>

#include "Midi/FluidSynthEngine.h"

namespace Ui {
class AdvancedFluidSynthDialog;
}

// Advanced FluidSynth settings dialog, modelled on the QSynth setup
// "Settings" tab (https://github.com/rncbc/qsynth): a table of every
// FluidSynth setting (name/type/realtime/current/default/min) enumerated
// from a fresh fluid_settings object. An engine-profile radio row
// (Performance / Quality / Custom) replaces QSynth's Engine Name field;
// the table is editable only in Custom. Values persist to FluidSynth.conf.
class AdvancedFluidSynthDialog : public QDialog
{
    Q_OBJECT

public:
    explicit AdvancedFluidSynthDialog(QWidget *parent = nullptr);
    ~AdvancedFluidSynthDialog();

    void setProfile(FluidSynthEngine::EngineProfile profile);
    FluidSynthEngine::EngineProfile profile() const;
    void setValues(const QMap<QString, QString> &values);
    QMap<QString, QString> values() const;   // only user-edited cells

    // Commit any open cell editor before closing. Without this, the first
    // click on OK/Cancel (or the window close button) while a table editor
    // is open is consumed by the editor's focus-out/commit, and the dialog
    // appears to need a second click to close.
    void accept() override;
    void reject() override;

private slots:
    void onProfileToggled(bool checked);

private:
    void buildTable();
    void updateEditability();
    void refreshCurrentValues(); // rewrite Current column from the selected profile
    QString cellText(int row, int col) const;

    Ui::AdvancedFluidSynthDialog *ui;
    QMap<QString, QString> mInitialValues;
    bool mClosing = false; // guards accept()/reject() against re-entry
};

#endif // ADVANCEDFLUIDSYNTHDIALOG_H
