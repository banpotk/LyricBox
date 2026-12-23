#include "SongDatabase.h"

#include "Midi/MidiFile.h"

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

#include "Config.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QSqlQuery>
#include <QTextStream>
#include <QRegularExpression>
#include "Utils.h"


SongDatabase::SongDatabase(const QString &databaseFilePath)
{
    _databaseFilePath = databaseFilePath.isEmpty() ? DATABASE_FILE_PATH : databaseFilePath;
    song = new Song();
    searchType = SearchType::ByAll;

    bool hasDb = false;

    if (QFile::exists(_databaseFilePath)) {
        hasDb = true;
    } else {
        QDir dir(QFileInfo(_databaseFilePath).absolutePath());
        if (!dir.exists())
            dir.mkpath(dir.absolutePath());
    }

    db = QSqlDatabase::addDatabase("QSQLITE");
    db.setDatabaseName(_databaseFilePath);

    if (db.open()) {

        if (hasDb == false) {
            QString sql =
                    "CREATE TABLE songs ("
                        "id       TEXT    COLLATE NOCASE,"
                        "name     TEXT    COLLATE NOCASE,"
                        "artist   TEXT    COLLATE NOCASE,"
                        "keyname  TEXT,"
                        "tempo    INTEGER,"
                        "songtype TEXT,"
                        "lyrics   TEXT,"
                        "path     TEXT"
                    ")";

            QSqlQuery query(db);
            query.exec(sql);
            query.finish();
            query.clear();

            sql = "CREATE TABLE IF NOT EXISTS miscellaneous ("
                    "name TEXT,"
                    "value_str TEXT,"
                    "value_num INTEGER"
                  ")";

            query.exec(sql);
            query.finish();
            query.clear();

            createIndex(db);
        }
        db.close();
    }

    db.open();
}

SongDatabase::~SongDatabase()
{
    if (db.isOpen()) {
        db.close();
    }
    delete song;
}

bool SongDatabase::isNewVersion()
{
    QSqlQuery q(db);
    bool rs = q.exec("Select * from miscellaneous");
    q.finish();
    q.clear();

    return rs;
}

void SongDatabase::updateToNewVersion()
{
    QFile file(":/update-database.sql");
    if (!file.open(QIODevice::ReadOnly))
        return;

    QTextStream in(&file);
    QString sqlString = in.readAll();

    file.close();

    QSqlQuery q(db);

    QStringList sqlList = sqlString.split(QChar(';'));
    for (const QString &sql : sqlList)
    {
        q.exec(sql);
        q.finish();
        q.clear();
    }

    q.exec("vacuum");
    q.finish();
    q.clear();
}

int SongDatabase::count()
{
    if (!db.isOpen())
        return 0;

    int c = 0;
    QSqlQuery q(db);
    q.exec("SELECT Count(*) FROM songs");
    if (q.next()) {
        c = q.value(0).toInt();
    }
    q.finish();
    q.clear();

    return c;
}

bool SongDatabase::isNCNPath(const QString &dir)
{
    QDir d;
    QString cur = dir + "/Cursor";
    QString lyr = dir + "/Lyrics";
    QString mid = dir + "/Song";

    if (d.exists(cur) && d.exists(lyr) && d.exists(mid)) {
        return true;
    } else {
        return false;
    }
}

QString SongDatabase::getCurFilePath(const QString &midFilePath)
{
    QString cur = midFilePath;

    cur = cur.replace("/Song/", "/Cursor/");

    cur = cur.replace(cur.length()-4, 4, ".CUR");
    if (QFile::exists(cur))
        return cur;

    cur = cur.replace(cur.length()-4, 4, ".cur");
    if (QFile::exists(cur))
        return cur;

    cur = cur.replace(cur.length()-4, 4, ".Cur");
    if (QFile::exists(cur))
        return cur;

    return "";
}

