#include "AttendanceSystem.h"
#include "Utilities.h"  // Include the new header
#include <fstream>
#include <random>
#include <iostream>
#include <stdexcept>
#include <chrono>
#include <sstream>
#include <iomanip>
#include "httplib.h"
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <curl/curl.h>
#include <thread>

// Static callback for libcurl
static size_t WriteCallback(void* contents, size_t size, size_t nmemb, std::string* s) {
    size_t newLength = size * nmemb;
    s->append((char*)contents, newLength);
    return newLength;
}

// Helper function to handle response creation (simplified to string)
static void createResponse(const std::string& data, httplib::Response& res) {
    res.set_content(data, "text/plain");
}

// PBKDF2 hash function (bcrypt-like, using OpenSSL) with salt extraction
std::string hashPassword(const std::string& password, const std::string& storedHash = "") {
    unsigned char salt[16];
    if (storedHash.empty()) {
        if (!RAND_bytes(salt, 16)) {
            throw std::runtime_error("Failed to generate salt");
        }
    } else {
        // Extract salt from stored hash (first 32 characters after "$2a$10$" are 16 bytes in hex)
        std::string saltHex = storedHash.substr(7, 32); // 32 hex chars = 16 bytes
        std::cout << "Extracted salt hex: " << saltHex << "\n"; // Debug print
        for (int i = 0; i < 16; ++i) {
            std::stringstream ss;
            ss << std::hex << saltHex.substr(i * 2, 2);
            unsigned int temp;
            ss >> temp;
            salt[i] = static_cast<unsigned char>(temp);
        }
    }
    unsigned char hash[32];
    int iterations = 100000;
    if (PKCS5_PBKDF2_HMAC(password.c_str(), password.length(), salt, 16, iterations, EVP_sha256(), 32, hash) != 1) {
        throw std::runtime_error("Hashing failed");
    }
    std::stringstream ss;
    ss << "$2a$10$";
    for (int i = 0; i < 16; ++i) {
        ss << std::hex << std::setw(2) << std::setfill('0') << (int)salt[i];
    }
    for (int i = 0; i < 32; ++i) {
        ss << std::hex << std::setw(2) << std::setfill('0') << (int)hash[i];
    }
    return ss.str();
}

// Handler for /submit-gps endpoint
static void handleSubmitGps(AttendanceSystem* system, const httplib::Request& req, httplib::Response& res) {
    std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Handling /submit-gps request\n";
    try {
        std::stringstream ss(req.body);
        std::string data((std::istreambuf_iterator<char>(ss)), std::istreambuf_iterator<char>());

        double lat = 0.0, lon = 0.0;
        int userId = 0;
        size_t pos = data.find("userId");
        if (pos != std::string::npos) userId = std::stoi(data.substr(pos + 6));
        pos = data.find("lat");
        if (pos != std::string::npos) lat = std::stod(data.substr(pos + 3));
        pos = data.find("lon");
        if (pos != std::string::npos) lon = std::stod(data.substr(pos + 3));

        if (userId == 0 || lat == 0.0 || lon == 0.0) {
            res.status = 400;
            createResponse("Error: Missing fields", res);
            return;
        }

        User* user = new Student(userId, "MobileUser", "");
        auto now = std::chrono::system_clock::now();
        auto timeT = std::chrono::system_clock::to_time_t(now);
        std::tm* local = std::localtime(&timeT);
        std::ostringstream oss;
        oss << std::put_time(local, "%Y-%m-%d %H:%M:%S");
        std::string timestamp = oss.str();

        if (!system->getBoundary().isWithinBounds(lat, lon)) {
            res.status = 400;
            createResponse("Error: Location mismatch", res);
            delete user;
            return;
        }

        user->markAttendance(lat, lon, system->getCalendar(), timestamp, system->getBoundary());
        {
            std::lock_guard<std::mutex> lock(system->getMutex());
            system->markAttendance(user, lat, lon);
        }

        res.status = 200;
        createResponse("Success", res);
        delete user;
    } catch (const std::exception& e) {
        std::cerr << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] /submit-gps error: " << e.what() << "\n";
        res.status = 500;
        createResponse(std::string("Internal Server Error: ") + e.what(), res);
    }
}

