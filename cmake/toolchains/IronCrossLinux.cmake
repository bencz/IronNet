# Cross build for Linux on another CPU, with the tests run under QEMU user emulation. Included by the per-target
# toolchain files of this directory, which set IRON_CROSS_TRIPLE (the GNU triple of the cross compiler, as in
# <triple>-gcc), IRON_CROSS_PROCESSOR (CMAKE_SYSTEM_PROCESSOR) and IRON_CROSS_QEMU (the qemu-user program name).
#
# The target's C library comes from a sysroot: IRON_CROSS_SYSROOT, by default /usr/<triple>/sys-root (the Fedora
# cross packages' location). QEMU loads the target's dynamic linker and libraries from the same directory (-L).

set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR "${IRON_CROSS_PROCESSOR}")
set(CMAKE_C_COMPILER "${IRON_CROSS_TRIPLE}-gcc")

set(IRON_CROSS_SYSROOT "/usr/${IRON_CROSS_TRIPLE}/sys-root" CACHE PATH "Root of the target's C library and headers")
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES IRON_CROSS_SYSROOT)
set(CMAKE_SYSROOT "${IRON_CROSS_SYSROOT}")

find_program(IRON_CROSS_QEMU_PROGRAM NAMES "${IRON_CROSS_QEMU}-static" "${IRON_CROSS_QEMU}")
if(NOT IRON_CROSS_QEMU_PROGRAM)
    message(FATAL_ERROR "${IRON_CROSS_QEMU} (QEMU user emulation) not found: the cross build cannot run its tests")
endif()
set(CMAKE_CROSSCOMPILING_EMULATOR "${IRON_CROSS_QEMU_PROGRAM};-L;${IRON_CROSS_SYSROOT}${IRON_CROSS_QEMU_OPTIONS}")

# Libraries and headers come from the sysroot; programs (dotnet, which builds the corlib and the examples) from the
# host.
set(CMAKE_FIND_ROOT_PATH "${IRON_CROSS_SYSROOT}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