QString SongDatabase::getLyrFilePath(const QString &midFilePath)
{
    QString lyr = midFilePath;

    lyr = lyr.replace("/Song/", "/Lyrics/");

    lyr = lyr.replace(lyr.length()-4, 4, ".LYR");
    if (QFile::exists(lyr))
        return lyr;

    lyr = lyr.replace(lyr.length()-4, 4, ".lyr");
    if (QFile::exists(lyr))
        return lyr;

    lyr = lyr.replace(lyr.length()-4, 4, ".Lyr");
    if (QFile::exists(lyr))
        return lyr;

    return "";
}

bool SongDatabase::setNcnPath(const QString &dir)
{
    if (isNCNPath(dir)) {
        _ncnPath = dir;
        return true;
    } else {
        return false;
    }
}

void SongDatabase::setUpdateType(UpdateType type)
{
    upType = type;
}

bool SongDatabase::insertNCN(const QString &ncnPath, const QString &songId, const QString &midFilePath)
{
    return insertNCN(db, ncnPath, songId, midFilePath);
}

bool SongDatabase::insertNCN(QSqlDatabase &database, const QString &ncnPath, const QString &songId, const QString &midFilePath)
{
    int c = 0;
    QString id = songId;
    QSqlQuery q(database);
    q.prepare("SELECT Count(*) FROM songs WHERE songtype = 'NCN' AND id = ?");
    q.bindValue(0,id);
    q.exec();
    if (q.next()) {
        c = q.value(0).toInt();
    }
    q.finish();
    q.clear();

    if (c == 0 )
    {
        QString curFilePath = getCurFilePath(midFilePath);
        QString lyrFilePath = getLyrFilePath(midFilePath);

    if (curFilePath == "" || lyrFilePath == "")
        return false;

    // Check mid file
    int bpm = MidiFile::firstBpm(midFilePath);
    if (bpm == 0)
        return false;


    // Read .LYR file
    QFile file(lyrFilePath);
    if (!file.open(QFile::ReadOnly))
        return false;

    QString decoded = Utils::tis620ToUnicode(file.readAll());
    QTextStream textStream(&decoded, QIODevice::ReadOnly);

    QString name = textStream.readLine();
    QString artist = textStream.readLine();
    QString key = textStream.readLine();
    QString type = "NCN";

    textStream.readLine();

    QString lyr = textStream.readLine() + " ";
    lyr += textStream.readLine() + " ";
    lyr += textStream.readLine() + " ";
    lyr += textStream.readLine();

    file.close();

    QString path = midFilePath;
    path = path.replace(ncnPath, "");

    // Insert to database
    QSqlQuery query(database);
    query.prepare("INSERT INTO songs VALUES "
                  "(?, ?, ?, ?, ?, ?, ?, ?);");
    query.bindValue(0, id);
    query.bindValue(1, name);
    query.bindValue(2, artist);
    query.bindValue(3, key);
    query.bindValue(4, bpm);
    query.bindValue(5, type);
    query.bindValue(6, lyr);
    query.bindValue(7, path);

    query.exec();
    query.finish();
    query.clear();
    }
    return true;
}

bool SongDatabase::insertHNK(const QString &hnkPath, const QString &songId, const QString &hnkFilePath)
{
    return insertHNK(db, hnkPath, songId, hnkFilePath);
}

