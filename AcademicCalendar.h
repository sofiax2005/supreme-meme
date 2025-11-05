#ifndef ACADEMICCALENDAR_H
#define ACADEMICCALENDAR_H

#include <string>
#include <set>
#include <chrono>

class AcademicCalendar {
private:
    std::set<std::string> workingDays;
    std::set<std::string> holidays;
    std::set<std::string> extraClasses;

public:
    AcademicCalendar();
    ~AcademicCalendar() = default;
    bool isActiveSession(const std::string& date) const;
    void addWorkingDay(const std::string& date);
    void addHoliday(const std::string& date);
    void addExtraClass(const std::string& date);
    std::string getAnalytics(int userId, const std::string& startDate, const std::string& endDate) const;
    bool isValidDate(const std::string& date) const;
};

#endif