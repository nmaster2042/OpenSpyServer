#pragma once

#include <iostream>
#include <iomanip>
#include <chrono>
#include <ctime>
#include <mutex>
#include <sstream>
#include <string>

class Logger {
public:
    static void setTimestampEnabled(bool enabled) {
        timestampEnabled_ = enabled;
    }

    static void info(const std::string& tag, const std::string& msg) {
        log(std::cout, tag, msg);
    }

    static void error(const std::string& tag, const std::string& msg) {
        log(std::cerr, tag, msg);
    }

private:
    static inline bool timestampEnabled_ = true;
    static inline std::mutex logMutex_;

    static void log(std::ostream& out, const std::string& tag, const std::string& msg) {
        std::lock_guard<std::mutex> lock(logMutex_);

        if (timestampEnabled_) {
            auto now = std::chrono::system_clock::now();
            std::time_t now_c = std::chrono::system_clock::to_time_t(now);
            std::tm tm_buf{};
            localtime_r(&now_c, &tm_buf);

            out << "[" << std::put_time(&tm_buf, "%Y-%m-%d %H:%M:%S") << "] ";
        }

        out << "[" << tag << "] " << msg << std::endl;
    }
};
