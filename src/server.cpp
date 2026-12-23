#include "crow.h"
#include <sqlite3.h>

#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <mutex>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

constexpr int kFloorCount = 3;
constexpr int kRoomsPerFloor = 4;

struct ApiError : std::runtime_error {
    ApiError(int status_code, const std::string& message)
        : std::runtime_error(message), status(status_code) {}

    int status;
};

struct Patient {
    int id;
    std::string name;
    int age;
    std::string gender;
    std::string disease;
    std::optional<int> floor;
    std::optional<int> room;
};

class Statement {
public:
    Statement(sqlite3* database, const char* sql) : database_(database) {
        const int result = sqlite3_prepare_v2(database_, sql, -1, &statement_, nullptr);
        if (result != SQLITE_OK) {
            throw std::runtime_error(sqlite3_errmsg(database_));
        }
    }

    ~Statement() {
        sqlite3_finalize(statement_);
    }

    Statement(const Statement&) = delete;
    Statement& operator=(const Statement&) = delete;

    void bind_int(int index, int value) {
        check(sqlite3_bind_int(statement_, index, value));
    }

    void bind_text(int index, const std::string& value) {
        check(sqlite3_bind_text(statement_, index, value.c_str(),
                                static_cast<int>(value.size()), SQLITE_TRANSIENT));
    }

    bool step_row() {
        const int result = sqlite3_step(statement_);
        if (result == SQLITE_ROW) {
            return true;
        }
        if (result == SQLITE_DONE) {
            return false;
        }
        throw std::runtime_error(sqlite3_errmsg(database_));
    }

    void execute() {
        if (step_row()) {
            throw std::runtime_error("Unexpected query result.");
        }
    }

    int column_int(int column) const {
        return sqlite3_column_int(statement_, column);
    }

    std::string column_text(int column) const {
        const auto* value = sqlite3_column_text(statement_, column);
        return value ? reinterpret_cast<const char*>(value) : "";
    }

    bool column_is_null(int column) const {
        return sqlite3_column_type(statement_, column) == SQLITE_NULL;
    }

private:
    void check(int result) {
        if (result != SQLITE_OK) {
            throw std::runtime_error(sqlite3_errmsg(database_));
        }
    }

    sqlite3* database_;
    sqlite3_stmt* statement_ = nullptr;
};

class Database {
public:
    explicit Database(const char* path) {
        const int result = sqlite3_open(path, &database_);
        if (result != SQLITE_OK) {
            const std::string message = database_ ? sqlite3_errmsg(database_) : "Could not open database.";
            if (database_) {
                sqlite3_close(database_);
                database_ = nullptr;
            }
            throw std::runtime_error(message);
        }

        sqlite3_busy_timeout(database_, 5000);
        execute_sql("PRAGMA journal_mode = WAL;");
        execute_sql(
            "CREATE TABLE IF NOT EXISTS patients ("
            "id INTEGER PRIMARY KEY AUTOINCREMENT,"
            "name TEXT NOT NULL CHECK(length(trim(name)) BETWEEN 1 AND 100),"
            "age INTEGER NOT NULL CHECK(age BETWEEN 1 AND 120),"
            "gender TEXT NOT NULL CHECK(gender IN ('Female', 'Male', 'Other')),"
            "disease TEXT NOT NULL CHECK(length(trim(disease)) BETWEEN 1 AND 120),"
            "floor INTEGER,"
            "room INTEGER,"
            "CHECK((floor IS NULL AND room IS NULL) OR "
            "(floor IS NOT NULL AND room IS NOT NULL AND "
            "floor BETWEEN 0 AND 2 AND room BETWEEN 0 AND 3))"
            ");"
            "CREATE UNIQUE INDEX IF NOT EXISTS one_patient_per_room "
            "ON patients(floor, room) WHERE floor IS NOT NULL AND room IS NOT NULL;");
    }

    ~Database() {
        if (database_) {
            sqlite3_close(database_);
        }
    }

    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    std::vector<Patient> patients() {
        std::lock_guard<std::mutex> lock(mutex_);
        Statement statement(database_,
            "SELECT id, name, age, gender, disease, floor, room "
            "FROM patients ORDER BY id DESC;");

        std::vector<Patient> result;
        while (statement.step_row()) {
            Patient patient{
                statement.column_int(0),
                statement.column_text(1),
                statement.column_int(2),
                statement.column_text(3),
                statement.column_text(4),
                std::nullopt,
                std::nullopt
            };
            if (!statement.column_is_null(5)) {
                patient.floor = statement.column_int(5);
                patient.room = statement.column_int(6);
            }
            result.push_back(std::move(patient));
        }
        return result;
    }

