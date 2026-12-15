#include "Leaderboard.h"
#include <dp/IStatement.h>
#include <dp/Param.h>
#include <mu/mu.h>
#include <ctime>
#include <filesystem>
#include <fstream>

Leaderboard::Leaderboard()
: _db(dp::create(dp::IDatabase::ConnType::CT_SQLITE, dp::IDatabase::ServerType::SER_SQLITE3))
{
}

bool Leaderboard::open()
{
    if (_ok) return true;
    // ~/ba.natID/teritorija/leaderboard.db (next to the app's natID log folder)
    std::filesystem::path home;
    mu::getHomePath(home);
    std::filesystem::path dir = home / "ba.natID" / "teritorija";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    std::filesystem::path file = dir / "leaderboard.db";
    _path = file.string().c_str();
    if (!std::filesystem::exists(file))     // natID's SQLite connect opens an existing file only
        std::ofstream(file.string()).close();
    if (!_db.getPtr() || !_db->connect(_path))
        return false;
    // CREATE / ALTER go through execDirectly: createStatement returns nullptr for ALTER
    _ok = _db->execDirectly(
        "CREATE TABLE IF NOT EXISTS results (id INTEGER PRIMARY KEY, name TEXT, won INTEGER, "
        "seconds INTEGER, seed INTEGER, land_pct REAL, played_at TEXT)");
    if (_ok)    // older files have no difficulty column: add it (fails harmlessly when it exists)
    {
        if (!_db->execDirectly("ALTER TABLE results ADD COLUMN difficulty TEXT DEFAULT ''"))
            _db->cleanError();
    }
    return _ok;
}

bool Leaderboard::insert(const td::String& name, bool won, int seconds, unsigned seed, double landPct, const td::String& difficulty)
{
    if (!open()) return false;
    dp::IStatementPtr pStat(_db->createStatement(
        "INSERT INTO results (name, won, seconds, seed, land_pct, played_at, difficulty) VALUES (?,?,?,?,?,?,?)"));
    if (!pStat.getPtr()) return false;
    // local variables bound as parameters
    td::Variant vName(td::string8, td::nch, 64);
    td::INT4 vWon = won ? 1 : 0;
    td::INT4 vSeconds = seconds;
    td::LINT8 vSeed = seed;
    double vLand = landPct;
    td::Variant vWhen(td::string8, td::nch, 32);
    td::Variant vDiff(td::string8, td::nch, 32);
    dp::Params par(pStat->allocParams());
    par << vName << vWon << vSeconds << vSeed << vLand << vWhen << vDiff;

    char when[32];
    std::time_t now = std::time(nullptr);
    std::strftime(when, sizeof(when), "%Y-%m-%d %H:%M", std::localtime(&now));
    vName.setValue(name);
    vWhen.setValue(td::String(when));
    vDiff.setValue(difficulty);

    dp::Transaction tr(_db.ptr());
    if (!pStat->execute())
    {
        tr.rollBack();
        return false;
    }
    return tr.commit();
}

dp::IDataSet* Leaderboard::createSortedDataSet()
{
    if (!open()) return nullptr;
    dp::IDataSet* pDS = _db->createDataSet(
        "SELECT name, difficulty, won, seconds, land_pct, CAST(seed AS TEXT) AS seed, played_at FROM results "
        "ORDER BY won DESC, CASE WHEN won = 1 THEN seconds ELSE -land_pct END ASC",
        dp::IDataSet::Execution::EX_SINGLE);
    if (!pDS) return nullptr;
    // natID TableEdit formats integer cells as int4 only: the 64-bit seed is passed as text
    dp::DSColumns cols(pDS->allocBindColumns(7));
    cols << "name" << td::string8 << "difficulty" << td::string8 << "won" << td::int4 << "seconds" << td::int4 << "land_pct" << td::real8
         << "seed" << td::string8 << "played_at" << td::string8;
    if (!pDS->execute())
    {
        pDS->release();
        return nullptr;
    }
    return pDS;
}
