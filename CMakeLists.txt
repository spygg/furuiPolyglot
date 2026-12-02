cmake_minimum_required(VERSION 3.25)

# Single source of truth for the application version.
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/src/core/version.h" _version_header)
string(REGEX MATCH "FURUI_FRENCH_VERSION \"([0-9]+\\.[0-9]+\\.[0-9]+)\"" _version_match "${_version_header}")
if(NOT _version_match)
    message(FATAL_ERROR "Could not read FURUI_FRENCH_VERSION from src/core/version.h")
endif()

project(FuruiFrench VERSION "${CMAKE_MATCH_1}" LANGUAGES CXX)

# Qt hint: override with -DCMAKE_PREFIX_PATH=<your Qt install> if needed.
if(NOT DEFINED CMAKE_PREFIX_PATH OR CMAKE_PREFIX_PATH STREQUAL "")
    set(CMAKE_PREFIX_PATH "D:/software/Qt/6.11.1/mingw_64")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

add_subdirectory(src)
