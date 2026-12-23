# Hospital Management System

A learning project with a local web dashboard backed by a C++ REST API and SQLite. It also retains the original Visual Studio console program.

> **Demo only:** The server listens on your own computer (`127.0.0.1`) and has no login or production security. Use fictional sample records only. Do not store real patient information or expose this server to the internet.

## Web app features

- Add and search patient records
- Assign or change rooms across three floors
- See occupied and available rooms update automatically
- Discharge a patient and release their room
- Save records in a local SQLite database

## Run the web app

Requirements: CMake 3.20+, a C++17 compiler, SQLite development files, and standalone Asio. Crow v1.3.5 is fetched by CMake.

On Debian or Ubuntu, install the build prerequisites:

```bash
sudo apt install build-essential cmake libasio-dev libsqlite3-dev
```

Build and run from the repository root:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
./build/hospital-server
```

Open [http://127.0.0.1:18080](http://127.0.0.1:18080) in your browser. The SQLite database is created as `hospital.db` in the current directory. Set `HOSPITAL_DB_PATH` to choose another database file.

The first CMake configure downloads Crow from GitHub, so an internet connection is needed for the initial build.

## API

| Method | Route | Purpose |
| --- | --- | --- |
| `GET` | `/api/health` | Check that the server is running |
| `GET` | `/api/patients` | List patients |
| `POST` | `/api/patients` | Add a patient |
| `PUT` | `/api/patients/{id}/room` | Assign or change a room |
| `DELETE` | `/api/patients/{id}/room` | Unassign a room |
| `DELETE` | `/api/patients/{id}` | Discharge and remove a patient |

Floor and room values in the API start at `0`; the website displays them starting at `1`. Each floor has four rooms.

## Original console program

The Visual Studio solution `Project6.sln` still builds the original C++ console application from `src/console_main.cpp`. It uses `patients.txt` and does not share data with the web app's SQLite database.

## Project structure

```text
CMakeLists.txt
Project6.sln
Project6/
  Project6.vcxproj
src/
  console_main.cpp
  server.cpp
web/
  app.js
  index.html
  styles.css
```
