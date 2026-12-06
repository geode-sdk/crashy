cmake_minimum_required(VERSION 3.21)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

project(crashy VERSION 1.0.0)

option(CRASHY_DEBUG "Enable debug mode for crashy" OFF)
option(CRASHY_BUILD_EXAMPLES "Build examples for crashy" OFF)

file(GLOB BASE_SOURCES CONFIGURE_DEPENDS
    "src/builtin/*.cpp"
    "src/core/*.cpp"
    "src/util/*.cpp"
    "src/Error.cpp"
    "src/Report.cpp"
    "src/Types.cpp"
)

# create list for platform definitions
set(PLATFORM_DEFINITIONS "")

if (ANDROID)
    file(GLOB_RECURSE OS_SOURCES CONFIGURE_DEPENDS "src/platform/android/*.cpp" "src/platform/linux/*.cpp" "src/platform/unix/*.cpp")
    list(APPEND PLATFORM_DEFINITIONS "CRASHY_IS_ANDROID")
    list(APPEND PLATFORM_DEFINITIONS "CRASHY_IS_LINUX")
    list(APPEND PLATFORM_DEFINITIONS "CRASHY_IS_UNIX")
elseif(IOS OR "${CMAKE_SYSTEM_NAME}" STREQUAL "iOS")
    file(GLOB_RECURSE OS_SOURCES CONFIGURE_DEPENDS "src/platform/ios/*.cpp" "src/platform/apple/*.cpp" "src/platform/unix/*.cpp")
    list(APPEND PLATFORM_DEFINITIONS "CRASHY_IS_IOS")
    list(APPEND PLATFORM_DEFINITIONS "CRASHY_IS_APPLE")
    list(APPEND PLATFORM_DEFINITIONS "CRASHY_IS_UNIX")
elseif (APPLE)
    file(GLOB_RECURSE OS_SOURCES CONFIGURE_DEPENDS "src/platform/macos/*.cpp" "src/platform/apple/*.cpp" "src/platform/unix/*.cpp")
    list(APPEND PLATFORM_DEFINITIONS "CRASHY_IS_MACOS")
    list(APPEND PLATFORM_DEFINITIONS "CRASHY_IS_APPLE")
    list(APPEND PLATFORM_DEFINITIONS "CRASHY_IS_UNIX")
elseif (WIN32)
    file(GLOB_RECURSE OS_SOURCES CONFIGURE_DEPENDS "src/platform/windows/*.cpp")
    list(APPEND PLATFORM_DEFINITIONS "CRASHY_IS_WINDOWS")
elseif (CMAKE_SYSTEM_NAME STREQUAL "Linux")
    file(GLOB_RECURSE OS_SOURCES CONFIGURE_DEPENDS "src/platform/linux/*.cpp" "src/platform/unix/*.cpp")
    list(APPEND PLATFORM_DEFINITIONS "CRASHY_IS_LINUX")
    list(APPEND PLATFORM_DEFINITIONS "CRASHY_IS_UNIX")
else()
    message(FATAL_ERROR "Unsupported operating system")
endif()

add_library(crashy STATIC ${BASE_SOURCES} ${OS_SOURCES})
target_include_directories(crashy PUBLIC "include")
target_include_directories(crashy PRIVATE "src")
target_compile_definitions(crashy PUBLIC ${PLATFORM_DEFINITIONS})

if (CRASHY_DEBUG)
    target_compile_definitions(crashy PUBLIC CRASHY_DEBUG)
endif()

if (WIN32)
    target_compile_definitions(crashy PRIVATE NOMINMAX=1)
    target_link_libraries(crashy PRIVATE dbghelp)
endif()

if (NOT COMMAND CPMAddPackage)
    include(cmake/get_cpm.cmake)
endif()

if (NOT TARGET asp)
    CPMAddPackage("gh:dankmeme01/asp2@1.6.6")
endif()

target_link_libraries(crashy PUBLIC asp)

# TODO: only include these deps when compiling source
if (ANDROID)
	CPMAddPackage("gh:geode-sdk/libunwindstack#876b46d")
    target_link_libraries(crashy PUBLIC unwindstack log)
endif()

# Tests / examples
if (CRASHY_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()