// Handler for /add-extra-class endpoint
static void handleAddExtraClass(AttendanceSystem* system, const httplib::Request& req, httplib::Response& res) {
    std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Handling /add-extra-class request\n";
    try {
        std::stringstream ss(req.body);
        std::string data((std::istreambuf_iterator<char>(ss)), std::istreambuf_iterator<char>());
        size_t pos = data.find("date");
        if (pos == std::string::npos) {
            res.status = 400;
            createResponse("Error: Missing date", res);
            return;
        }
        std::string date = data.substr(pos + 4);
        system->addExtraClass(date);
        res.status = 200;
        createResponse("Success", res);
    } catch (const std::exception& e) {
        std::cerr << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] /add-extra-class error: " << e.what() << "\n";
        res.status = 500;
        createResponse(std::string("Internal Server Error: ") + e.what(), res);
    }
}

void AttendanceSystem::initializeDatabase() {
    std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Initializing database...\n";
    const char* createUsersTableSQL = "CREATE TABLE IF NOT EXISTS users (userId INTEGER PRIMARY KEY, phone TEXT UNIQUE, password TEXT, role TEXT, name TEXT)";
    const char* createAttendanceTableSQL = "CREATE TABLE IF NOT EXISTS attendance (userId INTEGER, timestamp TEXT, lat REAL, lon REAL, role TEXT, synced INTEGER DEFAULT 0)";
    const char* createCalendarTableSQL = "CREATE TABLE IF NOT EXISTS calendar (type TEXT, date TEXT)";
    char* errMsg = nullptr;
    if (sqlite3_exec(db, createUsersTableSQL, nullptr, nullptr, &errMsg) != SQLITE_OK) {
        std::cerr << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] SQL error creating users table: " << errMsg << "\n";
        sqlite3_free(errMsg);
        throw std::runtime_error("Failed to create users table");
    }
    sqlite3_free(errMsg);
    if (sqlite3_exec(db, createAttendanceTableSQL, nullptr, nullptr, &errMsg) != SQLITE_OK) {
        std::cerr << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] SQL error creating attendance table: " << errMsg << "\n";
        sqlite3_free(errMsg);
        throw std::runtime_error("Failed to create attendance table");
    }
    sqlite3_free(errMsg);
    if (sqlite3_exec(db, createCalendarTableSQL, nullptr, nullptr, &errMsg) != SQLITE_OK) {
        std::cerr << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] SQL error creating calendar table: " << errMsg << "\n";
        sqlite3_free(errMsg);
        throw std::runtime_error("Failed to create calendar table");
    }
    sqlite3_free(errMsg);

    std::string hashedStudent = hashPassword("studentpass");
    std::string hashedTeacher = hashPassword("teacherpass");
    const char* insertUserSQL = "INSERT OR IGNORE INTO users (userId, phone, password, role, name) VALUES (1, '+1234567890', ?, 'Student', 'Sophia Student'), (2, '+0987654321', ?, 'Teacher', 'Sophia Teacher')";
    sqlite3_stmt* stmt;
    if (sqlite3_prepare_v2(db, insertUserSQL, -1, &stmt, nullptr) != SQLITE_OK) {
        std::cerr << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Failed to prepare insert statement: " << sqlite3_errmsg(db) << "\n";
        throw std::runtime_error("Failed to prepare insert statement");
    }
    sqlite3_bind_text(stmt, 1, hashedStudent.c_str(), -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, hashedTeacher.c_str(), -1, SQLITE_STATIC);
    if (sqlite3_step(stmt) != SQLITE_DONE) {
        std::cerr << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Insert failed: " << sqlite3_errmsg(db) << "\n";
    }
    sqlite3_finalize(stmt);

    const char* insertCalendarSQL = "INSERT OR IGNORE INTO calendar (type, date) VALUES ('holiday', '2025-10-15'), ('workingDay', '2025-10-14')";
    if (sqlite3_exec(db, insertCalendarSQL, nullptr, nullptr, &errMsg) != SQLITE_OK) {
        std::cerr << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] SQL error inserting calendar data: " << errMsg << "\n";
        sqlite3_free(errMsg);
        throw std::runtime_error("Failed to insert calendar data");
    }
    sqlite3_free(errMsg);
    std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Database initialization complete\n";
}