bool SongDatabase::insertHNK(QSqlDatabase &database, const QString &hnkPath, const QString &songId, const QString &hnkFilePath)
{
#if have_hnk || have_emk || have_smd || have_mkk
    // EMK/SMD/MKK songs share the HNK directory/table, but retain their own
    // song type so archives with the same ID can coexist and play correctly.
    const QString suffix = QFileInfo(hnkFilePath).suffix().toLower();
    const QString type = suffix == "emk" ? "EMK"
                       : suffix == "smd" ? "SMD"
                       : suffix == "mkk" ? "MKK" : "HNK";
    if (suffix != "hnk" && suffix != "emk" && suffix != "smd" && suffix != "mkk")
        return false;

    int c = 0;
    QString id = songId;
    QSqlQuery q(database);
    q.prepare("SELECT Count(*) FROM songs WHERE songtype = ? AND id = ?");
    q.bindValue(0, type);
    q.bindValue(1, id);
    if (!q.exec())
        return false;
    if (q.next()) {
        c = q.value(0).toInt();
    }
    q.finish();
    q.clear();

    if (c == 0 )
    {

    QFile archive(hnkFilePath);
    if (!archive.open(QIODevice::ReadOnly))
        return false;

    int bpm = 0;
    QByteArray lyrData;
#if have_hnk
    if (type == "HNK") {
        bpm = HNKFile::bpm(&archive);
        lyrData = HNKFile::lyrData(&archive);
        // CUR ของบางไฟล์ HNK มีขนาดเลขคี่ (เช่น 11372): ไบต์สุดท้ายถูกข้ามตอนอ่านค่าเคอร์เซอร์
        // ถือว่าใช้ได้ ไม่ปฏิเสธการลงทะเบียนเพราะเหตุนี้ (ตรวจแค่ว่า MIDI/cursor อ่านได้จริง)
        const QByteArray midi = HNKFile::midData(&archive);
        const QByteArray cursor = HNKFile::curData(&archive);
        if (!midi.startsWith("MThd") || cursor.isEmpty())
            return false;
    }
#endif
#if have_emk
    if (type == "EMK") {
        bpm = EMKFile::bpm(&archive);
        lyrData = EMKFile::lyrData(&archive);
        // Do not index an archive whose MIDI/cursor payload cannot be read.
        const QByteArray midi = EMKFile::midData(&archive);
        const QByteArray cursor = EMKFile::curData(&archive);
        if (!midi.startsWith("MThd") || cursor.isEmpty() || cursor.size() % 2 != 0)
            return false;
    }
#endif
#if have_smd
    if (type == "SMD") {
        bpm = SMDFile::bpm(&archive);
        lyrData = SMDFile::lyrData(&archive);
        // Do not index an archive whose MIDI/cursor payload cannot be read.
        const QByteArray midi = SMDFile::midData(&archive);
        const QByteArray cursor = SMDFile::curData(&archive);
        if (!midi.startsWith("MThd") || cursor.isEmpty() || cursor.size() % 2 != 0)
            return false;
    }
#endif
#if have_mkk
    if (type == "MKK") {
        bpm = MKKFile::bpm(&archive);
        lyrData = MKKFile::lyrData(&archive);
        // Do not index an archive whose MIDI/cursor payload cannot be read.
        const QByteArray midi = MKKFile::midData(&archive);
        const QByteArray cursor = MKKFile::curData(&archive);
        if (!midi.startsWith("MThd") || cursor.isEmpty() || cursor.size() % 2 != 0)
            return false;
    }
#endif
    if (bpm <= 0 || lyrData.isEmpty())
        return false;

    QString decoded = Utils::tis620ToUnicode(lyrData);
    QTextStream textStream(&decoded, QIODevice::ReadOnly);

    QString name = textStream.readLine();
    QString artist = textStream.readLine();
    QString key = textStream.readLine();

    textStream.readLine();

    QString lyr = textStream.readLine() + " ";
    lyr += textStream.readLine() + " ";
    lyr += textStream.readLine() + " ";
    lyr += textStream.readLine();

    QString path = "/" + QDir(hnkPath).relativeFilePath(hnkFilePath);

    // Insert to database
    QSqlQuery query(database);
    query.prepare("INSERT INTO songs VALUES "
                  "(?, ?, ?, ?, ?, ?, ?, ?);");
    query.bindValue(0, id);
    query.bindValue(1, name);
    query.bindValue(2, artist);
    query.bindValue(3, key);
    query.bindValue(4, bpm);
    query.bindValue(5, type);
    query.bindValue(6, lyr);
    query.bindValue(7, path);

    if (!query.exec())
        return false;
    query.finish();
    query.clear();
    }
    return true;
#else
    Q_UNUSED(database)
    Q_UNUSED(hnkPath)
    Q_UNUSED(songId)
    Q_UNUSED(hnkFilePath)
    return false;
#endif
}

bool SongDatabase::insertKAR(const QString &karPath, const QString &songId, const QString &karFilePath, const QString &fileName)
{
    return insertKAR(db, karPath, songId, karFilePath, fileName);
}

