#pragma once
// SQLite leaderboard through natID's dataProvider (dp::IDatabase / IStatement / IDataSet).
// Table: results(id INTEGER PRIMARY KEY, name TEXT, won INTEGER, seconds INTEGER, seed INTEGER,
//                land_pct REAL, played_at TEXT)
// INSERT and SELECT follow the textbook pseudo-algorithm (LecturesGUI/04_SQLwCpp):
// create statement -> bind local variables as Params/Columns -> transaction -> execute.
#include <dp/IDatabase.h>
#include <dp/IDataSet.h>
#include <td/String.h>

class Leaderboard
{
    dp::IDatabasePtr _db;
    bool _ok = false;
    td::String _path;
public:
    Leaderboard();
    bool open();                      // creates the file and the table on first use
    bool isOpen() const { return _ok; }
    const td::String& path() const { return _path; }
    bool insert(const td::String& name, bool won, int seconds, unsigned seed, double landPct, const td::String& difficulty);
    // Sorted: wins first, fastest win first. Caller owns the returned data set.
    dp::IDataSet* createSortedDataSet();
};
