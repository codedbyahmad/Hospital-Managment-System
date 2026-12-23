# Hospital Management System

A C++ console application for managing hospital patients and room assignments. Patient records can be added, searched, displayed, discharged, and saved between runs.

## Features

- Add patient records with an ID, age, gender, name, and disease
- Assign patients to available rooms across three floors
- Search for a patient by ID
- Display patient and room information
- Discharge patients and release their rooms
- Save records to `patients.txt` and load them at startup

## Build and run

### Visual Studio

Open `Project6.sln` in Visual Studio and build the `Project6` project. Run the resulting console application from the repository root so it reads and writes `patients.txt` there.

### g++

From the repository root, compile and run:

```bash
g++ -std=c++11 -Wall -Wextra -pedantic src/main.cpp -o hospital-management-system
./hospital-management-system
```

The program creates `patients.txt` in the current working directory. This local data file is ignored by Git.

## Menu

1. Add a patient
2. Assign or change a room
3. Discharge a patient
4. Search by patient ID
5. Display all patients
6. Save records
0. Save and exit

There are three floors with four rooms per floor. Floor and room numbers start at `0`.

## Web preview

Open `web/index.html` in a browser to view the static HTML/CSS dashboard mockup. It uses example data only; the controls are not interactive and it is not connected to the C++ application yet.

## Project structure

```text
Project6.sln
Project6/
  Project6.vcxproj
  Project6.vcxproj.filters
src/
  main.cpp
web/
  index.html
  styles.css
```