bool SongDatabase::insertKAR(QSqlDatabase &database, const QString &karPath, const QString &songId, const QString &karFilePath, const QString &fileName)
{
    int c = 0;
    QString id = songId;
    QSqlQuery q(database);
    q.prepare("SELECT Count(*) FROM songs WHERE songtype = 'KAR' AND id = ?");
    q.bindValue(0,id);
    q.exec();
    if (q.next()) {
        c = q.value(0).toInt();
    }
    q.finish();
    q.clear();

    if (c == 0 )
    {

    MidiFile mid;
    if (!mid.read(karFilePath))
        return false;

    int bpm = 120;
    if (mid.tempoEvents().size() > 0)
        bpm = mid.tempoEvents()[0]->bpm();

    QString name = fileName.section(".", 0, 0);
    QString type = "KAR";

    QString path = karFilePath;
    path = path.replace(karPath, "");

    QString lyr = "";
    QString artist = "";
    
    QStringList texts = mid.texts().split(QRegularExpression("@T"));
    QStringList lyrics = mid.lyrics().split(QRegularExpression("\n|\r\n|\r"));
    QString key = "";

    if (texts.size() > 1)
    {
	    name = texts[1];
	    if (texts.size() >2 )
			artist = texts[2];
    }

    if (lyrics.size() > 0)
        lyr += lyrics[0] + " ";
    if (lyrics.size() > 1)
        lyr += lyrics[1] + " ";
    if (lyrics.size() > 2)
        lyr += lyrics[2] + " ";
    if (lyrics.size() > 3)
        lyr += lyrics[3];

    QSqlQuery query(database);
    query.prepare("INSERT INTO songs VALUES "
                  "(?, ?, ?, ?, ?, ?, ?, ?);");
    query.bindValue(0, id);
    query.bindValue(1, name);
    query.bindValue(2, artist);
    query.bindValue(3, "");
    query.bindValue(4, bpm);
    query.bindValue(5, type);
    query.bindValue(6, lyr);
    query.bindValue(7, path);

    query.exec();
    query.finish();
    query.clear();
    }
    return true;
}

Song* SongDatabase::nextType(const QString &s)
{
    Song *sg = song;
    switch (searchType) {
    case SearchType::ByAll:
        searchType = SearchType::ById;
        sg = search(s);
        break;
    case SearchType::ById:
        searchType = SearchType::ByName;
        sg = search(_searchText);
        break;
    case SearchType::ByName:
        searchType = SearchType::ByArtist;
        sg = search(_searchText);
        break;
    case SearchType::ByArtist:
        searchType = SearchType::ByAll;
        sg = search(_searchText);
        break;
    }
    return sg;
}

void setSong(Song *s, QSqlQuery *qry) {
    s->setId(qry->value(0).toString());
    s->setName(qry->value(1).toString());
    s->setArtist(qry->value(2).toString());
    s->setKey(qry->value(3).toString());
    s->setTempo(qry->value(4).toInt());
    s->setSongType(qry->value(5).toString());
    s->setLyrics(qry->value(6).toString());
    s->setPath(qry->value(7).toString());

    s->setBpmSpeed(0);
    s->setTranspose(0);
}

Song *SongDatabase::search(const QString &s)
{
    QString sql = "";
    _searchText = s;
    currentResultIndex = 0;

    switch (searchType) {
    case SearchType::ByAll:
        sql = "SELECT * FROM (SELECT * FROM songs WHERE id LIKE ? ORDER BY id LIMIT 1) "
              "UNION ALL "
              "SELECT * FROM (SELECT * FROM songs WHERE name LIKE ? ORDER BY name LIMIT 1) "
              "UNION ALL "
              "SELECT * FROM (SELECT * FROM songs WHERE artist LIKE ? ORDER BY artist LIMIT 1) "
              "UNION ALL "
              "SELECT * FROM (SELECT * FROM songs WHERE name LIKE ? ORDER BY name LIMIT 1) "
              "LIMIT 1";
        break;
    case SearchType::ById:
        sql = "SELECT * FROM songs WHERE id LIKE ? "
              "ORDER BY id, name, artist LIMIT 1";
        break;
    case SearchType::ByName:
        sql = "SELECT * FROM songs WHERE name LIKE ? "
              "ORDER BY name, artist, id LIMIT 1";
        break;
    case SearchType::ByArtist:
        sql = "SELECT * FROM songs WHERE artist LIKE ? "
              "ORDER BY artist, name, id LIMIT 1";
        break;
    }

    QSqlQuery query(db);
    if (searchType == SearchType::ByAll) {
        query.prepare(sql);
        query.bindValue(0, s + "%");
        query.bindValue(1, s + "%");
        query.bindValue(2, s + "%");
        query.bindValue(3, "%" + s + "%");
    } else {
        query.prepare(sql);
        query.bindValue(0, s + "%");
    }

    if (query.exec()) {
        if (query.next()) {
            setSong(song, &query);
        }
    }
    query.finish();
    query.clear();

    return song;
}

