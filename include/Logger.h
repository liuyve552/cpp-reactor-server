#pragma once

#include <mutex>
#include <string>

enum class LogLevel {
    DEBUG,
    INFO,
    WARN,
    ERROR
};

class Logger {
public:
    static Logger& instance();

    void setLevel(LogLevel level);
    void log(LogLevel level, const std::string& message);

private:
    Logger() = default;

    std::mutex mutex_;
    LogLevel level_ = LogLevel::INFO;
};

#define LOG_DEBUG(msg) Logger::instance().log(LogLevel::DEBUG, (msg))
#define LOG_INFO(msg)  Logger::instance().log(LogLevel::INFO,  (msg))
#define LOG_WARN(msg)  Logger::instance().log(LogLevel::WARN,  (msg))
#define LOG_ERROR(msg) Logger::instance().log(LogLevel::ERROR, (msg))

