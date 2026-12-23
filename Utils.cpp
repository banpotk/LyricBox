#include "Utils.h"

#include <thread>

#include <QDataStream>
#include <QTextStream>
#include <QStringConverter>
#include <QDir>
#include <QApplication>
#include <QPalette>
#include <QStyle>
#include <QStyleHints>

#include "Config.h"
#include "Midi/MidiHelper.h"

using Qt::endl;

Utils::Utils()
{

}

// A dark Fusion palette used when the system (or the user) asks for a dark theme.
static QPalette hkDarkPalette()
{
    QPalette p;
    const QColor window(53, 53, 53);
    const QColor base(35, 35, 35);
    const QColor alt(66, 66, 66);
    const QColor text(220, 220, 220);
    const QColor disabled(127, 127, 127);
    const QColor highlight(42, 130, 218);

    p.setColor(QPalette::Window, window);
    p.setColor(QPalette::WindowText, text);
    p.setColor(QPalette::Base, base);
    p.setColor(QPalette::AlternateBase, alt);
    p.setColor(QPalette::ToolTipBase, window);
    p.setColor(QPalette::ToolTipText, text);
    p.setColor(QPalette::Text, text);
    p.setColor(QPalette::Button, window);
    p.setColor(QPalette::ButtonText, text);
    p.setColor(QPalette::BrightText, Qt::red);
    p.setColor(QPalette::Link, highlight);
    p.setColor(QPalette::Highlight, highlight);
    p.setColor(QPalette::HighlightedText, Qt::black);
    p.setColor(QPalette::PlaceholderText, disabled);

    p.setColor(QPalette::Disabled, QPalette::WindowText, disabled);
    p.setColor(QPalette::Disabled, QPalette::Text, disabled);
    p.setColor(QPalette::Disabled, QPalette::ButtonText, disabled);
    p.setColor(QPalette::Disabled, QPalette::HighlightedText, disabled);

    return p;
}

// พาเลตต์สว่างแบบกำหนดตายตัว: standardPalette() ของสไตล์จะคืนค่าตาม
// color scheme ของระบบ (เครื่องที่ระบบเป็น Dark จะได้พาเลตต์มืดแม้เลือก Light)
static QPalette hkLightPalette()
{
    QPalette p;
    const QColor window(239, 239, 239);
    const QColor base(255, 255, 255);
    const QColor alt(245, 245, 245);
    const QColor text(30, 30, 30);
    const QColor disabled(128, 128, 128);
    const QColor highlight(42, 130, 218);

    p.setColor(QPalette::Window, window);
    p.setColor(QPalette::WindowText, text);
    p.setColor(QPalette::Base, base);
    p.setColor(QPalette::AlternateBase, alt);
    p.setColor(QPalette::ToolTipBase, window);
    p.setColor(QPalette::ToolTipText, text);
    p.setColor(QPalette::Text, text);
    p.setColor(QPalette::Button, window);
    p.setColor(QPalette::ButtonText, text);
    p.setColor(QPalette::BrightText, Qt::red);
    p.setColor(QPalette::Link, highlight);
    p.setColor(QPalette::Highlight, highlight);
    p.setColor(QPalette::HighlightedText, Qt::white);
    p.setColor(QPalette::PlaceholderText, disabled);

    p.setColor(QPalette::Disabled, QPalette::WindowText, disabled);
    p.setColor(QPalette::Disabled, QPalette::Text, disabled);
    p.setColor(QPalette::Disabled, QPalette::ButtonText, disabled);
    p.setColor(QPalette::Disabled, QPalette::HighlightedText, disabled);

    return p;
}

void Utils::applyTheme(const QString &pref)
{
    if (!qApp)
        return;

    bool dark;
    if (pref == "Dark")
        dark = true;
    else if (pref == "Light")
        dark = false;
    else // "System"
        dark = (qApp->styleHints()->colorScheme() == Qt::ColorScheme::Dark);

    if (dark)
        qApp->setPalette(hkDarkPalette());
    else
        qApp->setPalette(hkLightPalette());
}

QString Utils::tis620ToUnicode(const QByteArray &data)
{
    QString result;
    result.reserve(data.size());
    for (unsigned char b : data) {
        if (b < 0x80)                       // ASCII
            result.append(QChar(b));
        else if (b >= 0xA1 && b <= 0xFB)    // Thai block: TIS-620 0xA1..0xFB -> U+0E01..U+0E5B
            result.append(QChar(0x0E00 + (b - 0xA0)));
        else                                // undefined high bytes: pass through
            result.append(QChar(b));
    }
    return result;
}

QVector<long> Utils::readCurFile(const QString &curFile, uint32_t resolution)
{
    QVector<long> curs;
    QFile f(curFile);
    if (!f.open(QIODevice::ReadOnly))
        return curs;

    QDataStream in(&f);
    while (!in.atEnd()) {
        quint8 b1 = 0;
        quint8 b2 = 0;
        in >> b1;
        in >> b2;
        long cs = (b1 + (b2 << 8)) * resolution / 24;
        curs.append(cs);
    }
    f.close();
    return curs;
}

QVector<long> Utils::readCurFile(const QByteArray &data, uint32_t resolution)
{
    QVector<long> curs;
    // อ่านเฉพาะคู่ไบต์ที่ครบเท่านั้น: ถ้าขนาดเป็นเลขคี่ ไบต์สุดท้ายที่เกินคู่จะถูกข้ามโดยไม่สร้างค่าเคอร์เซอร์ปลอม
    const int pairs = data.size() / 2;
    curs.reserve(pairs);
    for (int i = 0; i < pairs; i++) {
        const quint8 b1 = static_cast<quint8>(data.at(2 * i));
        const quint8 b2 = static_cast<quint8>(data.at(2 * i + 1));
        long cs = (b1 + (b2 << 8)) * resolution / 24;
        curs.append(cs);
    }
    return curs;
}

