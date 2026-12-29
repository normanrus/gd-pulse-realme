cmake_minimum_required(VERSION 3.21)
project(gd.pulse.realme VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(${PROJECT_NAME} SHARED
    src/main.cpp
    src/PulseClient.cpp
    src/PulseHUD.cpp
    src/PulseSession.cpp
    src/SessionStorage.cpp
    src/SessionListLayer.cpp
    src/PulseGraphLayer.cpp
)

target_include_directories(${PROJECT_NAME} PRIVATE src)

if (WIN32)
    target_link_libraries(${PROJECT_NAME} PRIVATE ws2_32 wininet)
endif()

# Geode-specific defines
target_compile_definitions(${PROJECT_NAME} PRIVATE GEODE_MOD_ID=\"gd.pulse.realme\")

if (NOT DEFINED ENV{GEODE_SDK})
    message(FATAL_ERROR "GEODE_SDK environment variable must be set to the Geode SDK path")
endif()

# Pull in Geode SDK helpers
include("$ENV{GEODE_SDK}/cmake/Geode.cmake")
geode_package(${PROJECT_NAME} JSON mod.json)
