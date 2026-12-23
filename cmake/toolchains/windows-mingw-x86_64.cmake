# 64-bit Windows built with mingw-w64, run under Wine. See IronCrossWindows.cmake.
set(IRON_CROSS_TRIPLE x86_64-w64-mingw32)
set(IRON_CROSS_PROCESSOR AMD64)
include("${CMAKE_CURRENT_LIST_DIR}/IronCrossWindows.cmake")
