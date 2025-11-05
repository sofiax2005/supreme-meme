#include "User.h"
#include <iostream>
#include <sstream>
#include <boost/property_tree/ptree.hpp>
#include "AcademicCalendar.h"
#include "CampusBoundary.h"

using ptree = boost::property_tree::ptree;

User::User(int id, const std::string& n, const std::string& r, const std::string& p) 
    : id_(id), name_(n), role_(r), phone_(p) {}

Student::Student(int id, const std::string& n, const std::string& p) 
    : User(id, n, "Student", p) {}

Teacher::Teacher(int id, const std::string& n, const std::string& p) 
    : User(id, n, "Teacher", p) {}

bool User::canAddExtraClass() const {
    return false;
}

bool Student::canAddExtraClass() const {
    return false;
}

bool Teacher::canAddExtraClass() const {
    return true;
}

void Teacher::addExtraClass(AcademicCalendar& cal, const std::string& date) {
    cal.addExtraClass(date);
    std::cout << "Teacher " << name_ << " added extra class on " << date << std::endl;
}

void Student::markAttendance(double lat, double lon, const AcademicCalendar& cal, 
                            const std::string& date, const CampusBoundary& boundary) {
    if (boundary.isWithinBounds(lat, lon) && cal.isActiveSession(date)) {
        std::cout << "Student " << name_ << " marked attendance at " << lat << "," << lon 
                  << " on " << date << std::endl;
    } else {
        std::cout << "Student " << name_ << " attendance not marked: invalid location or session" << std::endl;
    }
}

ptree Student::generateReport() const {
    ptree report;
    report.put("userId", id_);
    report.put("name", name_);
    report.put("role", role_);
    report.put("status", "Active");
    return report;
}

void Teacher::markAttendance(double lat, double lon, const AcademicCalendar& cal, 
                            const std::string& date, const CampusBoundary& boundary) {
    if (boundary.isWithinBounds(lat, lon) && cal.isActiveSession(date)) {
        std::cout << "Teacher " << name_ << " marked attendance at " << lat << "," << lon 
                  << " on " << date << std::endl;
    } else {
        std::cout << "Teacher " << name_ << " attendance not marked: invalid location or session" << std::endl;
    }
}

ptree Teacher::generateReport() const {
    ptree report;
    report.put("userId", id_);
    report.put("name", name_);
    report.put("role", role_);
    report.put("status", "Active");
    return report;
}