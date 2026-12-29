#pragma once

#include <filesystem>
#include <mutex>
#include <string>

struct sqlite3;

namespace mahdi::db {

class DatabaseManager {
public:
    DatabaseManager() = default;
    ~DatabaseManager();

    DatabaseManager(const DatabaseManager&) = delete;
    DatabaseManager& operator=(const DatabaseManager&) = delete;

    bool Open(const std::filesystem::path& db_path);
    void Close();
    bool IsOpen() const;

    bool Execute(const std::string& sql);
    bool BackupTo(const std::filesystem::path& dest_path);

    sqlite3* Handle() const { return db_; }
    std::mutex& Mutex() const { return mutex_; }
    std::string LastError() const;
    std::filesystem::path DbPath() const { return db_path_; }

private:
    mutable std::mutex mutex_;
    sqlite3* db_ = nullptr;
    std::filesystem::path db_path_;
    std::string last_error_;
};

} // namespace mahdi::db
