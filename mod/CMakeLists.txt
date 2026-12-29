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

# Note: target_link_libraries calls for this target must all use the same
# signature style — Geode's setup_geode_mod() uses the plain form
# (target_link_libraries(${name} geode-sdk)), so we use plain form here too.
if (WIN32)
    target_link_libraries(${PROJECT_NAME} ws2_32 wininet)
endif()

if (NOT DEFINED ENV{GEODE_SDK})
    message(FATAL_ERROR "GEODE_SDK environment variable must be set to the Geode SDK path")
endif()

# Link the prebuilt loader from the matching v3.4.0 release (bin/3.4.0/Geode.dll on Windows).
# Do NOT set GEODE_LINK_NIGHTLY — that would redirect the lookup to bin/nightly/.

# Bring in Geode SDK (provides geode-sdk target, cocos2d-x, etc.)
add_subdirectory($ENV{GEODE_SDK} ${CMAKE_BINARY_DIR}/geode-sdk-build)

# Configure this mod (links to geode-sdk, runs `geode package new`, produces .geode)
setup_geode_mod(${PROJECT_NAME})
