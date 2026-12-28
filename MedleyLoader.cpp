#include "MedleyLoader.h"

#include "Config.h"

#include "Utils.h"
#include "Song.h"
#include "SongDatabase.h"
#include "Midi/MidiPlayer.h"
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
#include "Widgets/LyricsWidget.h"


MedleyLoader::MedleyLoader(QObject *parent,
                           Song *song,
                           SongDatabase *songDB,
                           MidiPlayer *player,
                           LyricsWidget *lyrWidget,
                           LyricsWidget *lyrWidget2)
    : QThread(parent)
{
    _song = song;
    _songDb = songDB;
    _player = player;
    _lyrWidget = lyrWidget;
    _lyrWidget2 = lyrWidget2;
}

void MedleyLoader::run()
{
    if (_song->songType() == "NCN")
    {
        QString midPath = _songDb->ncnPath() + _song->path();
        _player->loadNextMedley(midPath, _song->cutStartBar(), _song->cutEndBar(), _song->bpmSpeed(), _song->transpose());

        QString curPath = _songDb->getCurFilePath(midPath);
        if (curPath == "" || !QFile::exists(curPath)) {
            return;
        }

        QString lyrPath = _songDb->getLyrFilePath(midPath);
        if (lyrPath == "" || !QFile::exists(lyrPath)) {
            return;
        }

        _lyrWidget->setLyricsTemp(Utils::readLyrics(lyrPath),
            Utils::readCurFile(curPath, _player->midiFileTemp()->resorution()));
    }
#if have_hnk || have_emk || have_smd || have_mkk
    else if (_song->songType() == "HNK" || _song->songType() == "EMK"
          || _song->songType() == "SMD" || _song->songType() == "MKK")
    {
        // Archive formats share the HNK directory; pick the reader by song type.
        const QString archivePath = _songDb->archivePath(_song->songType()) + _song->path();
        const QString type = _song->songType();
        QByteArray midData, lyrData, curData;
#if have_hnk
        if (type == "HNK") {
            midData = HNKFile::midData(archivePath);
            lyrData = HNKFile::lyrData(archivePath);
            curData = HNKFile::curData(archivePath);
        }
#endif
#if have_emk
        if (type == "EMK") {
            midData = EMKFile::midData(archivePath);
            lyrData = EMKFile::lyrData(archivePath);
            curData = EMKFile::curData(archivePath);
        }
#endif
#if have_smd
        if (type == "SMD") {
            midData = SMDFile::midData(archivePath);
            lyrData = SMDFile::lyrData(archivePath);
            curData = SMDFile::curData(archivePath);
        }
#endif
#if have_mkk
        if (type == "MKK") {
            midData = MKKFile::midData(archivePath);
            lyrData = MKKFile::lyrData(archivePath);
            curData = MKKFile::curData(archivePath);
        }
#endif
        if (midData.isEmpty())
            return;

        QFile mid(TEMP_MIDI_DIR_PATH);
        if (mid.exists())
            mid.remove();

        if (!mid.open(QFile::ReadWrite))
            return;
        mid.write(midData);
        mid.close();

        _player->loadNextMedley(TEMP_MIDI_DIR_PATH, _song->cutStartBar(), _song->cutEndBar(), _song->bpmSpeed(), _song->transpose());

        mid.remove();

        _lyrWidget->setLyricsTemp(Utils::readLyrics(lyrData),
            Utils::readCurFile(curData, _player->midiFileTemp()->resorution()));
    }
#endif
    else if (_song->songType() == "KAR")
    {
        QString karPath = _songDb->karPath() + _song->path();

        _player->loadNextMedley(karPath, _song->cutStartBar(), _song->cutEndBar(), _song->bpmSpeed(), _song->transpose());

        _lyrWidget->setLyricsTemp(_player->midiFileTemp()->lyrics(), _player->midiFileTemp()->lyricsCursor());
    }  else {
        return;
    }

    if (_lyrWidget2 != nullptr) {
        _lyrWidget2->setLyricsTemp(_lyrWidget->lyrTempData(), _lyrWidget->curTempData());
    }
}