Song *SongDatabase::searchNext()
{
    QString sql = "";

    switch (searchType) {
    case SearchType::ByAll:
        sql = "SELECT * FROM (SELECT * FROM songs WHERE id LIKE ? ORDER BY id, name, artist) "
              "UNION ALL "
              "SELECT * FROM (SELECT * FROM songs WHERE name LIKE ? ORDER BY name, artist, id) "
              "UNION ALL "
              "SELECT * FROM (SELECT * FROM songs WHERE artist LIKE ? ORDER BY artist, name, id) "
              "UNION ALL "
              "SELECT * FROM (SELECT * FROM songs WHERE name LIKE ? ORDER BY name, artist, id) ";
        break;
    case SearchType::ById:
        sql = "SELECT * FROM songs WHERE id LIKE ? "
              "ORDER BY id, name, artist";
        break;
    case SearchType::ByName:
        sql = "SELECT * FROM songs WHERE name LIKE ? "
              "ORDER BY name, artist, id";
        break;
    case SearchType::ByArtist:
        sql = "SELECT * FROM songs WHERE artist LIKE ? "
              "ORDER BY artist, name, id";
        break;
    }

    QSqlQuery q(db);
    q.prepare(sql);

    if (searchType == SearchType::ByAll) {
        q.bindValue(0, _searchText + "%");
        q.bindValue(1, _searchText + "%");
        q.bindValue(2, _searchText + "%");
        q.bindValue(3, "%" + _searchText + "%");
    } else {
        q.bindValue(0, _searchText + "%");
    }

    if (q.exec() && q.seek(currentResultIndex + 1)) {
        currentResultIndex++;
        setSong(song, &q);
    }

    q.finish();
    q.clear();

    return song;
}

Song *SongDatabase::searchPrevious()
{
    QString sql = "";

    switch (searchType) {
    case SearchType::ByAll:
        sql = "SELECT * FROM (SELECT * FROM songs WHERE id LIKE ? ORDER BY id, name, artist) "
              "UNION ALL "
              "SELECT * FROM (SELECT * FROM songs WHERE name LIKE ? ORDER BY name, artist, id) "
              "UNION ALL "
              "SELECT * FROM (SELECT * FROM songs WHERE artist LIKE ? ORDER BY artist, name, id) "
              "UNION ALL "
              "SELECT * FROM (SELECT * FROM songs WHERE name LIKE ? ORDER BY name, artist, id) ";
        break;
    case SearchType::ById:
        sql = "SELECT * FROM songs WHERE id LIKE ? "
              "ORDER BY id, name, artist";
        break;
    case SearchType::ByName:
        sql = "SELECT * FROM songs WHERE name LIKE ? "
              "ORDER BY name, artist, id";
        break;
    case SearchType::ByArtist:
        sql = "SELECT * FROM songs WHERE artist LIKE ? "
              "ORDER BY artist, name, id";
        break;
    }

    QSqlQuery q(db);
    q.prepare(sql);

    if (searchType == SearchType::ByAll) {
        q.bindValue(0, _searchText + "%");
        q.bindValue(1, _searchText + "%");
        q.bindValue(2, _searchText + "%");
        q.bindValue(3, "%" + _searchText + "%");
    } else {
        q.bindValue(0, _searchText + "%");
    }

    if (q.exec() && q.seek(currentResultIndex - 1)) {
        currentResultIndex--;
        setSong(song, &q);
    }

    q.finish();
    q.clear();

    return song;
}

