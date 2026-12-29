#include "db/DatabaseManager.hpp"
#include "db/SchemaSql.hpp"
#include "core/Logger.hpp"

#include <sqlite3.h>

namespace mahdi::db {

DatabaseManager::~DatabaseManager() {
    Close();
}

bool DatabaseManager::Open(const std::filesystem::path& db_path) {
    Close();
    std::lock_guard<std::mutex> lock(mutex_);

    if (db_path != ":memory:" && db_path.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories(db_path.parent_path(), ec);
    }

    const std::string utf8_path = db_path.u8string();
    sqlite3* handle = nullptr;
    const int rc = sqlite3_open_v2(
        utf8_path.c_str(),
        &handle,
        SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX,
        nullptr);

    if (rc != SQLITE_OK || !handle) {
        last_error_ = handle ? sqlite3_errmsg(handle) : "sqlite3_open_v2 failed";
        if (handle) sqlite3_close(handle);
        return false;
    }

    sqlite3_busy_timeout(handle, 3000);

    char* err = nullptr;
    if (sqlite3_exec(handle, "PRAGMA journal_mode=WAL; PRAGMA foreign_keys=ON;", nullptr, nullptr, &err) != SQLITE_OK) {
        last_error_ = err ? err : "PRAGMA setup failed";
        if (err) sqlite3_free(err);
        sqlite3_close(handle);
        return false;
    }

    if (sqlite3_exec(handle, kInitialSchemaSql, nullptr, nullptr, &err) != SQLITE_OK) {
        last_error_ = err ? err : "Schema migration failed";
        if (err) sqlite3_free(err);
        sqlite3_close(handle);
        return false;
    }

    db_ = handle;
    db_path_ = db_path;
    last_error_.clear();
    core::Logger::Instance().Log(core::LogLevel::Info, "SQLite", "Opened database: " + utf8_path);
    return true;
}

void DatabaseManager::Close() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (db_) {
        sqlite3_close_v2(db_);
        db_ = nullptr;
    }
}

bool DatabaseManager::IsOpen() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return db_ != nullptr;
}

bool DatabaseManager::Execute(const std::string& sql) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!db_) {
        last_error_ = "Database not open.";
        return false;
    }
    char* err = nullptr;
    if (sqlite3_exec(db_, sql.c_str(), nullptr, nullptr, &err) != SQLITE_OK) {
        last_error_ = err ? err : "SQL error";
        if (err) sqlite3_free(err);
        return false;
    }
    return true;
}

bool DatabaseManager::BackupTo(const std::filesystem::path& dest_path) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!db_) return false;
    sqlite3* dest = nullptr;
    if (sqlite3_open(dest_path.u8string().c_str(), &dest) != SQLITE_OK || !dest) {
        if (dest) sqlite3_close(dest);
        return false;
    }
    sqlite3_backup* backup = sqlite3_backup_init(dest, "main", db_, "main");
    bool ok = false;
    if (backup) {
        sqlite3_backup_step(backup, -1);
        sqlite3_backup_finish(backup);
        ok = (sqlite3_errcode(dest) == SQLITE_OK);
    }
    sqlite3_close(dest);
    return ok;
}

std::string DatabaseManager::LastError() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return last_error_;
}

} // namespace mahdi::db
