# Linux on 64-bit big-endian PowerPC, run under qemu-ppc64. See IronCrossLinux.cmake.
set(IRON_CROSS_TRIPLE powerpc64-linux-gnu)
set(IRON_CROSS_PROCESSOR ppc64)
set(IRON_CROSS_QEMU qemu-ppc64)
include("${CMAKE_CURRENT_LIST_DIR}/IronCrossLinux.cmake")
