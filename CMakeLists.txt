cmake_minimum_required(VERSION 3.20)
project(HospitalManagementSystem LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)

set(CROW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CROW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(CROW_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
  Crow
  GIT_REPOSITORY https://github.com/CrowCpp/Crow.git
  GIT_TAG v1.3.5
  GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(Crow)

find_package(SQLite3 3.35 REQUIRED)

add_executable(hospital-server src/server.cpp)
target_link_libraries(hospital-server PRIVATE Crow::Crow SQLite::SQLite3)

if(MSVC)
  target_compile_options(hospital-server PRIVATE /W4 /permissive-)
else()
  target_compile_options(hospital-server PRIVATE -Wall -Wextra -Wpedantic)
endif()