void AttendanceSystem::setupMobileBridge() {
    std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Setting up mobile bridge...\n";
    serverThread = std::thread(&AttendanceSystem::runServer, this);
}

void AttendanceSystem::runServer() {
    std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Starting server thread...\n";
    mobileServer.set_pre_routing_handler([&](const httplib::Request& req, httplib::Response& res) {
        res.set_header("Access-Control-Allow-Origin", "*");
        res.set_header("Access-Control-Allow-Methods", "POST, GET, OPTIONS");
        res.set_header("Access-Control-Allow-Headers", "Content-Type");
        return httplib::Server::HandlerResponse::Unhandled;
    });

    mobileServer.Post("/submit-gps", [this](const httplib::Request& req, httplib::Response& res) {
        handleSubmitGps(this, req, res);
    });

    mobileServer.Post("/add-extra-class", [this](const httplib::Request& req, httplib::Response& res) {
        handleAddExtraClass(this, req, res);
    });

    std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Mobile GPS bridge listening on port 8080...\n";
    try {
        mobileServer.listen("0.0.0.0", 8080);
    } catch (const std::exception& e) {
        std::cerr << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Server listen error: " << e.what() << "\n";
    }
}

AttendanceSystem::AttendanceSystem() {
    std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Constructing AttendanceSystem...\n";
    try {
        if (sqlite3_open("attendance.db", &db) != SQLITE_OK) {
            std::cerr << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Failed to open database: " << sqlite3_errmsg(db) << "\n";
            throw std::runtime_error("Failed to open DB");
        }
        initializeDatabase();
        isDatabaseInitialized = true;
        std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Database initialized\n";
        setupMobileBridge();
        syncThread = std::thread(&AttendanceSystem::periodicSync, this);
        std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Sync thread started\n";

        std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Loading calendar...\n";
        sqlite3_stmt* stmt;
        std::string sql = "SELECT DISTINCT type, date FROM calendar";
        if (sqlite3_prepare_v2(db, sql.c_str(), -1, &stmt, nullptr) == SQLITE_OK) {
            while (sqlite3_step(stmt) == SQLITE_ROW) {
                std::string type = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
                std::string date = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
                if (type == "holiday") calendar.addHoliday(date);
                else if (type == "workingDay") calendar.addWorkingDay(date);
            }
            sqlite3_finalize(stmt);
        } else {
            std::cerr << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Failed to prepare calendar query: " << sqlite3_errmsg(db) << "\n";
        }
        std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Calendar loading complete\n";
    } catch (const std::exception& e) {
        std::cerr << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Construction error: " << e.what() << "\n";
        throw;
    }
}

AttendanceSystem::~AttendanceSystem() {
    std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Destructing AttendanceSystem...\n";
    try {
        running = false;
        if (syncThread.joinable()) {
            std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Joining sync thread...\n";
            syncThread.join();
        } else {
            std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Sync thread not joinable, detaching\n";
            syncThread.detach();
        }
        if (serverThread.joinable()) {
            std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Stopping server and joining server thread...\n";
            mobileServer.stop();
            serverThread.join();
        }
        if (db) {
            std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Closing database...\n";
            sqlite3_close(db);
            db = nullptr;  // Prevent double close
        }
        std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Destruction complete\n";
    } catch (const std::exception& e) {
        std::cerr << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Destruction error: " << e.what() << "\n";
    }
}

