#include "AcademicCalendar.h"
#include "Utilities.h"  // Include the new header
#include <iostream>     // Added to provide std::cout

AcademicCalendar::AcademicCalendar() {
    // Initialize with some default dates if needed
}

bool AcademicCalendar::isValidDate(const std::string& date) const {
    std::cout << "[" << getTimestamp() << "] Validating date: " << date << "\n";
    if (date.length() != 10 || date[4] != '-' || date[7] != '-') {
        std::cout << "[" << getTimestamp() << "] Invalid format: " << date << "\n";
        return false;
    }
    int year, month, day;
    std::stringstream ss(date);
    char dash;
    ss >> year >> dash >> month >> dash >> day;
    if (ss.fail() || month < 1 || month > 12 || day < 1 || day > 31) {
        std::cout << "[" << getTimestamp() << "] Invalid range: " << date << "\n";
        return false;
    }
    auto now = std::chrono::system_clock::now();
    auto nowTimeT = std::chrono::system_clock::to_time_t(now);
    std::tm* nowTm = std::localtime(&nowTimeT);
    if (year < 1900 + nowTm->tm_year || (year == 1900 + nowTm->tm_year && (month < nowTm->tm_mon + 1 || (month == nowTm->tm_mon + 1 && day <= nowTm->tm_mday)))) {
        std::cout << "[" << getTimestamp() << "] Date in past: " << date << "\n";
        return false;
    }
    if (year < 1900 + nowTm->tm_year || 
    (year == 1900 + nowTm->tm_year && month < nowTm->tm_mon + 1) ||
    (year == 1900 + nowTm->tm_year && month == nowTm->tm_mon + 1 && day < nowTm->tm_mday)) {
    std::cout << "[" << getTimestamp() << "] Date in past: " << date << "\n";
    return false;
}
    std::cout << "[" << getTimestamp() << "] Date validated: " << date << "\n";
    return true;
}

bool AcademicCalendar::isActiveSession(const std::string& date) const {
    std::cout << "[" << getTimestamp() << "] Checking if " << date << " is an active session...\n";
    if (!isValidDate(date)) {
        std::cout << "[" << getTimestamp() << "] Invalid date, not an active session: " << date << "\n";
        return false;
    }
    if (holidays.find(date) != holidays.end()) {
        std::cout << "[" << getTimestamp() << "] " << date << " is a holiday, not an active session.\n";
        return false;
    }
    bool isActive = (workingDays.find(date) != workingDays.end() || extraClasses.find(date) != extraClasses.end());
    std::cout << "[" << getTimestamp() << "] " << date << " is" << (isActive ? "" : " not") << " an active session.\n";
    return isActive;
}

void AcademicCalendar::addWorkingDay(const std::string& date) {
    std::cout << "[" << getTimestamp() << "] Attempting to add working day: " << date << "\n";
    if (isValidDate(date)) {
        workingDays.insert(date);
        std::cout << "[" << getTimestamp() << "] Added working day: " << date << "\n";
    }
}

void AcademicCalendar::addHoliday(const std::string& date) {
    std::cout << "[" << getTimestamp() << "] Attempting to add holiday: " << date << "\n";
    if (isValidDate(date)) {
        holidays.insert(date);
        std::cout << "[" << getTimestamp() << "] Added holiday: " << date << "\n";
    }
}

void AcademicCalendar::addExtraClass(const std::string& date) {
    std::cout << "[" << getTimestamp() << "] Attempting to add extra class: " << date << "\n";
    if (isValidDate(date)) {
        extraClasses.insert(date);
        std::cout << "[" << getTimestamp() << "] Added extra class: " << date << "\n";
    }
}

std::string AcademicCalendar::getAnalytics(int userId, const std::string& startDate, const std::string& endDate) const {
    std::cout << "[" << getTimestamp() << "] Generating analytics for userId " << userId << " from " << startDate << " to " << endDate << "...\n";
    if (!isValidDate(startDate) || !isValidDate(endDate) || startDate > endDate) {
        std::cout << "[" << getTimestamp() << "] Invalid date range for analytics.\n";
        return "Invalid date range";
    }

    // Simulated attendance data (to be replaced with AttendanceSystem query)
    std::set<std::string> attendedDates = {"2025-10-14", "2025-10-15"}; // Example
    int totalSessions = 0, attendedSessions = 0;
    std::string current = startDate;
    while (current <= endDate) {
        if (isActiveSession(current)) totalSessions++;
        if (attendedDates.find(current) != attendedDates.end()) attendedSessions++;
        // Simplified date increment (assumes no month/year overflow for brevity)
        std::stringstream ss(current);
        int year, month, day;
        char dash;
        ss >> year >> dash >> month >> dash >> day;
        day++;
        if (day > 31) { month++; day = 1; if (month > 12) { year++; month = 1; } }
        std::stringstream next;
        next << std::setfill('0') << std::setw(4) << year << "-" << std::setfill('0') << std::setw(2) << month << "-" << std::setfill('0') << std::setw(2) << day;
        current = next.str();
    }

    double attendanceRate = (totalSessions > 0) ? (attendedSessions * 100.0 / totalSessions) : 0.0;
    std::stringstream ss;
    ss << "Attendance Analytics for userId " << userId << ":\n"
       << "Total Sessions: " << totalSessions << "\n"
       << "Attended Sessions: " << attendedSessions << "\n"
       << "Attendance Rate: " << std::fixed << std::setprecision(2) << attendanceRate << "%\n";
    std::cout << "[" << getTimestamp() << "] Analytics generated: " << ss.str() << "\n";
    return ss.str();
}