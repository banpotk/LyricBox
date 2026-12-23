#ifndef SONGDATABASE_H
#define SONGDATABASE_H

#include "Song.h"

#include <QObject>
#include <QSqlDatabase>
#include <QThread>


enum class SearchType {
    ByAll,
    ById,
    ByName,
    ByArtist
};

enum class UpdateType {
    UpdateAll,
    ImportNCN
};

class SongDatabase : public QThread
{
    Q_OBJECT
public:
    explicit SongDatabase(const QString &databaseFilePath = QString());
    ~SongDatabase();

    bool isNewVersion();
    void updateToNewVersion();

    int count();
    Song* currentSong() { return song; }
    QString searchText() { return _searchText; }

    QSqlDatabase* database() { return &db; }

    bool isOpenned() { return db.isOpen(); }
    bool isUpdatting() { return upTing; }
    int updateCount() { return upCount; }

    static bool isNCNPath(const QString &dir);
    static QString getCurFilePath(const QString &midFilePath);
    static QString getLyrFilePath(const QString &midFilePath);

    QString ncnPath() { return _ncnPath; }
    bool setNcnPath(const QString &dir);

    QString hnkPath() { return _hnkPath; }
    void setHNKPath(const QString &p) { _hnkPath = p; }

    // โฟลเดอร์แยกต่อชนิดไฟล์เพลง: ถ้ายังไม่ตั้งค่าแยก (ว่าง) จะใช้โฟลเดอร์ HNK เดิมแทน
    // เพื่อให้คลังเพลงเดิมที่รวมทุกชนิดไว้ในโฟลเดอร์เดียวยังใช้งานได้โดยไม่ต้องตั้งค่าใหม่
    QString emkPath() { return _emkPath.isEmpty() ? _hnkPath : _emkPath; }
    void setEMKPath(const QString &p) { _emkPath = p; }
    QString smdPath() { return _smdPath.isEmpty() ? _hnkPath : _smdPath; }
    void setSMDPath(const QString &p) { _smdPath = p; }
    QString mkkPath() { return _mkkPath.isEmpty() ? _hnkPath : _mkkPath; }
    void setMKKPath(const QString &p) { _mkkPath = p; }

    // โฟลเดอร์ฐานตามชนิดเพลง (ใช้ตอนเล่นเพลง/ลบไฟล์ออกจากที่เก็บ)
    QString archivePath(const QString &songType)
    {
        if (songType == "EMK") return emkPath();
        if (songType == "SMD") return smdPath();
        if (songType == "MKK") return mkkPath();
        return _hnkPath;
    }

    // จำกัดการอัปเดตครั้งถัดไปให้เฉพาะชนิดนี้ (ว่าง = ทุกชนิด)
    void setUpdateOnlyType(const QString &type) { _onlyUpdateType = type; }

    QString karPath() { return _karPath; }
    void setKarPath(const QString &p) { _karPath = p; }

    UpdateType updateType() { return upType; }
    void setUpdateType(UpdateType type);

public slots:
    bool insertNCN(const QString &ncnPath, const QString &songId, const QString &midFilePath);
    // Import HNK or EMK from the shared HNK directory.
    bool insertHNK(const QString &hnkPath, const QString &songId, const QString &hnkFilePath);
    bool insertKAR(const QString &karPath, const QString &songId, const QString &karFilePath, const QString &fileName);

    void setSearchType(SearchType t) { searchType = t; }
    Song *nextType(const QString &s);
    Song* search(const QString &s);
    Song* searchNext();
    Song* searchPrevious();
    void clearSong();
    bool removeCurrentSong(bool removeFromStorage = false);

signals:
    void updateCountChanged(int c);
    void updatePositionChanged(int p);
    void updateSongNameChanged(QString n);

protected:
    void run();

private:
    bool insertNCN(QSqlDatabase &database, const QString &ncnPath, const QString &songId, const QString &midFilePath);
    bool insertHNK(QSqlDatabase &database, const QString &hnkPath, const QString &songId, const QString &hnkFilePath);
    bool insertKAR(QSqlDatabase &database, const QString &karPath, const QString &songId, const QString &karFilePath, const QString &fileName);

    void createIndex(QSqlDatabase &database);
    void dropIndex();

private:
    QSqlDatabase db;
    QString _databaseFilePath;
    Song *song;
    SearchType searchType;

    QString _searchText = "";

    UpdateType upType = UpdateType::UpdateAll;
    QString _onlyUpdateType = "";   // ว่าง = อัปเดตทุกชนิด, ไม่ว่าง = เฉพาะชนิดนั้นในรอบถัดไป
    QString _ncnPath = "";
    QString _hnkPath = "";
    QString _emkPath = "";
    QString _smdPath = "";
    QString _mkkPath = "";
    QString _karPath = "";


    int upCount = 0;
    bool upTing = false;

    int currentResultIndex = -1;
};

#endif // SONGDATABASE_H
