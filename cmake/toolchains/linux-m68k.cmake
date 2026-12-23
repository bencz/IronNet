# Linux on 32-bit big-endian m68k, run under qemu-m68k. Its C ABI aligns 32-bit values to 2 bytes and the CPU has no
# 64-bit compare-and-swap, so the 64-bit atomics link to libatomic (cmake/IronAtomics.cmake). QEMU emulates a 68040,
# which runs code built for the compiler's default 68020 target. See IronCrossLinux.cmake.
set(IRON_CROSS_TRIPLE m68k-linux-gnu)
set(IRON_CROSS_PROCESSOR m68k)
set(IRON_CROSS_QEMU qemu-m68k)
set(IRON_CROSS_QEMU_OPTIONS ";-cpu;m68040")
include("${CMAKE_CURRENT_LIST_DIR}/IronCrossLinux.cmake")
