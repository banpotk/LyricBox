#include "MedleyLoader.h"

#include "Config.h"

#include "Utils.h"
#include "Song.h"
#include "SongDatabase.h"
#include "Midi/MidiPlayer.h"
#include "Midi/HNKFile.h"
#include "Midi/EMKFile.h"
#include "Midi/SMDFile.h"
#include "Midi/MKKFile.h"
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
    else if (_song->songType() == "HNK" || _song->songType() == "EMK"
          || _song->songType() == "SMD" || _song->songType() == "MKK")
    {
        // Archive formats share the HNK directory; pick the reader by song type.
        const QString archivePath = _songDb->archivePath(_song->songType()) + _song->path();
        const QString type = _song->songType();
        const auto midData = type == "HNK" ? HNKFile::midData(archivePath)
                           : type == "EMK" ? EMKFile::midData(archivePath)
                           : type == "SMD" ? SMDFile::midData(archivePath)
                                           : MKKFile::midData(archivePath);
        const auto lyrData = type == "HNK" ? HNKFile::lyrData(archivePath)
                           : type == "EMK" ? EMKFile::lyrData(archivePath)
                           : type == "SMD" ? SMDFile::lyrData(archivePath)
                                           : MKKFile::lyrData(archivePath);
        const auto curData = type == "HNK" ? HNKFile::curData(archivePath)
                           : type == "EMK" ? EMKFile::curData(archivePath)
                           : type == "SMD" ? SMDFile::curData(archivePath)
                                           : MKKFile::curData(archivePath);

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
