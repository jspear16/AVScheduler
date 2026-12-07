cmake_minimum_required(VERSION 3.16)
project(AVScheduler LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

# Prefer Qt 6, fall back to Qt 5.
find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Widgets Network)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Widgets Network)

add_executable(AVScheduler
    src/main.cpp
    src/MainWindow.cpp
    src/MainWindow.h
    src/NtpClient.cpp
    src/NtpClient.h
    src/ScheduleGenerator.cpp
    src/ScheduleGenerator.h
    src/ScheduleImage.cpp
    src/ScheduleImage.h
)

target_link_libraries(AVScheduler PRIVATE Qt${QT_VERSION_MAJOR}::Widgets Qt${QT_VERSION_MAJOR}::Network)