    int add_patient(const std::string& name, int age, const std::string& gender,
                    const std::string& disease) {
        std::lock_guard<std::mutex> lock(mutex_);
        Statement statement(database_,
            "INSERT INTO patients(name, age, gender, disease) VALUES(?, ?, ?, ?);");
        statement.bind_text(1, name);
        statement.bind_int(2, age);
        statement.bind_text(3, gender);
        statement.bind_text(4, disease);
        statement.execute();
        return static_cast<int>(sqlite3_last_insert_rowid(database_));
    }

    void assign_room(int patient_id, int floor, int room) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (floor < 0 || floor >= kFloorCount || room < 0 || room >= kRoomsPerFloor) {
            throw ApiError(400, "Choose a valid floor and room.");
        }

        execute_sql("BEGIN IMMEDIATE;");
        try {
            Statement patient(database_, "SELECT 1 FROM patients WHERE id = ?;");
            patient.bind_int(1, patient_id);
            if (!patient.step_row()) {
                throw ApiError(404, "Patient not found.");
            }

            Statement occupant(database_,
                "SELECT 1 FROM patients WHERE floor = ? AND room = ? AND id != ?;");
            occupant.bind_int(1, floor);
            occupant.bind_int(2, room);
            occupant.bind_int(3, patient_id);
            if (occupant.step_row()) {
                throw ApiError(409, "That room is already occupied.");
            }

            Statement update(database_, "UPDATE patients SET floor = ?, room = ? WHERE id = ?;");
            update.bind_int(1, floor);
            update.bind_int(2, room);
            update.bind_int(3, patient_id);
            update.execute();
            execute_sql("COMMIT;");
        } catch (...) {
            execute_sql("ROLLBACK;");
            throw;
        }
    }

    void unassign_room(int patient_id) {
        std::lock_guard<std::mutex> lock(mutex_);
        Statement update(database_, "UPDATE patients SET floor = NULL, room = NULL WHERE id = ?;");
        update.bind_int(1, patient_id);
        update.execute();
        if (sqlite3_changes(database_) == 0) {
            throw ApiError(404, "Patient not found.");
        }
    }

    void discharge_patient(int patient_id) {
        std::lock_guard<std::mutex> lock(mutex_);
        Statement remove(database_, "DELETE FROM patients WHERE id = ?;");
        remove.bind_int(1, patient_id);
        remove.execute();
        if (sqlite3_changes(database_) == 0) {
            throw ApiError(404, "Patient not found.");
        }
    }

private:
    void execute_sql(const char* sql) {
        char* error = nullptr;
        const int result = sqlite3_exec(database_, sql, nullptr, nullptr, &error);
        if (result != SQLITE_OK) {
            const std::string message = error ? error : sqlite3_errmsg(database_);
            sqlite3_free(error);
            throw std::runtime_error(message);
        }
    }

    sqlite3* database_ = nullptr;
    std::mutex mutex_;
};

crow::response json_response(int status, crow::json::wvalue body) {
    crow::response response(status, body.dump());
    response.set_header("Content-Type", "application/json; charset=utf-8");
    response.set_header("Cache-Control", "no-store");
    response.set_header("X-Content-Type-Options", "nosniff");
    return response;
}

crow::response error_response(int status, const std::string& message) {
    crow::json::wvalue body;
    body["error"] = message;
    return json_response(status, std::move(body));
}

template<typename Handler>
crow::response handle_api(Handler&& handler) {
    try {
        return handler();
    } catch (const ApiError& error) {
        return error_response(error.status, error.what());
    } catch (const std::exception& error) {
        std::cerr << "API error: " << error.what() << '\n';
        return error_response(500, "The server could not complete the request.");
    }
}

std::string required_string(const crow::json::rvalue& body, const char* key,
                            std::size_t maximum_length) {
    if (!body.has(key) || body[key].t() != crow::json::type::String) {
        throw ApiError(400, std::string("Field '") + key + "' is required.");
    }

    std::string value = body[key].s();
    const auto first = value.find_first_not_of(" \t\n\r");
    const auto last = value.find_last_not_of(" \t\n\r");
    if (first == std::string::npos) {
        throw ApiError(400, std::string("Field '") + key + "' cannot be empty.");
    }
    value = value.substr(first, last - first + 1);
    if (value.size() > maximum_length) {
        throw ApiError(400, std::string("Field '") + key + "' is too long.");
    }
    return value;
}

int required_integer(const crow::json::rvalue& body, const char* key,
                     int minimum, int maximum) {
    if (!body.has(key) || body[key].t() != crow::json::type::Number) {
        throw ApiError(400, std::string("Field '") + key + "' must be a number.");
    }

    const double value = body[key].d();
    if (!std::isfinite(value) || std::floor(value) != value ||
        value < minimum || value > maximum) {
        throw ApiError(400, std::string("Field '") + key + "' is out of range.");
    }
    return static_cast<int>(value);
}

