cmake_minimum_required(VERSION 3.16)
project(system_monitor)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 COMPONENTS Widgets REQUIRED)

if(WIN32)
    set(SRC_FILES src/main_qt.cpp src/system_monitor_win.cpp)
else()
    set(SRC_FILES src/main_qt.cpp src/system_monitor_linux.cpp)
endif()

add_executable(system_monitor ${SRC_FILES})

target_link_libraries(system_monitor PRIVATE Qt6::Widgets)

if(WIN32)
    target_link_libraries(system_monitor PRIVATE Psapi)
elseif(UNIX)
    find_package(Threads REQUIRED)
    target_link_libraries(system_monitor PRIVATE Threads::Threads)
endif()
