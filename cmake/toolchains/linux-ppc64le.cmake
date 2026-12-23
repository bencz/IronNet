# Linux on 64-bit little-endian PowerPC (POWER8 and later), run under qemu-ppc64le. See IronCrossLinux.cmake.
set(IRON_CROSS_TRIPLE powerpc64le-linux-gnu)
set(IRON_CROSS_PROCESSOR ppc64le)
set(IRON_CROSS_QEMU qemu-ppc64le)
include("${CMAKE_CURRENT_LIST_DIR}/IronCrossLinux.cmake")
