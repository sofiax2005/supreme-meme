#ifndef UTILITIES_H
#define UTILITIES_H

#include <chrono>
#include <sstream>
#include <iomanip>

inline std::string getTimestamp() {
    auto now = std::chrono::system_clock::now();
    auto timeT = std::chrono::system_clock::to_time_t(now);
    std::tm* local = std::localtime(&timeT);
    std::ostringstream oss;
    oss << std::put_time(local, "%Y-%m-%d %H:%M:%S");
    return oss.str();
}

#endif