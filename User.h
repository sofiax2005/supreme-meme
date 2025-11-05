#ifndef USER_H
#define USER_H

#include <string>
#include <boost/property_tree/ptree.hpp>
#include "AcademicCalendar.h"
#include "CampusBoundary.h"

using ptree = boost::property_tree::ptree;

class User {
protected:
    int id_;
    std::string name_;
    std::string role_;
    std::string phone_;

public:
    User(int id, const std::string& n, const std::string& r, const std::string& p);
    virtual ~User() = default;
    virtual bool canAddExtraClass() const;
    virtual void markAttendance(double lat, double lon, const AcademicCalendar& cal, 
                              const std::string& date, const CampusBoundary& boundary) = 0;
    virtual ptree generateReport() const = 0;
    int getId() const { return id_; }
    std::string getRole() const { return role_; }
    std::string getPhone() const { return phone_; }
};

class Student : public User {
public:
    Student(int id, const std::string& n, const std::string& p);
    bool canAddExtraClass() const override;
    void markAttendance(double lat, double lon, const AcademicCalendar& cal, 
                       const std::string& date, const CampusBoundary& boundary) override;
    ptree generateReport() const override;
};

class Teacher : public User {
public:
    Teacher(int id, const std::string& n, const std::string& p);
    bool canAddExtraClass() const override;
    void markAttendance(double lat, double lon, const AcademicCalendar& cal, 
                       const std::string& date, const CampusBoundary& boundary) override;
    void addExtraClass(AcademicCalendar& cal, const std::string& date);
    ptree generateReport() const override;
};

#endif