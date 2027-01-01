// Optional closed snapshot, or --write / --reopen FILE for cross-engine qualification.
#undef NDEBUG
#include "../DependencyDatabase.h"

#include <sqlite3.h>
#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>

namespace {
using namespace Trainz;
namespace fs = std::filesystem;
using Error = DependencyDatabase::OpenError;
using Ids = std::vector<KUID>;

std::string Utf8(const fs::path& path)
{
    const auto text = path.u8string();
    return {reinterpret_cast<const char*>(text.data()), text.size()};
}

// Read independently of the wrapper, using the linked engine on a private database.
KUID Decode(sqlite3_int64 key)
{
    const auto bits = static_cast<sqlite3_uint64>(key);
    int author = static_cast<int>((bits >> 32) & 0x1ffffff);
    if (author >= 0x1000000) author -= 0x2000000;
    return {author, static_cast<int>(bits & 0xffffffff), static_cast<int>(bits >> 57)};
}

struct Direct {
    sqlite3* db = nullptr;

    explicit Direct(const std::string& path)
    {
        assert(sqlite3_open(path.c_str(), &db) == SQLITE_OK);
    }
    ~Direct() { assert(sqlite3_close(db) == SQLITE_OK); }
    void Exec(const char* sql) const
    {
        assert(sqlite3_exec(db, sql, nullptr, nullptr, nullptr) == SQLITE_OK);
    }
    sqlite3_int64 Scalar(const char* sql) const
    {
        sqlite3_stmt* statement = nullptr;
        assert(sqlite3_prepare_v2(db, sql, -1, &statement, nullptr) == SQLITE_OK);
        assert(sqlite3_step(statement) == SQLITE_ROW);
        const auto value = sqlite3_column_int64(statement, 0);
        assert(sqlite3_finalize(statement) == SQLITE_OK);
        return value;
    }
    Ids Rows(const char* sql, sqlite3_int64 key) const
    {
        sqlite3_stmt* statement = nullptr;
        assert(sqlite3_prepare_v2(db, sql, -1, &statement, nullptr) == SQLITE_OK);
        assert(sqlite3_bind_int64(statement, 1, key) == SQLITE_OK);
        Ids rows;
        int rc;
        while ((rc = sqlite3_step(statement)) == SQLITE_ROW) rows.push_back(Decode(sqlite3_column_int64(statement, 0)));
        assert(rc == SQLITE_DONE && sqlite3_finalize(statement) == SQLITE_OK);
        std::sort(rows.begin(), rows.end(), KUIDLess{});
        return rows;
    }
};

void Queries()
{
    constexpr KUID first{17, -80, 2}, earlier{1, 23, 0}, negative{-2, 0, 3};
    constexpr KUID a{3, 5, 1}, b{3, 5, 2}, c{3, 5, 3}, top{3, 5, 63}, sign{3, 5, 64};
    constexpr KUID special{-4, 17, 1}, last{-1, -1, 127}, other{3, -1, 0};
    DependencyDatabase db;
    Ids out;
    assert(db.Open(":memory:"));
    const KUID values[]{last, other, b, top, special, b, sign, a};
    assert(db.Replace(first, values));
    assert(db.Forward(first, out) && (out == Ids{a, b, top, sign, other, special, last}));
    const KUID single[]{b};
    assert(db.Replace(negative, single) && db.Replace(earlier, single));
    assert(db.Reverse(b, out, true) && out == Ids{first});
    assert(db.Reverse(b, out) && (out == Ids{earlier, first, negative}));
    assert(db.ReverseRange(c, a, out) && out.empty());
    assert(db.ReverseRange(top, sign, out) && out == Ids{first});
    // SQLite shifts a signed integer. Equal endpoints bypass the shift at 474EC2.
    assert(db.ReverseRange(sign, {3, 5, 127}, out) && out.empty());
    assert(db.ReverseRange(sign, sign, out) && out == Ids{first});
    assert(db.ReverseRange({-4, 17, 0}, special, out) && out.empty());
    assert(db.ReverseRange(special, {-4, 17, 2}, out) && out == Ids{first});
    const KUID gaps[]{a, c, other, last};
    assert(db.ReverseRanges(gaps, out) && (out == Ids{earlier, first, negative}));
    assert(db.ReverseRanges(gaps, out, true) && out == Ids{first});
    assert(db.Replace(first, {}) && db.Forward(first, out) && out.empty());
    assert(db.Reverse(b, out) && (out == Ids{earlier, negative}));
    db.Close();
    assert(!db.Reverse(b, out) && out.empty());
}

void Writes(const std::string& path)
{
    constexpr KUID parent{0, 3, 0};
    const KUID ids[]{{0, 1, 0}, {0, 1, 0}, {0, 8, 1}, {-1, -1, 127}};
    DependencyDatabase db;
    assert(db.Open(path.c_str()) && db.Replace(parent, ids));
    db.Close();
    {
        Direct raw(path);
        assert(raw.Scalar("SELECT Version FROM TADDatabaseVersion") == 2);
        assert(raw.Scalar("SELECT COUNT(*) FROM sqlite_master WHERE type='index' AND tbl_name='Dependencies'") == 3);
        assert(raw.Scalar("SELECT COUNT(*) FROM Dependencies WHERE Parent=3") == 6);
        assert(raw.Scalar("SELECT COUNT(*) FROM Dependencies WHERE Dependency=144115188075855880 AND DependencyBase=8") == 2);
        assert(raw.Scalar("SELECT COUNT(*) FROM Dependencies WHERE Dependency=-1 AND DependencyBase=-1") == 2);
        raw.Exec("CREATE TRIGGER reject9 BEFORE INSERT ON Dependencies WHEN NEW.Dependency=9 "
                 "BEGIN SELECT RAISE(FAIL,'rejected'); END;"
                 "CREATE TRIGGER rollback10 BEFORE INSERT ON Dependencies WHEN NEW.Dependency=10 "
                 "AND EXISTS(SELECT 1 FROM Dependencies WHERE Dependency=7) "
                 "BEGIN SELECT RAISE(ROLLBACK,'rolled back'); END");
    }
    assert(db.Open(path.c_str()));
    const KUID edges[]{{0, 7, 0}, {0, 9, 0}, {0, 11, 0}};
    constexpr KUID other{0, 4, 0};
    const KUID shared[]{ids[0]};
    assert(db.Replace(other, shared));
    const DependencyDatabase::Update package[]{{parent, {edges[0]}}, {other, {edges[1], edges[2]}}};
    assert(db.ReplacePackage(package) == DependencyDatabase::PackageResult::Failed);
    // After rollback, a repeated step would now accept 10 (7 is gone), and 11 would commit too.
    const KUID rollback[]{edges[0], {0, 10, 0}, edges[2]};
    const DependencyDatabase::Update aborted[]{{parent, {edges[0]}}, {other, {rollback[1], edges[2]}}};
    assert(db.ReplacePackage(aborted) == DependencyDatabase::PackageResult::Failed);
    assert(!db.Replace(parent, rollback));
    db.Close();
    assert(db.Open(path.c_str()));
    Ids out;
    assert(db.Forward(parent, out) && (out == Ids{ids[0], ids[2], ids[3]}));
    assert(db.Forward(other, out) && out == Ids{ids[0]});
    assert(db.Reverse(ids[0], out, true) && out == Ids{parent});
    assert(!db.Replace(parent, edges));
    db.Close();
    assert(db.Open(path.c_str()));
    assert(db.Forward(parent, out) && (out == Ids{edges[0], edges[2]}));
}

void Reopen(const std::string& path);

void Wal(const std::string& path)
{
    DependencyDatabase db;
    const KUID edges[]{{0, 9, 0}};
    assert(db.Open(path.c_str()) && db.Replace({0, 7, 0}, edges));
    {
        Direct other(path);
        assert(sqlite3_exec(other.db, "SELECT * FROM Dependencies", nullptr, nullptr, nullptr) == SQLITE_BUSY);
        DependencyDatabase blocked;
        Error error;
        assert(!blocked.Open(path.c_str(), &error) && error == Error::Statement);
    }
    db.Close();

    Direct writer(path), reader(path);
    reader.Exec("BEGIN");
    assert(reader.Scalar("SELECT COUNT(*) FROM Dependencies") == 2);
    // The existing WAL can be read, but EXCLUSIVE cannot upgrade to a writer.
    assert(db.Open(path.c_str()));
    assert(!db.Replace({0, 7, 0}, {}));
    const DependencyDatabase::Update clear[]{{{0, 7, 0}, {}}};
    assert(db.ReplacePackage(clear) == DependencyDatabase::PackageResult::Failed);
    db.Close();
    // Keep an old snapshot pinned while committing rows out of KUID order.
    writer.Exec("INSERT INTO Dependencies VALUES(7,1,1); INSERT INTO Dependencies VALUES(2,9,9)");
    assert(reader.Scalar("SELECT COUNT(*) FROM Dependencies") == 2);
    int frames, copied;
    assert(sqlite3_wal_checkpoint_v2(writer.db, "main", SQLITE_CHECKPOINT_FULL, &frames, &copied) == SQLITE_BUSY);
    assert(frames > copied && copied >= 0);
    Reopen(path);  // New connections see the committed WAL frames even before a full checkpoint.
    reader.Exec("COMMIT");
    assert(sqlite3_wal_checkpoint_v2(writer.db, "main", SQLITE_CHECKPOINT_FULL, &frames, &copied) == SQLITE_OK);
    assert(frames > 0 && frames == copied);
    assert(reader.Scalar("SELECT COUNT(*) FROM Dependencies") == 4);
    std::printf("WAL: busy, then checkpointed %d/%d frames\n", copied, frames);
}

void Reopen(const std::string& path)
{
    constexpr KUID first{0, 7, 0}, second{0, 2, 0}, nine{0, 9, 0}, one{0, 1, 0};
    DependencyDatabase db;
    Ids out;
    assert(db.Open(path.c_str()));
    assert(db.Forward(first, out, true) && out == Ids{nine});
    assert(db.Forward(first, out) && (out == Ids{one, nine}));
    assert(db.Reverse(nine, out, true) && out == Ids{first});
    assert(db.Reverse(nine, out) && (out == Ids{second, first}));
    assert(db.ReverseRange(nine, {0, 9, 1}, out, true) && out == Ids{first});
    assert(db.ReverseRange(nine, {0, 9, 1}, out) && (out == Ids{second, first}));
}

void Rejected(const fs::path& root)
{
    DependencyDatabase db;
    Error error;
    assert(!db.Open(Utf8(root / "absent" / "new.sql").c_str(), &error) && error == Error::Connection);
    assert(db.Open(":memory:"));
    const auto damaged = root / "damaged.sql";
    const std::string garbage(512, '!');
    std::ofstream(damaged, std::ios::binary) << garbage;
    assert(!db.Open(Utf8(damaged).c_str(), &error) && error == Error::Statement);
    Ids out;
    assert(!db.Forward({0, 3, 0}, out));
    std::string bytes;
    assert(std::getline(std::ifstream(damaged, std::ios::binary), bytes) && bytes == garbage);

    const auto path = Utf8(root / "unreadable-version.sql");
    {
        Direct raw(path);
        raw.Exec("CREATE TABLE Dependencies (Parent BIGINT, Dependency BIGINT);"
                 "INSERT INTO Dependencies VALUES(3, -9223372036854775807 - 1);"
                 "CREATE VIEW TADDatabaseVersion AS SELECT abs(Dependency) AS Version FROM Dependencies");
    }
    // The version query prepares, but abs(INT64_MIN) fails at step. Do not attempt v1 recovery.
    assert(!db.Open(path.c_str(), &error) && error == Error::Statement);
}

void Migration(const fs::path& root)
{
    const auto path = Utf8(root / "legacy.sql");
    {
        Direct raw(path);
        raw.Exec("CREATE TABLE Dependencies (Parent BIGINT, Dependency BIGINT);"
                 "INSERT INTO Dependencies VALUES(3, 17)");
    }
    DependencyDatabase db;
    Error error;
    assert(!db.Open(path.c_str(), &error) && error == Error::RecreateRequired);
    {
        Direct raw(path);
        raw.Exec("CREATE TABLE TADDatabaseVersion (Version INT); INSERT INTO TADDatabaseVersion VALUES(1)");
    }
    assert(!db.Open(path.c_str(), &error) && error == Error::RecreateRequired);
    {
        Direct raw(path);
        assert(raw.Scalar("SELECT Version FROM TADDatabaseVersion") == 1);
        // A two-column insert proves that the failed ALTER/backfill was rolled back.
        raw.Exec("INSERT INTO Dependencies VALUES(4, 18);");
        // Let the literal at 5CD600 prepare but fail while executing the backfill.
        raw.Exec("CREATE TABLE DRMDatabaseVersion (Dependency BIGINT, DependencyBase BIGINT);"
                 "INSERT INTO DRMDatabaseVersion VALUES(17, NULL);"
                 "CREATE TRIGGER reject_update BEFORE UPDATE ON DRMDatabaseVersion "
                 "BEGIN SELECT RAISE(FAIL,'rejected'); END");
    }
    assert(!db.Open(path.c_str(), &error) && error == Error::Statement);
    {
        Direct raw(path);
        // ROLLBACK also undoes ALTER. Ignoring the step error as at 5902BA
        // would misclassify the subsequent index prepare as RecreateRequired.
        raw.Exec("INSERT INTO Dependencies VALUES(6, 20); DROP TRIGGER reject_update;"
                 "CREATE TRIGGER reject_update BEFORE UPDATE ON DRMDatabaseVersion "
                 "BEGIN SELECT RAISE(ROLLBACK,'rejected'); END");
    }
    assert(!db.Open(path.c_str(), &error) && error == Error::Statement);
    {
        Direct raw(path);
        raw.Exec("INSERT INTO Dependencies VALUES(5, 19); DROP TRIGGER reject_update");
        // The duplicate CREATE at 47459A is still sticky. Do not let a later rollback
        // leave the version UPDATE running outside the migration transaction.
        raw.Exec("CREATE TRIGGER reject_insert BEFORE INSERT ON TADDatabaseVersion "
                 "BEGIN SELECT RAISE(ROLLBACK,'rejected'); END");
    }
    assert(!db.Open(path.c_str(), &error) && error == Error::Statement);
    {
        Direct raw(path);
        assert(raw.Scalar("SELECT COUNT(*) FROM TADDatabaseVersion") == 1);
        assert(raw.Scalar("SELECT Version FROM TADDatabaseVersion") == 1);
        assert(raw.Scalar("SELECT COUNT(*) FROM DRMDatabaseVersion WHERE DependencyBase IS NULL") == 1);
        raw.Exec("DROP TRIGGER reject_insert; DELETE FROM TADDatabaseVersion");
    }
    assert(!db.Open(path.c_str(), &error) && error == Error::Statement);
    Direct(path).Exec("INSERT INTO TADDatabaseVersion VALUES(-1)");
    assert(!db.Open(path.c_str(), &error) && error == Error::Statement);
    Direct(path).Exec("UPDATE TADDatabaseVersion SET Version=0");
    assert(!db.Open(path.c_str(), &error) && error == Error::RecreateRequired);
    // A claimed v2 with no DependencyBase fails preparation, not the version gate.
    Direct(path).Exec("UPDATE TADDatabaseVersion SET Version=2");
    assert(!db.Open(path.c_str(), &error) && error == Error::Statement);
    {
        Direct raw(path);
        raw.Exec("UPDATE TADDatabaseVersion SET Version=3");
    }
    assert(!db.Open(path.c_str(), &error) && error == Error::RecreateRequired);
    assert(db.Open(Utf8(root / "replacement.sql").c_str(), &error) && error == Error::None);
    Ids out;
    assert(db.Forward({0, 3, 0}, out) && out.empty());
    Direct original(path);
    assert(original.Scalar("SELECT Dependency FROM Dependencies WHERE Parent=3") == 17);
    assert(original.Scalar("SELECT Version FROM TADDatabaseVersion") == 3);
}

void Snapshot(const fs::path& source, const fs::path& target)
{
    assert(fs::copy_file(source, target));
    for (auto suffix : {"-wal", "-shm", "-journal"}) {
        const auto sidecar = fs::path(source) += suffix;
        if (fs::exists(sidecar)) assert(fs::copy_file(sidecar, fs::path(target) += suffix));
    }
    const auto path = Utf8(target);
    sqlite3_int64 parent, dependency, base;
    Ids children, parents, range;
    {
        Direct raw(path);
        parent = raw.Scalar("SELECT (SELECT Parent FROM Dependencies ORDER BY rowid LIMIT 1)");
        dependency = raw.Scalar("SELECT (SELECT Dependency FROM Dependencies ORDER BY rowid LIMIT 1)");
        base = raw.Scalar("SELECT (SELECT DependencyBase FROM Dependencies WHERE "
                          "DependencyBase >= 0 AND DependencyBase < 72057594037927936 ORDER BY rowid LIMIT 1)");
        children = raw.Rows("SELECT DISTINCT Dependency FROM Dependencies WHERE Parent=?", parent);
        parents = raw.Rows("SELECT DISTINCT Parent FROM Dependencies WHERE Dependency=?", dependency);
        range = raw.Rows("SELECT DISTINCT Parent FROM Dependencies WHERE DependencyBase=? AND Dependency>=0", base);
    }
    DependencyDatabase db;
    assert(db.Open(path.c_str()));
    Ids out;
    assert(db.Forward(Decode(parent), out) && out == children);
    assert(db.Reverse(Decode(dependency), out) && out == parents);
    KUID high = Decode(base);
    high.revision = 127;
    assert(db.ReverseRange(Decode(base), high, out) && out == range);
    std::printf("Private snapshot: %zu forward, %zu reverse, %zu in range\n", children.size(), parents.size(), range.size());
}
}  // namespace