bool SongDatabase::removeCurrentSong(bool removeFromStorage)
{
   QString sql = "DELETE FROM songs WHERE id = ? AND name = ? AND songtype = ? AND path = ?";

   QSqlQuery q(db);
   q.prepare(sql);
   q.bindValue(0, song->id());
   q.bindValue(1, song->name());
   q.bindValue(2, song->songType());
   q.bindValue(3, song->path());

   if (!q.exec())
       return false;

   q.finish();
   q.clear();

   currentResultIndex--;

   if (removeFromStorage)
   {
       if (song->songType() == "NCN")
       {
           QString midFilePath = _ncnPath + song->path();
           QString curFilePath = getCurFilePath(midFilePath);
           QString lyrFilePath = getLyrFilePath(midFilePath);

           QFile f(midFilePath);
           f.remove();

           f.setFileName(curFilePath);
           f.remove();

           f.setFileName(lyrFilePath);
           f.remove();
       }
#if have_hnk || have_emk || have_smd || have_mkk
       else if (song->songType() == "HNK" || song->songType() == "EMK"
             || song->songType() == "SMD" || song->songType() == "MKK")
       {
           QString path = archivePath(song->songType()) + song->path();
           QFile f(path);
           f.remove();
       }
#endif
       else if (song->songType() == "KAR")
       {
           QString path = _karPath + song->path();
           QFile f(path);
           f.remove();
       }
   }

   return true;
}

void SongDatabase::clearSong()
{

    QSqlQuery q(db);
    q.exec("DELETE FROM songs");
    q.exec("vacuum");
    q.finish();
    q.clear();
    db.transaction();
    dropIndex();
    db.commit();

}