void AttendanceSystem::periodicSync() {
    std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Periodic sync thread running...\n";
    while (running) {
        std::this_thread::sleep_for(std::chrono::seconds(5));
        std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Syncing offline records...\n";
        try {
            syncOfflineRecords();
        } catch (const std::exception& e) {
            std::cerr << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Sync error: " << e.what() << "\n";
        }
    }
    std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Periodic sync thread exiting...\n";
}

void AttendanceSystem::syncOfflineRecords() {
    std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Syncing offline records...\n";
    std::lock_guard<std::mutex> lock(dbMutex);
    sqlite3_stmt* stmt;
    std::string sql = "SELECT userId, timestamp, lat, lon, role FROM attendance WHERE synced = 0";
    if (sqlite3_prepare_v2(db, sql.c_str(), -1, &stmt, nullptr) == SQLITE_OK) {
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            int userId = sqlite3_column_int(stmt, 0);
            const unsigned char* timestampData = sqlite3_column_text(stmt, 1);
            std::string timestamp = (timestampData != nullptr) ? std::string(reinterpret_cast<const char*>(timestampData)) : "NULL";
            double lat = sqlite3_column_double(stmt, 2);
            double lon = sqlite3_column_double(stmt, 3);
            std::string role = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 4));
            std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Syncing record - userId: " << userId << ", time: " << timestamp << ", lat: " << lat << ", lon: " << lon << ", role: " << role << "\n";
            std::string updateSQL = "UPDATE attendance SET synced = 1 WHERE userId = ? AND timestamp = ?";
            sqlite3_stmt* updateStmt;
            if (sqlite3_prepare_v2(db, updateSQL.c_str(), -1, &updateStmt, nullptr) == SQLITE_OK) {
                sqlite3_bind_int(updateStmt, 1, userId);
                sqlite3_bind_text(updateStmt, 2, timestamp.c_str(), -1, SQLITE_STATIC);
                sqlite3_step(updateStmt);
                sqlite3_finalize(updateStmt);
            }
        }
        sqlite3_finalize(stmt);
    } else {
        std::cerr << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Failed to prepare sync query: " << sqlite3_errmsg(db) << "\n";
    }
    std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Offline records sync complete\n";
}

User* AttendanceSystem::login(const std::string& phone, const std::string& password) {
    std::lock_guard<std::mutex> lock(dbMutex);
    std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Attempting login for phone: " << phone << "\n";
    if (!isDatabaseInitialized) {
        std::cerr << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Database not initialized\n";
        return nullptr;
    }
    sqlite3_stmt* stmt = nullptr;
    std::string sql = "SELECT userId, name, role, password FROM users WHERE phone = ?";
    if (sqlite3_prepare_v2(db, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
        std::cerr << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Prepare failed: " << sqlite3_errmsg(db) << "\n";
        return nullptr;
    }

    sqlite3_bind_text(stmt, 1, phone.c_str(), -1, SQLITE_STATIC);
    User* user = nullptr;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        int userId = sqlite3_column_int(stmt, 0);
        std::string name = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
        std::string role = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
        const char* hashed = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 3));
        std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Login data - userId: " << userId << ", role: " << role << ", hashed: " << (hashed ? hashed : "null") << "\n";

        std::string hashedInput = hashPassword(password, std::string(hashed ? hashed : ""));
        std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Input hash: " << hashedInput << "\n";
        if (hashed && hashedInput == std::string(hashed)) {
            if (role == "Student") {
                user = new Student(userId, name, phone);
            } else if (role == "Teacher") {
                user = new Teacher(userId, name, phone);
            }
            std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Login successful for " << role << "\n";
        } else {
            std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Hash mismatch or null hashed value\n";
        }
    } else {
        std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] No user found for phone: " << phone << "\n";
    }
    if (stmt) sqlite3_finalize(stmt);
    return user;
}

