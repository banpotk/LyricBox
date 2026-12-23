#ifndef SONGDETAIL_H
#define SONGDETAIL_H

#include <QWidget>
#include <QFont>
#include <QLabel>

#include "Song.h"

namespace Ui {
class SongDetail;
}

class SongDetail : public QWidget
{
    Q_OBJECT

public:
    explicit SongDetail(QWidget *parent = 0);
    ~SongDetail();

    // Follow the configured lyrics font (family/style); the size set in the
    // constructor is kept.
    void setTextFont(const QFont &f);

public slots:
    void setDetail(Song *song);

private:
    void applyFont();

    Ui::SongDetail *ui;
    QFont textFont;
};

#endif // SONGDETAIL_H