QString Utils::readLyrics(const QString &lyrFile)
{
    QFile f(lyrFile);
    if (!f.open(QIODevice::ReadOnly))
        return QString();

    QString decoded = tis620ToUnicode(f.readAll());
    f.close();

    QTextStream textStream(&decoded, QIODevice::ReadOnly);

    textStream.readLine();
    textStream.readLine();
    textStream.readLine();
    textStream.readLine();

    QString lyr = textStream.readAll();

    return lyr;
}

QString Utils::readLyrics(const QByteArray &data)
{
    QString decoded = tis620ToUnicode(data);
    QTextStream textStream(&decoded, QIODevice::ReadOnly);

    textStream.readLine();
    textStream.readLine();
    textStream.readLine();
    textStream.readLine();

    QString lyr = textStream.readAll();

    return lyr;
}

uint Utils::concurentThreadsSupported()
{
    return std::thread::hardware_concurrency();
}

bool Utils::savePlaylist(const QString &filePath, const QList<Song *> &songs)
{
    QFile file(filePath);

    if (!file.open(QIODevice::WriteOnly|QIODevice::Truncate))
        return false;

    QTextStream out(&file);
    out.setEncoding(QStringConverter::Utf8);

    out << LYRICBOX_PLAYLIST_HEADTEXT << endl;
    out << LYRICBOX_PLAYLIST_VERSION_2 << endl;
    out << LYRICBOX_PLAYLIST_NAME + QFileInfo(filePath).baseName() << endl;
    out << LYRICBOX_PLAYLIST_COUNT + QString::number(songs.count()) << endl;

    out << endl;

    out << LYRICBOX_PLAYLIST_SONGLIST << endl;

    for (int i=0; i<songs.count(); i++)
    {
        Song *s = songs[i];
        out << LYRICBOX_PLAYLIST_SONG + QString::number(i+1) << endl;
        out << s->id() << endl;
        out << s->name() << endl;
        out << s->artist() << endl;
        out << s->key() << endl;
        out << s->tempo() << endl;
        out << s->bpmSpeed() << endl;
        out << s->transpose() << endl;
        out << s->songType() << endl;
        out << s->lyrics() << endl;
        out << s->path() << endl;
        out << s->cutStartBar() << endl;
        out << s->cutEndBar() << endl;
        out << endl;
    }

    out << LYRICBOX_PLAYLIST_END_SONGLIST;

    file.close();

    return true;
}

bool Utils::loadPlaylist(const QString &filePath, QList<Song *> &songs)
{
    QFile file(filePath);

    if (!file.open(QIODevice::ReadOnly))
        return false;

    QTextStream in(&file);
    in.setEncoding(QStringConverter::Utf8);

    QString headText = in.readLine();
    // Accept the pre-rename header so old playlist files keep working.
    if (headText != LYRICBOX_PLAYLIST_HEADTEXT && headText != LYRICBOX_PLAYLIST_LEGACY_HEADTEXT)
    {
        file.close();
        return false;
    }

    int version = 0;

    QString versionString = in.readLine();
    if (versionString == LYRICBOX_PLAYLIST_VERSION_1)
        version = 1;
    else if (versionString == LYRICBOX_PLAYLIST_VERSION_2)
        version = 2;
    else
    {
        file.close();
        return false;
    }

    if (in.readLine().indexOf(LYRICBOX_PLAYLIST_NAME) != 0)
    {
        file.close();
        return false;
    }

    QString countText = in.readLine();
    if (countText.indexOf(LYRICBOX_PLAYLIST_COUNT) != 0)
    {
        file.close();
        return false;
    }

    int count = countText.replace(LYRICBOX_PLAYLIST_COUNT, "").toInt();

    in.readLine();

    if (in.readLine() != LYRICBOX_PLAYLIST_SONGLIST)
    {
        file.close();
        return false;
    }

    bool valid = true;
    QList<Song*> songList;

    for (int i=0; i<count; i++)
    {
        QString songListText = in.readLine();
        if (songListText.indexOf(LYRICBOX_PLAYLIST_SONG) != 0)
        {
            valid = false;
            break;
        }
        if (songListText.replace(LYRICBOX_PLAYLIST_SONG, "").toInt() != (i+1))
        {
            valid = false;
            break;
        }

        Song *s = new Song();
        s->setId(in.readLine());
        s->setName(in.readLine());
        s->setArtist(in.readLine());
        s->setKey(in.readLine());
        s->setTempo(in.readLine().toInt());
        s->setBpmSpeed(in.readLine().toInt());
        s->setTranspose(in.readLine().toInt());
        s->setSongType(in.readLine());
        s->setLyrics(in.readLine());
        s->setPath(in.readLine());

        if (version >= 2)
        {
            s->setCutStartBar(in.readLine().toInt());
            s->setCutEndBar(in.readLine().toInt());
        }

        in.readLine();

        songList.append(s);
    }

    if (valid && (in.readLine() != LYRICBOX_PLAYLIST_END_SONGLIST))
        valid = false;

    file.close();

    if (valid)
    {
        for (Song *s : songs)
            delete s;
        songs.clear();
        songs = songList;
        return true;
    }
    else
    {
        for (Song *s : songList)
            delete s;
        songList.clear();
        return false;
    }
}

QString Utils::LAST_OPEN_DIR = QDir::homePath();
