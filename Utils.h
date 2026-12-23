#ifndef UTILS_H
#define UTILS_H

#include <QFile>
#include <QMenu>
#include <QSignalMapper>

#include "Song.h"
#include "Midi/MidiSynthesizer.h"


class Utils
{
public:
    Utils();

    static QVector<long> readCurFile(const QString &curFile, uint32_t resolution);
    static QVector<long> readCurFile(const QByteArray &data, uint32_t resolution);

    static QString readLyrics(const QString &lyrFile);
    static QString readLyrics(const QByteArray &data);

    // Decode TIS-620 (Thai) encoded bytes to a Unicode QString.
    // Qt6 dropped QTextCodec and QStringConverter has no TIS-620, so we map manually.
    static QString tis620ToUnicode(const QByteArray &data);

    // Apply a light/dark theme by swapping the (Fusion) application palette.
    // pref: "System" (follow the OS color scheme), "Light", or "Dark".
    static void applyTheme(const QString &pref);

    static uint concurentThreadsSupported();

    static bool savePlaylist(const QString &filePath, const QList<Song*> &songs);
    static bool loadPlaylist(const QString &filePath, QList<Song*> &songs);

    static QString LAST_OPEN_DIR;
};

#endif // UTILS_H