void SongDatabase::run()
{
    const QString only = _onlyUpdateType;   // ว่าง = ทุกชนิด, ไม่ว่าง = เฉพาะชนิดนั้น (ปุ่มอัปเดตแยกชนิดใน Settings)
    auto wanted = [&only](const char *type) { return only.isEmpty() || only == type; };

    // โฟลเดอร์ของแต่ละชนิดไฟล์เพลง (ชนิดที่ยังไม่แยกโฟลเดอร์จะได้โฟลเดอร์ HNK ผ่าน getter)
    struct ArchiveDir { const char *type; QString path; QString filter; };
    QList<ArchiveDir> archives;
#if have_hnk
    archives.push_back({ "HNK", _hnkPath, "*.hnk" });
#endif
#if have_emk
    archives.push_back({ "EMK", emkPath(), "*.emk" });
#endif
#if have_smd
    archives.push_back({ "SMD", smdPath(), "*.smd" });
#endif
#if have_mkk
    archives.push_back({ "MKK", mkkPath(), "*.mkk" });
#endif

    const bool hasNCN = wanted("NCN") && isNCNPath(_ncnPath);
    const bool hasKAR = wanted("KAR") && !_karPath.isEmpty() && QDir(_karPath).exists();
    bool hasArchives = false;
    for (const ArchiveDir &a : archives)
        if (wanted(a.type) && !a.path.isEmpty() && QDir(a.path).exists())
            hasArchives = true;

    if (!hasNCN && !hasKAR && !hasArchives) {
        return;
    }

    const QString connectionName = QStringLiteral("SongDatabaseImport_%1")
        .arg(reinterpret_cast<quintptr>(this), 0, 16);
    QSqlDatabase workerDb = QSqlDatabase::addDatabase("QSQLITE", connectionName);
    workerDb.setDatabaseName(_databaseFilePath);

    if (!workerDb.open()) {
        workerDb = QSqlDatabase();
        QSqlDatabase::removeDatabase(connectionName);
        return;
    }

    int count = 0;

    // Count mid file in NCN
    QDir dir(_ncnPath + "/Song");
    QDir karDir(_karPath);

    QDirIterator iter1(dir.path() ,QStringList() << "*.mid" << "*.MID",
                    QDir::Files, QDirIterator::Subdirectories);
    while (hasNCN && iter1.hasNext()) {
        iter1.next();
        count++;
    }
    for (const ArchiveDir &a : archives) {
        if (!wanted(a.type) || a.path.isEmpty() || !QDir(a.path).exists())
            continue;
        QDirIterator it(a.path, QStringList() << a.filter,
                        QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            it.next();
            count++;
        }
    }
    QDirIterator iter3(karDir.path() ,QStringList() << "*.kar" << "*.KAR" << "*.mid" << "*.MID",
                    QDir::Files, QDirIterator::Subdirectories);
    while (hasKAR && iter3.hasNext()) {
        iter3.next();
        count++;
    }

    upCount = count;
    emit updateCountChanged(count);

    upTing = true;

    // ขั้นที่ 1: ดึงรายการเพลงเดิมของแต่ละชนิดเข้า RAM ครั้งเดียวก่อนเริ่มบันทึก
    // (เดิมเทียบซ้ำด้วย SELECT รายไฟล์ ทำให้รอบอัปเดตช้าเมื่อมีเพลงในฐานข้อมูลจำนวนมาก)
    QHash<QString, QSet<QString>> existingByType;
    auto loadExistingKeys = [&existingByType, &workerDb](const char *type) {
        QSet<QString> keys;
        QSqlQuery q(workerDb);
        q.prepare("SELECT id FROM songs WHERE songtype = ?");
        q.bindValue(0, type);
        if (q.exec()) {
            while (q.next())
                keys.insert(q.value(0).toString().toUpper());
        }
        existingByType[type] = keys;
    };
    if (wanted("NCN"))
        loadExistingKeys("NCN");
    for (const ArchiveDir &a : archives)
        if (wanted(a.type))
            loadExistingKeys(a.type);
    if (wanted("KAR"))
        loadExistingKeys("KAR");

    // ขั้นที่ 4: บันทึกทั้งหมดในทรานแซกชันเดียวและ commit เพียงครั้งเดียวท้ายรอบ
    workerDb.transaction();

    // ความคืบหน้าแบ่งเป็นครึ่งแรกช่วงสแกนโฟลเดอร์ และครึ่งหลังช่วงอ่าน+บันทึกไฟล์ใหม่
    // (เดิมสแกนจบหลอดก็เต็ม 100% ทั้งที่ช่วงบันทึกซึ่งนานกว่ายังไม่ได้เริ่ม)
    const int totalFiles = count;
    int scanned = 0;
    [[maybe_unused]] int erCount = 0;
    auto emitScanProgress = [&]() { emit updatePositionChanged(scanned / 2); };

    // ขั้นที่ 2-3 (NCN): สแกนโฟลเดอร์ เทียบกับรายการใน RAM คัดตัวซ้ำออก เก็บเฉพาะของใหม่
    QList<QPair<QString, QString>> newNcnSongs;
    {
        QDirIterator it(dir.path() ,QStringList() << "*.mid" << "*.MID",
                         QDir::Files, QDirIterator::Subdirectories);
        while (hasNCN && it.hasNext()) {
            it.next();
            scanned++;
            emitScanProgress();
            emit updateSongNameChanged(it.fileName());

            QString id = it.fileName().section(".", 0, 0);
            const QString key = id.toUpper();
            QSet<QString> &existing = existingByType["NCN"];
            if (!existing.contains(key)) {
                existing.insert(key);   // กันรายการซ้ำภายในโฟลเดอร์รอบเดียวกันด้วย
                newNcnSongs.append({ id, it.filePath() });
            }
        }
    }

    // ขั้นที่ 2-3 (archives): สแกนแยกตามชนิดจากโฟลเดอร์ของชนิดนั้น
    struct ArchiveNew { const ArchiveDir *dir; QList<QPair<QString, QString>> songs; };
    QList<ArchiveNew> newArchives;
    for (const ArchiveDir &a : archives) {
        if (!wanted(a.type) || a.path.isEmpty() || !QDir(a.path).exists())
            continue;
        ArchiveNew entry{ &a, {} };
        QDirIterator it(a.path, QStringList() << a.filter,
                        QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            it.next();
            scanned++;
            emitScanProgress();
            emit updateSongNameChanged(it.fileName());

            QString id = it.fileName().section(".", 0, 0);
            const QString key = id.toUpper();
            QSet<QString> &existing = existingByType[a.type];
            if (!existing.contains(key)) {
                existing.insert(key);
                entry.songs.append({ id, it.filePath() });
            }
        }
        newArchives.append(entry);
    }

    // ขั้นที่ 2-3 (KAR)
    struct KarSong { QString id; QString path; QString fileName; };
    QList<KarSong> newKarSongs;
    {
        QDirIterator it3(karDir.path() ,QStringList() << "*.kar" << "*.KAR" << "*.mid" << "*.MID",
                         QDir::Files, QDirIterator::Subdirectories);
        while (hasKAR && it3.hasNext()) {
            it3.next();
            scanned++;
            emitScanProgress();
            emit updateSongNameChanged(it3.fileName());

            QString karId = it3.fileName().section(".", 0, 0);
            const QString key = karId.toUpper();
            QSet<QString> &existing = existingByType["KAR"];
            if (!existing.contains(key)) {
                existing.insert(key);
                newKarSongs.append({ karId, it3.filePath(), it3.fileName() });
            }
        }
    }

    // บันทึกเฉพาะรายการใหม่: insert* อ่านไฟล์จริงเพื่อตรวจข้อมูลก่อนบันทึก (ช่วงครึ่งหลังของหลอดความคืบหน้า)
    int newTotal = newNcnSongs.size() + newKarSongs.size();
    for (const auto &e : newArchives)
        newTotal += e.songs.size();
    int inserted = 0;
    auto emitInsertProgress = [&]() {
        const int half = totalFiles / 2;
        emit updatePositionChanged(newTotal > 0
            ? half + (int)((qint64)inserted * (totalFiles - half) / newTotal)
            : half);
    };
    emitInsertProgress();

    for (const auto &song : newNcnSongs) {
        emit updateSongNameChanged(QFileInfo(song.second).fileName());
        if (!insertNCN(workerDb, _ncnPath, song.first, song.second))
            erCount++;
        inserted++;
        emitInsertProgress();
    }
    for (const auto &e : newArchives) {
        for (const auto &song : e.songs) {
            emit updateSongNameChanged(QFileInfo(song.second).fileName());
            if (!insertHNK(workerDb, e.dir->path, song.first, song.second))
                erCount++;
            inserted++;
            emitInsertProgress();
        }
    }
    for (const auto &song : newKarSongs) {
        emit updateSongNameChanged(song.fileName);
        if (!insertKAR(workerDb, _karPath, song.id, song.path, song.fileName))
            erCount++;
        inserted++;
        emitInsertProgress();
    }
    emit updatePositionChanged(totalFiles);

    workerDb.commit();

    createIndex(workerDb);

    upTing = false;

    workerDb.close();
    workerDb = QSqlDatabase();
    QSqlDatabase::removeDatabase(connectionName);
}


