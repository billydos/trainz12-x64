#pragma once

#include "KUID.h"

#include <mutex>
#include <span>
#include <vector>

struct sqlite3;
struct sqlite3_stmt;

namespace Trainz {

class DependencyDatabase {
public:
    enum class OpenError { None, Connection, RecreateRequired, Statement };

    ~DependencyDatabase();
    // UTF-8 path to a disposable, closed copy, a new file, or :memory:.
    // After RecreateRequired, open a separate new file; never remove the input.
    bool Open(const char* privatePath, OpenError* error = nullptr);
    void Close();
    bool IsOpen() const { std::lock_guard lock(mutex); return db != nullptr; }

    // As in 474780, keep successful edges after a failed insert unless SQLite rolled back the savepoint.
    bool Replace(KUID parent, std::span<const KUID> dependencies);

    struct Update { KUID parent; std::vector<KUID> edges; };
    enum class PackageResult { Stored, Failed, RollbackFailed };
    PackageResult ReplacePackage(std::span<const Update> updates);

    // Replace out with a KUID set in unsigned order. firstOnly stops at the first SQL row.
    bool Forward(KUID parent, std::vector<KUID>& out, bool firstOnly = false) const;
    bool Reverse(KUID dependency, std::vector<KUID>& out, bool firstOnly = false) const;
    bool ReverseRange(KUID low, KUID high, std::vector<KUID>& out, bool firstOnly = false) const;
    bool ReverseRanges(std::span<const KUID> sorted, std::vector<KUID>& out, bool firstOnly = false) const;

private:
    enum Statement { Erase, Insert, ByParent, ByDependency, ByRange, Count };
    OpenError Initialize(const char* path);
    void Disconnect();
    bool ReplaceRows(KUID parent, std::span<const KUID> dependencies, bool atomic);
    bool ReadRows(Statement query, KUID low, KUID high, std::vector<KUID>& out, bool firstOnly) const;

    mutable std::mutex mutex;
    sqlite3* db = nullptr;
    sqlite3_stmt* statements[Count]{};
};

}  // namespace Trainz
