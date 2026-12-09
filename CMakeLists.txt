cmake_minimum_required(VERSION 3.21)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

project(crashy VERSION 1.0.0)

option(CRASHY_DEBUG "Enable debug mode for crashy" OFF)
option(CRASHY_BUILD_EXAMPLES "Build examples for crashy" OFF)
option(CRASHY_BUILD_DISASM "Build disassembler" ON)
option(CRASHY_BUILD_IMPL "" ON)

file(GLOB BASE_SOURCES CONFIGURE_DEPENDS
    "src/builtin/*.cpp"
    "src/core/*.cpp"
    "src/util/*.cpp"
    "src/Error.cpp"
    "src/Report.cpp"
    "src/Types.cpp"
)

include(cmake/Platform.cmake)
set(CRASHY_SOURCES ${BASE_SOURCES} ${OS_SOURCES})


# determine if we are building the entire library
if (CRASHY_BUILD_IMPL)
    set(_build_impl ON)
else()
    set(_build_impl OFF)
endif()

# include dependencies
# ---------------------
if (NOT COMMAND CPMAddPackage)
    include(cmake/get_cpm.cmake)
endif()

if (NOT TARGET asp)
    CPMAddPackage("gh:dankmeme01/asp2@1.6.6")
endif()
list(APPEND LINK_LIBS asp)
# ---------------------


# only include some dependencies when building crashy impl itself
# ---------------------
if (_build_impl)
    if (ANDROID)
        CPMAddPackage("gh:geode-sdk/libunwindstack#3cd322a5")
        list(APPEND LINK_LIBS_IMPL unwindstack log)
    endif()

    if (CRASHY_BUILD_DISASM)
        if (IS_MAYBE_X64)
            CPMAddPackage("gh:zyantific/zydis@4.1.1")
            list(APPEND LINK_LIBS_IMPL Zydis)
            list(APPEND PLATFORM_DEFINITIONS "CRASHY_DISASM")
        endif()
        if (IS_MAYBE_ARM64)
            CPMAddPackage("gh:aengelke/disarm#8770f6d")
            list(APPEND LINK_LIBS_IMPL disarm64)
            list(APPEND PLATFORM_DEFINITIONS "CRASHY_DISASM")
        endif()
        # arm32 not supported
    endif()
endif()
# ---------------------


# Options
# ---------------------
if (CRASHY_DEBUG)
    list(APPEND PLATFORM_DEFINITIONS "CRASHY_DEBUG")
endif()

# ---------------------


# Add the library itself
# ---------------------
if (_build_impl)
    message(STATUS "Crashy: building static implementation")

    add_library(crashy STATIC ${CRASHY_SOURCES})
    target_include_directories(crashy PUBLIC include)
    target_include_directories(crashy PRIVATE src)
    target_link_libraries(crashy PUBLIC ${LINK_LIBS})
    target_link_libraries(crashy PRIVATE ${LINK_LIBS_IMPL})
    target_compile_definitions(crashy PUBLIC CRASHY_EXPORTING)
    target_compile_definitions(crashy PUBLIC ${PLATFORM_DEFINITIONS})
    target_compile_definitions(crashy PRIVATE CRASHY_ENABLE_INTERNALS)
else()
    message(STATUS "Crashy: building include-only interface library")

    add_library(crashy INTERFACE)
    target_include_directories(crashy INTERFACE include)
    target_link_libraries(crashy INTERFACE ${LINK_LIBS})
    target_compile_definitions(crashy INTERFACE ${PLATFORM_DEFINITIONS})
endif()
# ---------------------


# Tests / examples
# ---------------------
if (CRASHY_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()
# ---------------------