void SongDatabase::createIndex(QSqlDatabase &database)
{
    QSqlQuery query(database);
    QString sql;

    sql = "CREATE INDEX IF NOT EXISTS id_idx ON songs(id); ";
    query.exec(sql);
    query.finish();
    query.clear();

    sql = "CREATE INDEX IF NOT EXISTS name_idx ON songs(name); ";
    query.exec(sql);
    query.finish();
    query.clear();

    sql = "CREATE INDEX IF NOT EXISTS artist_idx ON songs(artist); ";
    query.exec(sql);
    query.finish();
    query.clear();

    sql = "CREATE INDEX IF NOT EXISTS compound_idx ON songs(id,name,artist); ";
    query.exec(sql);
    query.finish();
    query.clear();
}

void SongDatabase::dropIndex()
{
    QSqlQuery q(db);
    QString sql;

    sql = "DROP INDEX id_idx; ";
    q.exec(sql);
    q.finish();
    q.clear();

    sql = "DROP INDEX name_idx; ";
    q.exec(sql);
    q.finish();
    q.clear();

    sql = "DROP INDEX artist_idx; ";
    q.exec(sql);
    q.finish();
    q.clear();

    sql = "DROP INDEX compound_idx; ";
    q.exec(sql);
    q.finish();
    q.clear();
}
