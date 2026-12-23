#include "SongDetail.h"
#include "ui_SongDetail.h"

SongDetail::SongDetail(QWidget *parent) :
    QWidget(parent),
    ui(new Ui::SongDetail)
{
    ui->setupUi(this);

    // Base font for the song info labels. The size stays fixed here; only the
    // family/style is swapped by setTextFont() to match the lyrics font
    // configured in Settings.
    textFont = ui->label->font();
    textFont.setBold(true);
    textFont.setFamily("TH Sarabun New Bold");
    textFont.setPointSize(13);
    applyFont();
}

SongDetail::~SongDetail()
{
    delete ui;
}

void SongDetail::applyFont()
{
    const QList<QLabel *> labels = {
        ui->label, ui->label_2, ui->label_3, ui->label_4, ui->label_5, ui->label_6,
        ui->lbId, ui->lbName, ui->lbArtist, ui->lbKey, ui->lbBpm, ui->lbType
    };

    for (QLabel *l : labels)
        l->setFont(textFont);
}

void SongDetail::setTextFont(const QFont &f)
{
    textFont.setFamily(f.family());
    textFont.setWeight(f.weight());
    textFont.setItalic(f.italic());
    textFont.setUnderline(f.underline());
    textFont.setStrikeOut(f.strikeOut());
    applyFont();
}

void SongDetail::setDetail(Song *song)
{
    ui->lbId->setText(song->id());
    ui->lbName->setText(song->name());
    ui->lbArtist->setText(song->artist());
    ui->lbKey->setText(song->key());

    if (song->transpose() != 0)
    {
        QString trText = "";
        if (song->transpose() > 0)
            trText += "+";
        trText += QString::number(song->transpose());

        ui->lbKey->setText(ui->lbKey->text() + " (Key " + trText + ")");
    }

    QString speedText;
    if (song->bpmSpeed() != 0)
    {
        QString s;
        if (song->bpmSpeed() > 0)
            s = "+" + QString::number(song->bpmSpeed());
        else
            s = QString::number(song->bpmSpeed());

        speedText =  + "(" + s + ")";
    }

    ui->lbBpm->setText(QString::number(song->tempo() + song->bpmSpeed()) + " " + speedText + " BPM");
    ui->lbType->setText(song->songType());
}
