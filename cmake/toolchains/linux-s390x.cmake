# Linux on 64-bit big-endian IBM Z, run under qemu-s390x. See IronCrossLinux.cmake.
set(IRON_CROSS_TRIPLE s390x-linux-gnu)
set(IRON_CROSS_PROCESSOR s390x)
set(IRON_CROSS_QEMU qemu-s390x)
include("${CMAKE_CURRENT_LIST_DIR}/IronCrossLinux.cmake")
