#ifndef ATTENDANCESYSTEM_H
#define ATTENDANCESYSTEM_H

#include <mutex>
#include <string>
#include "sqlite3.h"
#include "User.h"
#include "AcademicCalendar.h"
#include "CampusBoundary.h"
#include "httplib.h"

class AttendanceSystem {
private:
    sqlite3* db = nullptr;
    bool isDatabaseInitialized = false;
    mutable std::mutex dbMutex;  // Changed to mutable to allow locking in const methods
    std::mutex mutex;
    AcademicCalendar calendar;
    CampusBoundary boundary;
    httplib::Server mobileServer;
    std::thread serverThread;
    std::thread syncThread;
    bool running = true;
    bool offlineMode = false;

    void initializeDatabase();
    void setupMobileBridge();
    void runServer();
    void periodicSync();
    void syncOfflineRecords();

public:
    AttendanceSystem();
    ~AttendanceSystem();
    User* login(const std::string& phone, const std::string& password);
    std::pair<double, double> getIPLocation();
    std::pair<double, double> getRealGPS();
    bool markAttendance(User* user, double lat, double lon);
    void sendSMS(const std::string& phone, const std::string& message);
    std::string getReports(int userId) const;
    void setOfflineMode(bool mode);
    void addExtraClass(const std::string& date);
    const AcademicCalendar& getCalendar() const { return calendar; }
    const CampusBoundary& getBoundary() const { return boundary; }
    std::mutex& getMutex() { return mutex; }
    std::string getAttendanceAnalytics(int userId, const std::string& startDate, const std::string& endDate) const;
};

#endif