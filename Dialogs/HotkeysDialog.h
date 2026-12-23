#ifndef HOTKEYSDIALOG_H
#define HOTKEYSDIALOG_H

#include <QDialog>

namespace Ui {
class HotkeysDialog;
}

class HotkeysDialog : public QDialog
{
    Q_OBJECT

public:
    explicit HotkeysDialog(QWidget *parent = 0);
    ~HotkeysDialog();

private slots:
    void on_btnClose_clicked();

private:
    Ui::HotkeysDialog *ui;
};

#endif // HOTKEYSDIALOG_H
