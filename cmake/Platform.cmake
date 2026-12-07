
# create list for platform definitions
set(PLATFORM_DEFINITIONS "")
set(PLATFORM_NAME "")
set(LINK_LIBS "")
set(LINK_LIBS_IMPL "")
set(INHERIT_UNIX FALSE)
set(INHERIT_LINUX FALSE)
set(INHERIT_APPLE FALSE)
set(IS_MAYBE_X86 FALSE)
set(IS_MAYBE_X64 FALSE)
set(IS_MAYBE_ARM FALSE)
set(IS_MAYBE_ARM64 FALSE)
set(OS_SOURCES "")

# Platform detection
# ---------------------
# Windows
if (WIN32)
    set(PLATFORM_NAME "windows")
    set(IS_MAYBE_X86 TRUE)
    list(APPEND PLATFORM_DEFINITIONS "NOMINMAX=1")
    list(APPEND LINK_LIBS_IMPL "dbghelp")
else()
    # All other platforms inherit unix sources
    set(INHERIT_UNIX TRUE)
endif()

if (ANDROID)
    # Android is linux based so inherits linux
    set(PLATFORM_NAME "android")
    set(INHERIT_LINUX TRUE)
    set(IS_MAYBE_ARM TRUE)
elseif (CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(PLATFORM_NAME "linux")
    # can be either
    set(IS_MAYBE_X86 TRUE)
    set(IS_MAYBE_ARM TRUE)
endif()

if(IOS OR "${CMAKE_SYSTEM_NAME}" STREQUAL "iOS")
    set(PLATFORM_NAME "ios")
    set(INHERIT_APPLE TRUE)
    set(IS_MAYBE_ARM TRUE)
elseif (APPLE)
    set(PLATFORM_NAME "macos")
    set(INHERIT_APPLE TRUE)
    # can be either
    set(IS_MAYBE_X86 TRUE)
    set(IS_MAYBE_ARM TRUE)
endif()

if (NOT PLATFORM_NAME)
    message(FATAL_ERROR "Unsupported platform")
endif()

if (IS_MAYBE_ARM AND CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(IS_MAYBE_ARM64 TRUE)
endif()
if (IS_MAYBE_X86 AND CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(IS_MAYBE_X64 TRUE)
endif()
# ---------------------


# Setting up the build depending on the platform
# ---------------------
if (INHERIT_UNIX)
    file(GLOB_RECURSE unix_sources CONFIGURE_DEPENDS "src/platform/unix/*.cpp")
    list(APPEND OS_SOURCES ${unix_sources})
    list(APPEND PLATFORM_DEFINITIONS "CRASHY_IS_UNIX")
endif()
if (INHERIT_LINUX)
    file(GLOB_RECURSE linux_sources CONFIGURE_DEPENDS "src/platform/linux/*.cpp")
    list(APPEND OS_SOURCES ${linux_sources})
    list(APPEND PLATFORM_DEFINITIONS "CRASHY_IS_LINUX")
endif()
if (INHERIT_APPLE)
    file(GLOB_RECURSE apple_sources CONFIGURE_DEPENDS "src/platform/apple/*.cpp")
    list(APPEND OS_SOURCES ${apple_sources})
    list(APPEND PLATFORM_DEFINITIONS "CRASHY_IS_APPLE")
endif()

file(GLOB_RECURSE platform_sources CONFIGURE_DEPENDS "src/platform/${PLATFORM_NAME}/*.cpp")
list(APPEND OS_SOURCES ${platform_sources})

string(TOUPPER ${PLATFORM_NAME} PLATFORM_NAME_UPPER)
list(APPEND PLATFORM_DEFINITIONS "CRASHY_IS_${PLATFORM_NAME_UPPER}")
# ---------------------