std::pair<double, double> AttendanceSystem::getIPLocation() {
    std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Fetching IP location...\n";
    CURL* curl = curl_easy_init();
    std::string readBuffer;
    if (curl) {
        curl_easy_setopt(curl, CURLOPT_URL, "http://ip-api.com/json");
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteCallback);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &readBuffer);
        CURLcode res = curl_easy_perform(curl);
        if (res == CURLE_OK) {
            size_t latPos = readBuffer.find("\"lat\":");
            size_t lonPos = readBuffer.find("\"lon\":");
            double lat = (latPos != std::string::npos) ? std::stod(readBuffer.substr(latPos + 6)) : 0.0;
            double lon = (lonPos != std::string::npos) ? std::stod(readBuffer.substr(lonPos + 6)) : 0.0;
            curl_easy_cleanup(curl);
            std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] IP location fetched: lat=" << lat << ", lon=" << lon << "\n";
            return {lat, lon};
        }
        curl_easy_cleanup(curl);
    }
    std::cerr << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] IP location failed, using fallback\n";
    return {0.0, 0.0};
}

std::pair<double, double> AttendanceSystem::getRealGPS() {
    auto [lat, lon] = getIPLocation();
    if (lat == 0.0 && lon == 0.0) {
        std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] IP location failed, prompting manual input...\n";
        std::cout << "Enter manual latitude: ";
        std::cin >> lat;
        std::cout << "Enter manual longitude: ";
        std::cin >> lon;
        if (std::cin.fail() || lat < -90.0 || lat > 90.0 || lon < -180.0 || lon > 180.0) {
            std::cerr << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Invalid coordinates, using fallback (0.0, 0.0)\n";
            return {0.0, 0.0};
        }
    }
    std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Real GPS set: lat=" << lat << ", lon=" << lon << "\n";
    return {lat, lon};
}

bool AttendanceSystem::markAttendance(User* user, double lat, double lon) {
    std::lock_guard<std::mutex> lock(getMutex());
    std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Marking attendance for userId: " << user->getId() << "\n";
    sqlite3_stmt* stmt;
    std::string sql = "INSERT INTO attendance (userId, timestamp, lat, lon, role, synced) VALUES (?, ?, ?, ?, ?, 0)";
    if (sqlite3_prepare_v2(db, sql.c_str(), -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_int(stmt, 1, user->getId());
        auto now = std::chrono::system_clock::now();
        auto timeT = std::chrono::system_clock::to_time_t(now);
        std::tm* local = std::localtime(&timeT);
        std::ostringstream oss;
        oss << std::put_time(local, "%Y-%m-%d %H:%M:%S"); // Format timestamp
        std::string timestamp = oss.str();
        std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Binding timestamp: " << timestamp << "\n"; // Debug
        sqlite3_bind_text(stmt, 2, timestamp.c_str(), -1, SQLITE_STATIC);
        sqlite3_bind_double(stmt, 3, lat);
        sqlite3_bind_double(stmt, 4, lon);
        sqlite3_bind_text(stmt, 5, user->getRole().c_str(), -1, SQLITE_STATIC);
        bool success = sqlite3_step(stmt) == SQLITE_DONE;
        sqlite3_finalize(stmt);
        if (success) {
            std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Attendance marked successfully\n";
            sendSMS(user->getPhone(), "Attendance marked successfully");
        } else {
            std::cerr << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Failed to mark attendance: " << sqlite3_errmsg(db) << "\n";
        }
        return success;
    }
    std::cerr << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Prepare failed: " << sqlite3_errmsg(db) << "\n";
    return false;
}

void AttendanceSystem::sendSMS(const std::string& phone, const std::string& message) {
    std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Sending SMS to " << phone << ": " << message << "\n";
    CURL* curl = curl_easy_init();
    if (curl) {
        std::string url = "https://api.twilio.com/2010-04-01/Accounts/AC3f458d73611caa9e5dd8deed87b7964e/Messages.json"; // Replace with your Twilio Account SID
        std::string auth = "AC3f458d73611caa9e5dd8deed87b7964e:4ae59c048fff81ec8d2ebdeddf602503"; // Replace with your Twilio Auth Token
        std::string postFields = "To=" + phone + "&From=+12704564607&Body=" + message; // Replace with your Twilio number
        curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, postFields.c_str());
        curl_easy_setopt(curl, CURLOPT_USERPWD, auth.c_str());
        CURLcode res = curl_easy_perform(curl);
        if (res != CURLE_OK) {
            std::cerr << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] SMS send failed: " << curl_easy_strerror(res) << "\n";
        } else {
            std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] SMS sent successfully\n";
        }
        curl_easy_cleanup(curl);
    }
}

