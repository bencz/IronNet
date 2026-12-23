include(CheckCSourceCompiles)
include(CMakePushCheckState)

# The GNU compiler backend uses the __atomic builtins, including 64-bit operations on 8-aligned storage (the probe
# reaches it through a pointer, as the runtime does, so the compiler cannot see the object). Some 32-bit targets
# (ARMv5/v6-M, MIPS32, PowerPC32, RV32, SPARC32, i386) implement those as calls into libatomic.
function(iron_link_atomics target)
    if(WIN32 OR NOT CMAKE_C_COMPILER_ID MATCHES "GNU|Clang|AppleClang|IBMClang")
        return()
    endif()

    set(probe [[
#include <stdint.h>
typedef int64_t storage_t __attribute__((aligned(8)));
int64_t (*volatile add_through)(volatile storage_t *, int64_t);
static int64_t add(volatile storage_t *target, int64_t value)
{
    int64_t expected = 1;
    __atomic_compare_exchange_n(target, &expected, 2, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    __atomic_store_n(target, __atomic_load_n(target, __ATOMIC_SEQ_CST), __ATOMIC_SEQ_CST);
    __atomic_exchange_n(target, value, __ATOMIC_SEQ_CST);
    return __atomic_fetch_add(target, value, __ATOMIC_SEQ_CST);
}
int main(int argc, char **argv)
{
    static storage_t value;
    (void)argv;
    add_through = add;
    return (int)add_through(&value, argc);
}
]])

    cmake_push_check_state(RESET)
    check_c_source_compiles("${probe}" IRON_ATOMICS_BUILTIN)
    if(NOT IRON_ATOMICS_BUILTIN)
        set(CMAKE_REQUIRED_LIBRARIES atomic)
        check_c_source_compiles("${probe}" IRON_ATOMICS_LIBATOMIC)
    endif()
    cmake_pop_check_state()

    if(IRON_ATOMICS_LIBATOMIC)
        target_link_libraries(${target} PUBLIC atomic)
    elseif(NOT IRON_ATOMICS_BUILTIN)
        message(FATAL_ERROR "64-bit atomic operations are not available on this target, with or without libatomic")
    endif()
endfunction()
