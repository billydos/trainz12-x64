#include "DependencyDatabase.h"

#include <sqlite3.h>
#include <algorithm>
#include <cstdint>
#include <cstring>

namespace Trainz {
namespace {

// 584F30 / 584F70: the asset occupies the low word even when it is negative.
sqlite3_int64 Pack(KUID id)
{
    const uint32_t high = (id.author & 0x1ffffffu) | (unsigned(id.revision) << 25);
    return static_cast<sqlite3_int64>((uint64_t(high) << 32) | unsigned(id.asset));
}

KUID Unpack(sqlite3_int64 value)
{
    const unsigned high = static_cast<unsigned>(uint64_t(value) >> 32);
    return {static_cast<int>(high << 7) >> 7, static_cast<int>(value), static_cast<int>(high >> 25)};
}

// 474993 / 474F29: negative authors retain their revision. 453EF0 validates the others.
KUID Base(KUID id)
{
    if (id.author < 0) return id;
    if (id.author & 0xfe000000u) return {-1, -1, 127};
    return {id.author, id.asset, 0};
}

void Order(std::vector<KUID>& ids)
{
    std::sort(ids.begin(), ids.end(), KUIDLess{});
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
}

bool Exec(sqlite3* db, const char* sql)
{
    return sqlite3_exec(db, sql, nullptr, nullptr, nullptr) == SQLITE_OK;
}

// 474340. A missing version, an empty table and -1 all enter the v1 path (4753EE).
DependencyDatabase::OpenError Schema(sqlite3* db, bool fresh)
{
    using Error = DependencyDatabase::OpenError;
    bool prepared = true;
    if (!fresh) {
        sqlite3_stmt* statement = nullptr;
        const int rc = sqlite3_prepare_v2(db, "SELECT Version FROM TADDatabaseVersion", -1, &statement, nullptr);
        if (rc != SQLITE_OK && rc != SQLITE_ERROR) return Error::Statement;
        prepared = rc == SQLITE_OK;
        if (prepared) {
            const int step = sqlite3_step(statement);
            const int version = step == SQLITE_ROW ? sqlite3_column_int(statement, 0) : -1;
            sqlite3_finalize(statement);
            if (step != SQLITE_ROW && step != SQLITE_DONE) return Error::Statement;
            if (version == 2) return Error::None;
            if (version != 1 && version != -1) return Error::RecreateRequired;
        }
    }

    // Unlike the destructive retry at 475260, roll back a failed migration on the copy.
    if (!Exec(db, "BEGIN")) return Error::Statement;
    constexpr auto baseIndex = "CREATE INDEX IF NOT EXISTS DependenciesDependencyBaseIndex ON Dependencies ( DependencyBase )";
    if (fresh) {
        if (!Exec(db, "CREATE TABLE IF NOT EXISTS Dependencies (Parent BIGINT, Dependency BIGINT, DependencyBase BIGINT);"
                      "CREATE INDEX IF NOT EXISTS DependenciesParentIndex ON Dependencies ( Parent );"
                      "CREATE INDEX IF NOT EXISTS DependenciesDependencyIndex ON Dependencies ( Dependency )") ||
            !Exec(db, baseIndex))
            return Error::Statement;
    } else {
        // 5CD600 really names a different table. Do not silently repair the stock SQL.
        for (const char* sql : {"ALTER TABLE Dependencies ADD DependencyBase BIGINT",
                                "UPDATE DRMDatabaseVersion SET DependencyBase = (Dependency & ((1 << 57) - 1))",
                                baseIndex}) {
            sqlite3_stmt* statement = nullptr;
            const int rc = sqlite3_prepare_v2(db, sql, -1, &statement, nullptr);
            if (rc != SQLITE_OK) return rc == SQLITE_ERROR ? Error::RecreateRequired : Error::Statement;
            // 5902BA ignores execution errors. A failed write is not evidence of an incompatible schema.
            const int step = sqlite3_step(statement);
            sqlite3_finalize(statement);
            if (step != SQLITE_DONE) return Error::Statement;
        }
    }

    // 590002 / 475938: even an ignored prepare failure sticks until close.
    if (!Exec(db, "CREATE TABLE TADDatabaseVersion (Version INT);"
                  "INSERT INTO TADDatabaseVersion VALUES ( 2 );"
                  "UPDATE TADDatabaseVersion SET Version = 2") || !prepared)
        return Error::Statement;
    return Error::None;
}

// 47486E/7E, 474A4C/5C: the second step runs the write again (auto-reset at 531BD1).
bool WriteTwice(sqlite3* db, sqlite3_stmt* statement, bool atomic)
{
    const int first = sqlite3_step(statement);
    // A transaction-wide rollback must not turn the second step into an independent commit.
    const bool again = first == SQLITE_DONE || (!atomic && !sqlite3_get_autocommit(db));
    const int second = again ? sqlite3_step(statement) : first;
    sqlite3_reset(statement);
    return first == SQLITE_DONE && second == SQLITE_DONE;
}

}  // namespace

DependencyDatabase::~DependencyDatabase()
{
    Disconnect();
}

bool DependencyDatabase::Open(const char* privatePath, OpenError* error)
{
    std::lock_guard lock(mutex);
    Disconnect();
    const auto result = Initialize(privatePath);
    if (result != OpenError::None) Disconnect();
    if (error) *error = result;
    return result == OpenError::None;
}

DependencyDatabase::OpenError DependencyDatabase::Initialize(const char* path)
{
    // 590320 / 5906A0: try read-write first, then allow creation.
    if (!path || !*path || sqlite3_threadsafe() != 1) return OpenError::Connection;
    bool fresh = std::strcmp(path, ":memory:") == 0;
    if (!fresh) {
        const int rc = sqlite3_open_v2(path, &db, SQLITE_OPEN_READWRITE, nullptr);
        if (rc != SQLITE_OK && rc != SQLITE_CANTOPEN) return OpenError::Connection;
        fresh = rc == SQLITE_CANTOPEN;
    }
    if (fresh) {
        Disconnect();
        if (sqlite3_open_v2(path, &db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr) != SQLITE_OK)
            return OpenError::Connection;
    }
    if (!Exec(db, "PRAGMA journal_mode=WAL; PRAGMA locking_mode=EXCLUSIVE")) return OpenError::Statement;
    const auto schema = Schema(db, fresh);
    if (schema != OpenError::None) return schema;
    if (!Exec(db, "PRAGMA cache_size=-524288")) return OpenError::Statement;

    // 4754CB..475899: fixed parameter order, one prepared statement per operation.
    static constexpr const char* sql[Count] = {
        "DELETE FROM Dependencies WHERE Parent = $PARENT",
        "INSERT INTO Dependencies (Parent, Dependency, DependencyBase) VALUES ($PARENT, $DEPENDENCY, $DEPENDENCYBASE)",
        // firstOnly must see the first matching stock row, not a planner-dependent KUID.
        "SELECT Dependency FROM Dependencies WHERE Parent = $PARENT ORDER BY rowid",
        "SELECT Parent FROM Dependencies WHERE Dependency = $DEPENDENCY ORDER BY rowid",
        "SELECT Parent FROM Dependencies WHERE (DependencyBase = $DEPENDENCYBASE) "
        "AND ((Dependency >> 57) >= $MINVERSION) AND ((Dependency >> 57) <= $MAXVERSION) ORDER BY rowid"
    };
    for (int i = 0; i < Count; ++i) {
        if (sqlite3_prepare_v2(db, sql[i], -1, &statements[i], nullptr) != SQLITE_OK) return OpenError::Statement;
    }
    if (!sqlite3_get_autocommit(db) && !Exec(db, "COMMIT")) return OpenError::Statement;
    return OpenError::None;
}

void DependencyDatabase::Disconnect()
{
    if (!db) return;
    for (auto& statement : statements) {
        sqlite3_finalize(statement);
        statement = nullptr;
    }
    sqlite3_close(db);  // An uncommitted schema change is rolled back on close.
    db = nullptr;
}

void DependencyDatabase::Close()
{
    std::lock_guard lock(mutex);
    Disconnect();
}

bool DependencyDatabase::Replace(KUID parent, std::span<const KUID> dependencies)
{
    std::lock_guard lock(mutex);
    if (!db || !Exec(db, "SAVEPOINT save0")) return false;
    const bool ok = ReplaceRows(parent, dependencies, false);
    // 474ABC: release even after a failed edge, not ROLLBACK TO.
    if (Exec(db, "RELEASE SAVEPOINT save0")) return ok;
    if (!sqlite3_get_autocommit(db)) Disconnect();
    return false;
}

DependencyDatabase::PackageResult DependencyDatabase::ReplacePackage(std::span<const Update> updates)
{
    std::lock_guard lock(mutex);
    if (!db || !Exec(db, "SAVEPOINT package")) return PackageResult::Failed;
    // Reinserting the old edges would change rowid order for first-only queries.
    bool ok = true;
    for (const auto& update : updates) {
        ok = ReplaceRows(update.parent, update.edges, true);
        if (!ok) break;
    }
    if (ok && Exec(db, "RELEASE package")) return PackageResult::Stored;
    if (sqlite3_get_autocommit(db) || Exec(db, "ROLLBACK TO package; RELEASE package"))
        return PackageResult::Failed;
    Disconnect();
    return PackageResult::RollbackFailed;
}

bool DependencyDatabase::ReplaceRows(KUID parent, std::span<const KUID> dependencies, bool atomic)
{
    // 474780 iterates a KUID set. Avoid copying inputs already in that order.
    std::vector<KUID> ordered;
    if (!std::is_sorted(dependencies.begin(), dependencies.end(), KUIDLess{})) {
        ordered.assign(dependencies.begin(), dependencies.end());
        std::sort(ordered.begin(), ordered.end(), KUIDLess{});
        dependencies = ordered;
    }
    const auto key = Pack(parent);
    auto* remove = statements[Erase];
    auto* insert = statements[Insert];
    bool ok = sqlite3_bind_int64(remove, 1, key) == SQLITE_OK && WriteTwice(db, remove, atomic);
    const KUID* previous = nullptr;
    for (const KUID& id : dependencies) {
        if (!ok && (atomic || sqlite3_get_autocommit(db))) break;
        if (previous && *previous == id) continue;
        previous = &id;
        if (sqlite3_bind_int64(insert, 1, key) != SQLITE_OK ||
            sqlite3_bind_int64(insert, 2, Pack(id)) != SQLITE_OK ||
            sqlite3_bind_int64(insert, 3, Pack(Base(id))) != SQLITE_OK || !WriteTwice(db, insert, atomic)) ok = false;
    }
    return ok;
}

bool DependencyDatabase::ReadRows(Statement query, KUID low, KUID high, std::vector<KUID>& out, bool firstOnly) const
{
    auto* statement = statements[query];
    if (!statement) return false;
    struct Reset {
        sqlite3_stmt* statement;
        ~Reset() { sqlite3_reset(statement); }
    } reset{statement};
    const bool range = query == ByRange;
    if (sqlite3_bind_int64(statement, 1, Pack(range ? Base(low) : low)) != SQLITE_OK) return false;
    if (range && (sqlite3_bind_int64(statement, 2, unsigned(low.revision)) != SQLITE_OK ||
                  sqlite3_bind_int64(statement, 3, unsigned(high.revision)) != SQLITE_OK)) return false;
    for (;;) {
        const int rc = sqlite3_step(statement);
        if (rc != SQLITE_ROW) return rc == SQLITE_DONE;
        out.push_back(Unpack(sqlite3_column_int64(statement, 0)));
        if (firstOnly) return true;
    }
}

// 474AF0 / 474CB0 / 474E70 insert into a set (4444A0), not SQL DISTINCT.
bool DependencyDatabase::Forward(KUID parent, std::vector<KUID>& out, bool firstOnly) const
{
    std::lock_guard lock(mutex);
    out.clear();
    const bool ok = ReadRows(ByParent, parent, parent, out, firstOnly);
    Order(out);
    return ok;
}

bool DependencyDatabase::Reverse(KUID dependency, std::vector<KUID>& out, bool firstOnly) const
{
    return ReverseRange(dependency, dependency, out, firstOnly);
}

bool DependencyDatabase::ReverseRange(KUID low, KUID high, std::vector<KUID>& out, bool firstOnly) const
{
    std::lock_guard lock(mutex);
    out.clear();
    const bool ok = ReadRows(low == high ? ByDependency : ByRange, low, high, out, firstOnly);
    Order(out);
    return ok;
}

bool DependencyDatabase::ReverseRanges(std::span<const KUID> sorted, std::vector<KUID>& out, bool firstOnly) const
{
    std::lock_guard lock(mutex);
    out.clear();
    bool ok = db != nullptr;
    // 475100 covers the entire interval, even if the input set skips some revisions.
    for (size_t i = 0; i < sorted.size();) {
        const KUID low = sorted[i++];
        while (i < sorted.size() && sorted[i].author == low.author && sorted[i].asset == low.asset) ++i;
        const KUID high = sorted[i - 1];
        if (!ReadRows(low == high ? ByDependency : ByRange, low, high, out, firstOnly)) ok = false;
        if (firstOnly && !out.empty()) break;
    }
    Order(out);
    return ok;
}

}  // namespace Trainz