crow::json::wvalue patients_json(Database& database) {
    crow::json::wvalue::list rows;
    for (const Patient& patient : database.patients()) {
        crow::json::wvalue row;
        row["id"] = patient.id;
        row["name"] = patient.name;
        row["age"] = patient.age;
        row["gender"] = patient.gender;
        row["disease"] = patient.disease;
        if (patient.floor && patient.room) {
            row["floor"] = *patient.floor;
            row["room"] = *patient.room;
        } else {
            row["floor"] = nullptr;
            row["room"] = nullptr;
        }
        rows.push_back(std::move(row));
    }

    crow::json::wvalue body;
    body["patients"] = std::move(rows);
    return body;
}

crow::response static_file(const char* path, const char* content_type) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return error_response(404, "Web asset not found. Start the server from the repository root.");
    }

    std::ostringstream content;
    content << file.rdbuf();
    crow::response response(200, content.str());
    response.set_header("Content-Type", content_type);
    response.set_header("Cache-Control", "no-store");
    response.set_header("X-Content-Type-Options", "nosniff");
    response.set_header("Content-Security-Policy",
                        "default-src 'self'; object-src 'none'; base-uri 'none'; "
                        "frame-ancestors 'none'; form-action 'self'");
    response.set_header("Referrer-Policy", "no-referrer");
    return response;
}

} // namespace

int main() {
    try {
        const char* database_path = std::getenv("HOSPITAL_DB_PATH");
        Database database(database_path ? database_path : "hospital.db");
        crow::SimpleApp app;

        CROW_ROUTE(app, "/")([] {
            return static_file("web/index.html", "text/html; charset=utf-8");
        });
        CROW_ROUTE(app, "/styles.css")([] {
            return static_file("web/styles.css", "text/css; charset=utf-8");
        });
        CROW_ROUTE(app, "/app.js")([] {
            return static_file("web/app.js", "text/javascript; charset=utf-8");
        });
        CROW_ROUTE(app, "/favicon.ico")([] {
            return crow::response(204);
        });

        CROW_ROUTE(app, "/api/health")([] {
            crow::json::wvalue body;
            body["status"] = "ok";
            return json_response(200, std::move(body));
        });

        CROW_ROUTE(app, "/api/patients")([&database] {
            return handle_api([&] {
                return json_response(200, patients_json(database));
            });
        });

        CROW_ROUTE(app, "/api/patients")
            .methods("POST"_method)([&database](const crow::request& request) {
                return handle_api([&] {
                    const auto body = crow::json::load(request.body);
                    if (!body || body.t() != crow::json::type::Object) {
                        throw ApiError(400, "Request body must be a JSON object.");
                    }
                    const std::string name = required_string(body, "name", 100);
                    const int age = required_integer(body, "age", 1, 120);
                    const std::string gender = required_string(body, "gender", 10);
                    const std::string disease = required_string(body, "disease", 120);
                    if (gender != "Female" && gender != "Male" && gender != "Other") {
                        throw ApiError(400, "Choose a valid gender.");
                    }

                    const int id = database.add_patient(name, age, gender, disease);
                    crow::json::wvalue response;
                    response["id"] = id;
                    return json_response(201, std::move(response));
                });
            });

        CROW_ROUTE(app, "/api/patients/<int>/room")
            .methods("PUT"_method)([&database](const crow::request& request, int patient_id) {
                return handle_api([&] {
                    const auto body = crow::json::load(request.body);
                    if (!body || body.t() != crow::json::type::Object) {
                        throw ApiError(400, "Request body must be a JSON object.");
                    }
                    const int floor = required_integer(body, "floor", 0, kFloorCount - 1);
                    const int room = required_integer(body, "room", 0, kRoomsPerFloor - 1);
                    database.assign_room(patient_id, floor, room);
                    crow::json::wvalue response;
                    response["status"] = "assigned";
                    return json_response(200, std::move(response));
                });
            });

        CROW_ROUTE(app, "/api/patients/<int>/room")
            .methods("DELETE"_method)([&database](int patient_id) {
                return handle_api([&] {
                    database.unassign_room(patient_id);
                    crow::json::wvalue response;
                    response["status"] = "unassigned";
                    return json_response(200, std::move(response));
                });
            });

        CROW_ROUTE(app, "/api/patients/<int>")
            .methods("DELETE"_method)([&database](int patient_id) {
                return handle_api([&] {
                    database.discharge_patient(patient_id);
                    crow::json::wvalue response;
                    response["status"] = "discharged";
                    return json_response(200, std::move(response));
                });
            });

        app.bindaddr("127.0.0.1")
            .port(18080)
            .multithreaded()
            .run();
    } catch (const std::exception& error) {
        std::cerr << "Could not start hospital server: " << error.what() << '\n';
        return 1;
    }
}
