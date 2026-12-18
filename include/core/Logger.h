#pragma once

#include <deque>
#include <fstream>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

namespace core
{
    enum class LogLevel
    {
        Debug,
        Info,
        Warn,
        Error,
    };

    struct LogEntry
    {
        LogLevel level;
        std::string message;
    };

    class Logger
    {
    public:
        static Logger& Instance();

        void Log(LogLevel level, const char* className, const char* methodName, const std::string& message);

        void GetLogRingSnapshot(std::vector<LogEntry>& outEntries);
        void PushLogObserver(std::function<void(const LogEntry&)> callback);
        void Clear();

    private:
        Logger();
        ~Logger();

        Logger(const Logger&) = delete;
        Logger& operator=(const Logger&) = delete;

        std::string BuildTimestamp() const;

    private:
        mutable std::mutex mutex_{};
        std::ofstream file_{};
        std::deque<LogEntry> ring_{};
        static constexpr size_t kRingCapacity = 2048;
        std::function<void(const LogEntry&)> observer_;
    };
}

#define LOG_DEBUG(className, methodName, message) ::core::Logger::Instance().Log(::core::LogLevel::Debug, (className), (methodName), (message))
#define LOG_INFO(className, methodName, message) ::core::Logger::Instance().Log(::core::LogLevel::Info, (className), (methodName), (message))
#define LOG_WARN(className, methodName, message) ::core::Logger::Instance().Log(::core::LogLevel::Warn, (className), (methodName), (message))
#define LOG_ERROR(className, methodName, message) ::core::Logger::Instance().Log(::core::LogLevel::Error, (className), (methodName), (message))

#define LOG_METHOD(className, methodName) LOG_DEBUG((className), (methodName), "enter")
