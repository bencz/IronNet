# Cross build for Windows with mingw-w64, with the tests run under Wine. Included by the per-target toolchain files of
# this directory, which set IRON_CROSS_TRIPLE (the mingw-w64 triple, as in <triple>-gcc) and IRON_CROSS_PROCESSOR
# (CMAKE_SYSTEM_PROCESSOR).
#
# Headers and libraries come from IRON_CROSS_SYSROOT, by default /usr/<triple>/sys-root/mingw (the Fedora mingw
# packages' location). Wine runs the programs in its default prefix unless WINEPREFIX names another one.

set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR "${IRON_CROSS_PROCESSOR}")
set(CMAKE_C_COMPILER "${IRON_CROSS_TRIPLE}-gcc")
set(CMAKE_RC_COMPILER "${IRON_CROSS_TRIPLE}-windres")

set(IRON_CROSS_SYSROOT "/usr/${IRON_CROSS_TRIPLE}/sys-root/mingw" CACHE PATH "Root of the mingw-w64 headers and libraries")
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES IRON_CROSS_SYSROOT)

find_program(IRON_CROSS_WINE_PROGRAM NAMES wine)
if(NOT IRON_CROSS_WINE_PROGRAM)
    message(FATAL_ERROR "wine not found: the cross build cannot run its tests")
endif()
set(CMAKE_CROSSCOMPILING_EMULATOR "${IRON_CROSS_WINE_PROGRAM}")

# Libraries and headers come from the mingw-w64 root; programs (dotnet, which builds the corlib and the examples) from
# the host.
set(CMAKE_FIND_ROOT_PATH "${IRON_CROSS_SYSROOT}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