int main(int argc, char** argv)
{
    const bool write = argc == 3 && std::strcmp(argv[1], "--write") == 0;
    const bool reopen = argc == 3 && std::strcmp(argv[1], "--reopen") == 0;
    assert(argc <= 2 || write || reopen);
    static_assert(SQLITE_VERSION_NUMBER == 3007010 || SQLITE_VERSION_NUMBER == 3055000);
    const char* source = SQLITE_VERSION_NUMBER == 3007010
        ? "2012-01-16 13:28:40 ebd01a8deffb5024a5d7494eef800d2366d97204"
        : "2026-12-07 14:18:39 c63252be05c68d554991a6c822b67595ea358916c16f2c27d1c611000e56a985";
    assert(sqlite3_libversion_number() == SQLITE_VERSION_NUMBER);
    assert(std::strcmp(sqlite3_sourceid(), source) == 0);
    std::printf("SQLite %s: %s\n", SQLITE_VERSION, source);
    assert(sqlite3_compileoption_used("TEMP_STORE=1") && sqlite3_threadsafe() == 1);
    Queries();
    const auto serial = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto root = fs::temp_directory_path() / ("diff_dependencies_" + std::to_string(serial));
    assert(fs::create_directory(root));
    Writes(Utf8(root / "new.sql"));
    Rejected(root);
    Migration(root);
    const auto wal = root / "wal.sql";
    Wal(Utf8(wal));
    Reopen(Utf8(wal));
    if (write) assert(fs::copy_file(wal, argv[2]));
    if (reopen) {
        const auto copy = root / "reopen.sql";
        assert(fs::copy_file(argv[2], copy));
        Reopen(Utf8(copy));
    }
    if (argc == 2) Snapshot(argv[1], root / "copy.sql");
    fs::remove_all(root);
    std::puts("Dependency database: OK");
}
