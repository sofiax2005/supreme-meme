#include <iostream>
#include "AttendanceSystem.h"

int main() {
    AttendanceSystem system;

    // Initial login attempt (Student)
    User* user = system.login("+1234567890", "studentpass");  // Student phone
    if (user) {
        std::cout << "Login successful for Student" << std::endl;
        // Example: Mark attendance
        system.markAttendance(user, 20.0, 85.0); // Example coordinates
        delete user;
    } else {
        std::cout << "Login failed for Student" << std::endl;
    }

    // Second login attempt (Teacher)
    User* user2 = system.login("+0987654321", "teacherpass");  // Teacher phone
    if (user2) {
        std::cout << "Login successful for Teacher" << std::endl;
        system.addExtraClass("2025-10-15"); // Example extra class
        delete user2;
    } else {
        std::cout << "Login failed for Teacher" << std::endl;
    }

    // Fetch reports
    std::string reports = system.getReports(1); // Reports for userId 1
    std::cout << "Reports:\n" << reports << std::endl;

    return 0;
}