# 32-bit Windows built with mingw-w64, run under Wine (WoW64). See IronCrossWindows.cmake.
set(IRON_CROSS_TRIPLE i686-w64-mingw32)
set(IRON_CROSS_PROCESSOR x86)
include("${CMAKE_CURRENT_LIST_DIR}/IronCrossWindows.cmake")
