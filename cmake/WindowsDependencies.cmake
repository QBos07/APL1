include_guard(GLOBAL)

# Keep distributable object files relinkable without a matching LTO plugin.
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION OFF)

set(APL1_WINDOWS_DEPS "" CACHE PATH "Extracted MSYS2 clang64 dependency prefix")
if(NOT EXISTS "${APL1_WINDOWS_DEPS}/include/unigbrk.h")
    message(FATAL_ERROR "Set APL1_WINDOWS_DEPS using scripts/build-windows.py")
endif()

# Build Core ourselves: MSYS2's static Notcurses archive still imports ncurses
# DLL symbols. NCURSES_STATIC is required when compiling its consumers.
include(FetchContent)
FetchContent_Declare(apl_notcurses_source
    URL https://github.com/dankamongmen/notcurses/archive/v3.0.17/notcurses-3.0.17.tar.gz
    URL_HASH SHA256=b0fbe824984fe25b5a16770dbd00b85d44db5d09cc35bd881b95335d0db53128
    DOWNLOAD_EXTRACT_TIMESTAMP FALSE
    SOURCE_SUBDIR apl1-no-upstream-cmake
)
FetchContent_MakeAvailable(apl_notcurses_source)
set(nc_source "${apl_notcurses_source_SOURCE_DIR}")
# Upstream skips cbreak_mode() on Windows, so its deferred echo/canonical
# setup never runs. Query replies then get echoed back as terminal commands.
file(READ "${nc_source}/src/lib/windows.c" windows_console)
string(REPLACE "inmode &= ~ENABLE_INSERT_MODE;"
    "inmode &= ~(ENABLE_INSERT_MODE | ENABLE_ECHO_INPUT | ENABLE_LINE_INPUT | ENABLE_QUICK_EDIT_MODE);"
    windows_console "${windows_console}")
string(REPLACE "| ENABLE_QUICK_EDIT_MODE | ENABLE_EXTENDED_FLAGS"
    "| ENABLE_EXTENDED_FLAGS" windows_console "${windows_console}")
# clear_and_home() relies on the clear capability also homing the cursor.
string(REPLACE "\"\\x1b[2J\"" "\"\\x1b[H\\x1b[2J\""
    windows_console "${windows_console}")
file(WRITE "${nc_source}/src/lib/windows.c" "${windows_console}")
find_package(Python3 REQUIRED COMPONENTS Interpreter)
execute_process(
    COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/scripts/patch-windows-notcurses.py" "${nc_source}"
    COMMAND_ERROR_IS_FATAL ANY
)
# Same dummy termios definition used by MSYS2's Notcurses package.
file(READ "${nc_source}/src/compat/compat.h" compat)
if(NOT compat MATCHES "struct termios")
    string(REPLACE "#ifdef  __MINGW32__"
        "#ifdef  __MINGW32__\nstruct termios { unsigned int c_iflag, c_oflag, c_cflag, c_lflag; unsigned char c_cc[32]; };"
        compat "${compat}")
    file(WRITE "${nc_source}/src/compat/compat.h" "${compat}")
endif()
set(USE_DEFLATE ON)
set(notcurses_VERSION_MAJOR 3)
set(notcurses_VERSION_MINOR 0)
set(notcurses_VERSION_PATCH 17)
set(notcurses_VERSION_TWEAK 0)
set(nc_generated "${CMAKE_CURRENT_BINARY_DIR}/notcurses-include")
configure_file("${nc_source}/tools/builddef.h.in" "${nc_generated}/builddef.h")
configure_file("${nc_source}/tools/version.h.in" "${nc_generated}/version.h")
file(GLOB nc_sources CONFIGURE_DEPENDS "${nc_source}/src/lib/*.c" "${nc_source}/src/compat/*.c")
add_library(apl_notcurses_vendor STATIC ${nc_sources})
set_target_properties(apl_notcurses_vendor PROPERTIES
    C_STANDARD 17 C_EXTENSIONS ON COMPILE_OPTIONS ""
)
target_compile_definitions(apl_notcurses_vendor PRIVATE NCURSES_STATIC)
target_include_directories(apl_notcurses_vendor PRIVATE
    "${nc_source}/src" "${nc_source}/include" "${nc_generated}"
    "${APL1_WINDOWS_DEPS}/include"
    "${APL1_WINDOWS_DEPS}/include/ncursesw"
)

# Name archives explicitly: never let the linker select a DLL import library.
add_library(apl_windows_notcurses INTERFACE)
target_include_directories(apl_windows_notcurses SYSTEM INTERFACE
    "${nc_source}/include" "${nc_generated}" "${APL1_WINDOWS_DEPS}/include"
)
target_link_libraries(apl_windows_notcurses INTERFACE apl_notcurses_vendor)
foreach(library ncursesw unistring iconv deflate)
    set(archive "${APL1_WINDOWS_DEPS}/lib/lib${library}.a")
    if(NOT EXISTS "${archive}")
        message(FATAL_ERROR "Missing static Windows dependency: ${archive}")
    endif()
    target_link_libraries(apl_windows_notcurses INTERFACE "${archive}")
endforeach()
target_link_libraries(apl_windows_notcurses INTERFACE winpthread ws2_32 secur32)
add_library(Notcurses::Notcurses ALIAS apl_windows_notcurses)

set(USE_BUNDLED_SQLITE ON CACHE BOOL "" FORCE)
add_link_options(-static)
