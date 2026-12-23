# Linux on 64-bit ARM, run under qemu-aarch64. See IronCrossLinux.cmake.
set(IRON_CROSS_TRIPLE aarch64-linux-gnu)
set(IRON_CROSS_PROCESSOR aarch64)
set(IRON_CROSS_QEMU qemu-aarch64)
include("${CMAKE_CURRENT_LIST_DIR}/IronCrossLinux.cmake")
