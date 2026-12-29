cmake_minimum_required(VERSION 3.21)

if (NOT DEFINED ENV{GEODE_SDK})
    message(FATAL_ERROR "GEODE_SDK environment variable must point at the Geode SDK")
endif()

# project() must come before add_subdirectory so that CMAKE_PROJECT_NAME differs
# from the SDK's own project name; that is what makes Platform.cmake propagate
# GEODE_TARGET_PLATFORM_JSON/GEODE_TARGET_PLATFORM_SHORT into this scope.
project(gd.pulse.realme VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# PulseClient.cpp has to include <winsock2.h> before any header that pulls in
# <windows.h> (winsock2.h defines _WINSOCKAPI_ so the later windows.h won't add
# the conflicting winsock 1). Geode's precompiled header would force its own
# includes first, so PCH stays off for this target.
set(GEODE_DISABLE_PRECOMPILED_HEADERS ON)

add_subdirectory($ENV{GEODE_SDK} ${CMAKE_BINARY_DIR}/geode-sdk-build)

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
    target_link_libraries(${PROJECT_NAME} ws2_32)
endif()

setup_geode_mod(${PROJECT_NAME})
