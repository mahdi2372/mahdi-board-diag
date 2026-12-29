#include "core/Logger.hpp"

#include <chrono>
#include <ctime>
#include <iomanip>
#include <sstream>

namespace mahdi::core {

namespace {
std::string CurrentUtcIso() {
    const auto now = std::chrono::system_clock::now();
    const auto t = std::chrono::system_clock::to_time_t(now);
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()) % 1000;
    std::tm utc_tm{};
    gmtime_s(&utc_tm, &t);
    std::ostringstream oss;
    oss << std::put_time(&utc_tm, "%Y-%m-%dT%H:%M:%S")
        << '.' << std::setw(3) << std::setfill('0') << ms.count() << 'Z';
    return oss.str();
}

const char* LevelText(LogLevel lvl) noexcept {
    switch (lvl) {
    case LogLevel::Debug:  return "DEBUG";
    case LogLevel::Info:   return "INFO";
    case LogLevel::Warn:   return "WARN";
    case LogLevel::Error:  return "ERROR";
    case LogLevel::Safety: return "SAFETY";
    }
    return "INFO";
}
} // namespace

Logger& Logger::Instance() {
    static Logger instance;
    return instance;
}

Logger::~Logger() {
    Shutdown();
}

void Logger::Initialize(const std::filesystem::path& log_dir) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::error_code ec;
    std::filesystem::create_directories(log_dir, ec);
    log_file_path_ = log_dir / "mahdi_board_diag.log";
    if (file_stream_.is_open()) {
        file_stream_.close();
    }
    file_stream_.open(log_file_path_, std::ios::app | std::ios::out);
}

void Logger::Shutdown() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (file_stream_.is_open()) {
        file_stream_.flush();
        file_stream_.close();
    }
}

void Logger::Log(LogLevel level, const std::string& category, const std::string& message) {
    LogEntry entry{CurrentUtcIso(), level, category, message};
    std::lock_guard<std::mutex> lock(mutex_);
    recent_.push_back(entry);
    while (recent_.size() > kMaxRecent) {
        recent_.pop_front();
    }
    if (file_stream_.is_open()) {
        file_stream_ << '[' << entry.timestamp_utc << "] ["
                     << LevelText(level) << "] [" << category << "] "
                     << message << '\n';
        if (level == LogLevel::Error || level == LogLevel::Safety) {
            file_stream_.flush();
        }
    }
}

std::vector<LogEntry> Logger::SnapshotRecent(size_t max_entries) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (recent_.size() <= max_entries) {
        return {recent_.begin(), recent_.end()};
    }
    const auto start = recent_.end() - static_cast<std::ptrdiff_t>(max_entries);
    return {start, recent_.end()};
}

void Logger::ClearRecent() {
    std::lock_guard<std::mutex> lock(mutex_);
    recent_.clear();
}

std::filesystem::path Logger::LogFilePath() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return log_file_path_;
}

} // namespace mahdi::core
