#pragma once

#include <deque>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>

namespace mahdi::core {

enum class LogLevel {
    Debug = 0,
    Info,
    Warn,
    Error,
    Safety
};

struct LogEntry {
    std::string timestamp_utc;
    LogLevel level = LogLevel::Info;
    std::string category;
    std::string message;
};

class Logger {
public:
    static Logger& Instance();

    void Initialize(const std::filesystem::path& log_dir);
    void Shutdown();

    void Log(LogLevel level, const std::string& category, const std::string& message);

    std::vector<LogEntry> SnapshotRecent(size_t max_entries = 500) const;
    void ClearRecent();
    std::filesystem::path LogFilePath() const;

private:
    Logger() = default;
    ~Logger();

    mutable std::mutex mutex_;
    std::ofstream file_stream_;
    std::filesystem::path log_file_path_;
    std::deque<LogEntry> recent_;
    static constexpr size_t kMaxRecent = 2000;
};

} // namespace mahdi::core