std::string AttendanceSystem::getReports(int userId) const {
    std::lock_guard<std::mutex> lock(dbMutex);
    std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Fetching reports for userId: " << userId << "\n";
    sqlite3_stmt* stmt;
    std::string sql = "SELECT userId, timestamp, lat, lon, role FROM attendance WHERE userId = ? ORDER BY timestamp DESC LIMIT 10";
    std::ostringstream oss;
    if (sqlite3_prepare_v2(db, sql.c_str(), -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_int(stmt, 1, userId);
        int index = 0;
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            int uid = sqlite3_column_int(stmt, 0);
            const unsigned char* timestampData = sqlite3_column_text(stmt, 1);
            std::string timestamp = (timestampData != nullptr) ? std::string(reinterpret_cast<const char*>(timestampData)) : "NULL";
            std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Retrieved timestamp: " << timestamp << "\n"; // Debug
            double lat = sqlite3_column_double(stmt, 2);
            double lon = sqlite3_column_double(stmt, 3);
            std::string role = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 4));
            oss << "Record " << index++ << ": userId=" << uid << ", lat=" << lat << ", lon=" << lon << ", time=" << timestamp << ", role=" << role << "\n";
        }
        sqlite3_finalize(stmt);
    } else {
        std::cerr << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Failed to prepare report query: " << sqlite3_errmsg(db) << "\n";
    }
    std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Reports fetched: " << oss.str() << "\n";
    return oss.str();
}

std::string AttendanceSystem::getAttendanceAnalytics(int userId, const std::string& startDate, const std::string& endDate) const {
    std::lock_guard<std::mutex> lock(dbMutex);
    std::cout << "[" << getTimestamp() << "] Fetching attendance analytics for userId " << userId << " from " << startDate << " to " << endDate << "...\n";
    return calendar.getAnalytics(userId, startDate, endDate);
}

void AttendanceSystem::setOfflineMode(bool mode) {
    std::lock_guard<std::mutex> lock(getMutex());
    offlineMode = mode;
    std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Offline mode set to: " << (mode ? "true" : "false") << "\n";
}

void AttendanceSystem::addExtraClass(const std::string& date) {
    std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Attempting to add extra class for date: " << date << "\n";
    User* user = login("+0987654321", "teacherpass");
    if (user && user->canAddExtraClass()) {
        dynamic_cast<Teacher*>(user)->addExtraClass(calendar, date);
        // Persist extra class to database
        std::lock_guard<std::mutex> lock(dbMutex);
        sqlite3_stmt* stmt;
        std::string sql = "INSERT INTO calendar (type, date) VALUES ('workingDay', ?) ON CONFLICT(date) DO NOTHING";
        if (sqlite3_prepare_v2(db, sql.c_str(), -1, &stmt, nullptr) == SQLITE_OK) {
            sqlite3_bind_text(stmt, 1, date.c_str(), -1, SQLITE_STATIC);
            if (sqlite3_step(stmt) != SQLITE_DONE) {
                std::cerr << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Failed to insert extra class: " << sqlite3_errmsg(db) << "\n";
            }
            sqlite3_finalize(stmt);
        }
        std::cout << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Extra class added successfully\n";
    } else {
        std::cerr << "[" << getTimestamp() << "] [Thread " << std::this_thread::get_id() << "] Only teachers can add extra classes\n";
    }
    delete user;
}