/*
 * IronNet CLR Interpreter
 * test_main.c - Basic unit tests
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "iron/iron.h"

static int g_tests_run = 0;
static int g_tests_passed = 0;
static iron_bool g_current_test_failed = IRON_FALSE;

#define TEST(name) static void test_##name(void)
#define RUN_TEST(name) do { \
    printf("  Running %s... ", #name); \
    g_tests_run++; \
    g_current_test_failed = IRON_FALSE; \
    test_##name(); \
    if (!g_current_test_failed) { \
        g_tests_passed++; \
        printf("PASSED\n"); \
    } \
} while(0)

#define ASSERT(cond) do { \
    if (!(cond)) { \
        g_current_test_failed = IRON_TRUE; \
        printf("FAILED\n    Assertion failed: %s\n    at %s:%d\n", \
               #cond, __FILE__, __LINE__); \
        return; \
    } \
} while(0)

#define ASSERT_EQ(a, b) ASSERT((a) == (b))
#define ASSERT_NE(a, b) ASSERT((a) != (b))
#define ASSERT_STR_EQ(a, b) ASSERT(strcmp((a), (b)) == 0)

/* ============================================================================
 * Platform Tests
 * ============================================================================ */

TEST(platform_info)
{
    iron_platform_info_t info;

    iron_get_platform_info(&info);
    ASSERT_EQ(info.ptr_size, sizeof(void *));
    ASSERT_EQ(info.word_size, sizeof(void *) * 8);
    ASSERT_EQ(info.endianness, iron_detect_endian());
    ASSERT(info.page_size >= 1024);
}

TEST(endian_detection)
{
    iron_endian_t endian = iron_detect_endian();
    ASSERT(endian == IRON_ENDIAN_LITTLE || endian == IRON_ENDIAN_BIG);
}

TEST(byte_read_write)
{
    static const iron_u8 expected[8] = { 0xF0, 0xDE, 0xBC, 0x9A, 0x78, 0x56, 0x34, 0x12 };
    iron_u8 buf[8];

    /* The helpers must produce and consume little-endian bytes whatever the host byte order. */
    iron_write_u16_le(buf, 0x1234);
    ASSERT(buf[0] == 0x34 && buf[1] == 0x12);
    ASSERT_EQ(iron_read_u16_le(buf), 0x1234);

    iron_write_u32_le(buf, 0x12345678);
    ASSERT(buf[0] == 0x78 && buf[1] == 0x56 && buf[2] == 0x34 && buf[3] == 0x12);
    ASSERT_EQ(iron_read_u32_le(buf), 0x12345678);

    iron_write_u64_le(buf, 0x123456789ABCDEF0ULL);
    ASSERT(memcmp(buf, expected, sizeof(expected)) == 0);
    ASSERT_EQ(iron_read_u64_le(buf), 0x123456789ABCDEF0ULL);
    ASSERT_EQ(iron_read_u32_le(expected + 4), 0x12345678);
}

TEST(size_mul_add)
{
    iron_size result = 7;

    ASSERT(iron_size_mul_add(3, 4, 5, &result) && result == 17);
    ASSERT(iron_size_mul_add(0, SIZE_MAX, 0, &result) && result == 0);
    ASSERT(iron_size_mul_add(SIZE_MAX, 0, 9, &result) && result == 9);
    ASSERT(iron_size_mul_add(SIZE_MAX, 1, 0, &result) && result == SIZE_MAX);
    result = 7;
    ASSERT(!iron_size_mul_add(SIZE_MAX, 1, 1, &result) && result == 7);
    ASSERT(!iron_size_mul_add(SIZE_MAX / 2 + 1, 2, 0, &result) && result == 7);
    ASSERT(!iron_size_mul_add(2, SIZE_MAX / 2, 2, &result) && result == 7);
}

/* ============================================================================
 * Memory Tests
 * ============================================================================ */

TEST(system_allocator)
{
    iron_allocator_t *alloc = iron_system_allocator();
    void *ptr;
    
    ASSERT(alloc != NULL);
    
    ptr = iron_alloc(alloc, 1024);
    ASSERT(ptr != NULL);
    
    iron_free(alloc, ptr, 1024);
}

TEST(arena_allocator)
{
    iron_arena_t arena;
    void *p1, *p2, *p3;
    iron_arena_mark_t mark;
    
    iron_arena_init(&arena, NULL, 4096);
    
    p1 = iron_alloc(&arena.base, 100);
    ASSERT(p1 != NULL);
    
    mark = iron_arena_save(&arena);
    
    p2 = iron_alloc(&arena.base, 200);
    ASSERT(p2 != NULL);
    
    p3 = iron_alloc(&arena.base, 300);
    ASSERT(p3 != NULL);
    
    iron_arena_restore(&arena, mark);
    
    iron_allocator_destroy(&arena.base);
}

/* Frames save and restore marks around allocations that spill into new blocks, again and again: the blocks emptied by a
 * restore are reused or kept in the chain, never lost (the sanitizer builds report a lost block as a leak). */
TEST(arena_reuses_blocks_after_restore)
{
    iron_arena_t arena;
    iron_arena_mark_t mark;
    iron_u32 round;
    iron_u32 i;
    iron_size first_total;

    iron_arena_init(&arena, NULL, 256);
    ASSERT(iron_alloc(&arena.base, 64) != NULL);
    mark = iron_arena_save(&arena);
    first_total = 0;
    for (round = 0; round < 50; round++) {
        for (i = 0; i < 40; i++) {
            iron_u8 *memory = (iron_u8 *)iron_alloc(&arena.base, 100 + (i % 3) * 200);

            ASSERT(memory != NULL);
            memory[0] = (iron_u8)i;
        }
        if (round == 0) {
            first_total = arena.total_allocated;
        }
        iron_arena_restore(&arena, mark);
    }
    /* The same sequence fits in the blocks of the first round. */
    ASSERT_EQ(arena.total_allocated, first_total);
    iron_allocator_destroy(&arena.base);
}

TEST(arena_growing_requests_keep_bounded_memory)
{
    iron_arena_t arena;
    iron_arena_mark_t mark;
    iron_u32 i;
    iron_size largest;

    iron_arena_init(&arena, NULL, 4096);
    mark = iron_arena_save(&arena);
    for (i = 0; i < 2000; i++) {
        iron_size size = 8192 + 64 * (iron_size)i;
        iron_u8 *memory = (iron_u8 *)iron_alloc(&arena.base, size);

        ASSERT(memory != NULL);
        memory[size - 1] = 1;
        iron_arena_restore(&arena, mark);
    }
    /* A too-small empty block is replaced, not kept: what is held stays near the largest single request. */
    largest = 8192 + 64 * (iron_size)1999;
    ASSERT(arena.total_allocated < 2 * largest + 8192);
    iron_allocator_destroy(&arena.base);
}

TEST(arena_aligns_and_rejects_overflowing_sizes)
{
    iron_arena_t arena;
    iron_u32 i;

    iron_arena_init(&arena, NULL, 1024);
    for (i = 0; i < 100; i++) {
        void *memory = iron_alloc_aligned(&arena.base, 1 + i * 7, 16);

        ASSERT(memory != NULL);
        ASSERT_EQ((uintptr_t)memory % 16, 0);
    }
    ASSERT(iron_alloc_aligned(&arena.base, 24, 64) != NULL);
    ASSERT_EQ((uintptr_t)iron_alloc_aligned(&arena.base, 24, 64) % 64, 0);
    ASSERT(iron_alloc(&arena.base, SIZE_MAX - 15) == NULL);
    ASSERT(iron_alloc(&arena.base, SIZE_MAX) == NULL);
    ASSERT(iron_alloc(&arena.base, 32) != NULL);
    iron_allocator_destroy(&arena.base);
}

TEST(platform_random_bytes)
{
    iron_u8 first[600];
    iron_u8 second[600];
    iron_size index;
    iron_size zero_bytes = 0;

    memset(first, 0, sizeof(first));
    memset(second, 0, sizeof(second));
    ASSERT(iron_platform_random_bytes(first, sizeof(first)));
    ASSERT(iron_platform_random_bytes(second, sizeof(second)));
    ASSERT(memcmp(first, second, sizeof(first)) != 0);
    for (index = 0; index < sizeof(first); index++) {
        zero_bytes += first[index] == 0;
    }
    /* About 2 zero bytes expected out of 600; all of them zero would mean the buffer was never filled. */
    ASSERT(zero_bytes < 50);
    ASSERT(iron_platform_random_bytes(first, 0));
}

/* The offset must turn the UTC calendar of an instant into the local calendar the C library gives for it. The instants
 * are now and half a year away, so both seasons are seen; older ones are not compared, because the C library of Windows
 * applies the current year's rules to every year. Instants far from now must only convert. */
TEST(platform_local_utc_offset)
{
    static const iron_i64 distant[] = { 0, -86400, 951782400, 2147483647, 253402300799LL, -62135596800LL };
    iron_i64 utc_ticks;
    iron_i64 local_ticks;
    iron_i64 now;
    iron_size index;

    ASSERT(iron_platform_get_utc_ticks(&utc_ticks));
    /* .NET ticks (100 ns since 0001-01-01) to Unix seconds. */
    now = (utc_ticks - 621355968000000000LL) / 10000000;
    for (index = 0; index < 3; index++) {
        iron_i64 seconds = now + ((iron_i64)index - 1) * 182 * 86400;
        iron_i32 offset = 0;
        iron_bool is_dst = IRON_FALSE;
        time_t instant = (time_t)seconds;
        time_t shifted;
        struct tm local_copy;
        struct tm *expected;
        struct tm *shifted_utc;

        expected = localtime(&instant);
        ASSERT(expected != NULL);
        local_copy = *expected;
        ASSERT(iron_platform_local_utc_offset(seconds, &offset, &is_dst));
        ASSERT(offset > -18 * 3600 && offset < 18 * 3600);
        ASSERT(is_dst == (local_copy.tm_isdst > 0));
        shifted = (time_t)(seconds + offset);
        shifted_utc = gmtime(&shifted);
        ASSERT(shifted_utc != NULL);
        ASSERT(shifted_utc->tm_year == local_copy.tm_year && shifted_utc->tm_mon == local_copy.tm_mon && shifted_utc->tm_mday == local_copy.tm_mday);
        ASSERT(shifted_utc->tm_hour == local_copy.tm_hour && shifted_utc->tm_min == local_copy.tm_min && shifted_utc->tm_sec == local_copy.tm_sec);
    }

    for (index = 0; index < sizeof(distant) / sizeof(distant[0]); index++) {
        iron_i32 offset = 0;
        iron_bool is_dst = IRON_FALSE;

        ASSERT(iron_platform_local_utc_offset(distant[index], &offset, &is_dst));
        ASSERT(offset > -18 * 3600 && offset < 18 * 3600);
    }

    /* The offset of now agrees with the platform's local clock. */
    ASSERT(iron_platform_get_utc_ticks(&utc_ticks) && iron_platform_get_local_ticks(&local_ticks));
    {
        iron_i32 offset = 0;
        iron_bool is_dst = IRON_FALSE;
        iron_i64 difference;

        ASSERT(iron_platform_local_utc_offset((utc_ticks - 621355968000000000LL) / 10000000, &offset, &is_dst));
        difference = (local_ticks - utc_ticks) / 10000000 - offset;
        ASSERT(difference >= -2 && difference <= 2);
    }
    ASSERT(!iron_platform_local_utc_offset(0, NULL, NULL));
}

/* Only the argument checks: real text would go to the host's system log on every run. */
TEST(platform_debug_log)
{
    iron_platform_debug_log(NULL, 0);
    iron_platform_debug_log(NULL, 16);
}

TEST(pool_allocator)
{
    iron_pool_t pool;
    void *objs[100];
    int i;
    
    iron_pool_init(&pool, NULL, 64, 16);
    
    for (i = 0; i < 100; i++) {
        objs[i] = iron_alloc(&pool.base, 64);
        ASSERT(objs[i] != NULL);
    }
    
    for (i = 0; i < 100; i++) {
        iron_free(&pool.base, objs[i], 64);
    }
    
    iron_allocator_destroy(&pool.base);
}

TEST(string_builder)
{
    iron_string_builder_t sb;
    iron_string_view_t sv;
    
    iron_sb_init(&sb, NULL, 16);
    
    iron_sb_append_cstr(&sb, "Hello");
    iron_sb_append_char(&sb, ' ');
    iron_sb_append_cstr(&sb, "World");
    
    sv = iron_sb_view(&sb);
    ASSERT_EQ(sv.length, 11);
    ASSERT(strncmp(sv.data, "Hello World", 11) == 0);
    
    iron_sb_destroy(&sb);
}

TEST(string_builder_caller_buffer)
{
    iron_string_builder_t sb;
    char buffer[8];

    iron_sb_init_buffer(&sb, NULL, buffer, sizeof(buffer));
    iron_sb_append_cstr(&sb, "Hello");
    ASSERT(sb.data == buffer);
    iron_sb_append_cstr(&sb, " World");
    ASSERT(!iron_sb_failed(&sb));
    ASSERT(sb.data != buffer);
    ASSERT_EQ(sb.length, 11);
    ASSERT_STR_EQ(sb.data, "Hello World");
    iron_sb_destroy(&sb);
}

TEST(string_builder_long_printf)
{
    iron_string_builder_t sb;
    char long_text[3000];

    memset(long_text, 'x', sizeof(long_text) - 1);
    long_text[sizeof(long_text) - 1] = '\0';
    iron_sb_init(&sb, NULL, 16);
    iron_sb_printf(&sb, "<%s>", long_text);
    ASSERT(!iron_sb_failed(&sb));
    ASSERT_EQ(sb.length, sizeof(long_text) + 1);
    ASSERT_EQ(sb.data[0], '<');
    ASSERT_EQ(sb.data[sizeof(long_text) - 1], 'x');
    ASSERT_EQ(sb.data[sizeof(long_text)], '>');
    ASSERT_EQ(sb.data[sb.length], '\0');
    iron_sb_destroy(&sb);
}

TEST(hashmap)
{
    iron_hashmap_t map;
    const char *key1 = "key1";
    const char *key2 = "key2";
    int val1 = 100, val2 = 200;
    int result;
    
    iron_hashmap_init(&map, NULL, sizeof(const char*), sizeof(int),
                      iron_hash_string, iron_string_eq);
    
    iron_hashmap_set(&map, &key1, &val1);
    iron_hashmap_set(&map, &key2, &val2);
    
    ASSERT(iron_hashmap_get(&map, &key1, &result));
    ASSERT_EQ(result, 100);
    
    ASSERT(iron_hashmap_get(&map, &key2, &result));
    ASSERT_EQ(result, 200);
    
    ASSERT(iron_hashmap_remove(&map, &key1));
    ASSERT(!iron_hashmap_get(&map, &key1, &result));
    
    iron_hashmap_destroy(&map);
}

/* True when every byte of the range is zero. */
static iron_bool range_is_zero(const unsigned char *memory, iron_size size)
{
    iron_size i;

    for (i = 0; i < size; i++) {
        if (memory[i] != 0) {
            return IRON_FALSE;
        }
    }
    return IRON_TRUE;
}

TEST(platform_virtual_memory)
{
    const iron_size alignment = (iron_size)1 << 20;
    const iron_size size = 4 * alignment;
    iron_platform_info_t info;
    unsigned char *memory;
    iron_size page;

    iron_get_platform_info(&info);
    page = info.page_size;
    ASSERT(iron_platform_reserve(0, alignment) == NULL);
    ASSERT(iron_platform_reserve(size, 3 * page) == NULL);
    ASSERT(iron_platform_reserve(size + 1, alignment) == NULL);

    memory = (unsigned char *)iron_platform_reserve(size, alignment);
    ASSERT(memory != NULL);
    ASSERT_EQ((iron_size)((uintptr_t)memory & (alignment - 1)), 0);

    /* Freshly committed memory, and memory committed again after a decommit, reads as zero. */
    ASSERT(iron_platform_commit(memory, alignment));
    ASSERT(range_is_zero(memory, alignment));
    memset(memory, 0xA5, alignment);
    ASSERT(iron_platform_commit(memory + size - page, page));
    memory[size - 1] = 0x5A;
    ASSERT(iron_platform_decommit(memory, alignment));
    ASSERT(iron_platform_commit(memory, alignment));
    ASSERT(range_is_zero(memory, alignment));
    ASSERT_EQ(memory[size - 1], 0x5A);
    iron_platform_release(memory, size);

    /* An alignment below the page size gives a page-aligned reservation. */
    memory = (unsigned char *)iron_platform_reserve(page, 1);
    ASSERT(memory != NULL);
    ASSERT_EQ((iron_size)((uintptr_t)memory & (page - 1)), 0);
    ASSERT(iron_platform_commit(memory, page));
    ASSERT(range_is_zero(memory, page));
    iron_platform_release(memory, page);
}

/* The pointer set: members found, others not, removal keeps every other member of a probe run reachable (runs wrap
 * around the end of the array once it is crowded), and growth keeps every member. */
TEST(pointer_set)
{
    static iron_u64 storage[3000];
    iron_pointer_set_t set;
    iron_u32 i;

    iron_pointer_set_init(&set, iron_system_allocator());
    ASSERT(!iron_pointer_set_contains(&set, &storage[0]));
    ASSERT(!iron_pointer_set_add(&set, NULL));
    for (i = 0; i < 2000; i++) {
        ASSERT(iron_pointer_set_add(&set, &storage[i]));
    }
    ASSERT(iron_pointer_set_add(&set, &storage[7]));
    ASSERT_EQ(set.count, 2000u);
    for (i = 0; i < 3000; i++) {
        ASSERT_EQ(iron_pointer_set_contains(&set, &storage[i]), i < 2000);
    }
    for (i = 0; i < 2000; i += 2) {
        iron_pointer_set_remove(&set, &storage[i]);
    }
    iron_pointer_set_remove(&set, &storage[2500]);
    ASSERT_EQ(set.count, 1000u);
    for (i = 0; i < 3000; i++) {
        ASSERT_EQ(iron_pointer_set_contains(&set, &storage[i]), i < 2000 && (i % 2) == 1);
    }
    for (i = 0; i < 2000; i += 2) {
        ASSERT(iron_pointer_set_add(&set, &storage[i]));
    }
    for (i = 0; i < 2000; i++) {
        ASSERT(iron_pointer_set_contains(&set, &storage[i]));
    }
    iron_pointer_set_destroy(&set);
    ASSERT_EQ(set.count, 0u);
    ASSERT(!iron_pointer_set_contains(&set, &storage[1]));
}

/* Many keys through growth, then removal of every third one: backward-shift deletion must keep every probe run
 * reachable, and the slot iteration must see exactly the live entries. */
TEST(hashmap_many_keys)
{
    iron_hashmap_t map;
    iron_u32 key;
    iron_u32 value;
    iron_u32 slot;
    iron_u32 live;

    iron_hashmap_init(&map, NULL, sizeof(iron_u32), sizeof(iron_u32), iron_hash_u32, NULL);
    for (key = 1; key <= 5000; key++) {
        value = key * 7;
        ASSERT(iron_hashmap_set(&map, &key, &value));
    }
    for (key = 3; key <= 5000; key += 3) {
        ASSERT(iron_hashmap_remove(&map, &key));
        ASSERT(!iron_hashmap_remove(&map, &key));
    }
    for (key = 1; key <= 5000; key++) {
        iron_bool found = iron_hashmap_get(&map, &key, &value);

        ASSERT_EQ(found, key % 3 != 0);
        if (found) {
            ASSERT_EQ(value, key * 7);
        }
    }
    live = 0;
    for (slot = 0; slot < map.capacity; slot++) {
        if (iron_hashmap_slot_value(&map, slot)) {
            live++;
        }
    }
    ASSERT_EQ(live, 5000 - 5000 / 3);
    ASSERT_EQ(map.count, live);
    iron_hashmap_destroy(&map);
}

/* ============================================================================
 * Type Tests
 * ============================================================================ */

TEST(string_view)
{
    iron_string_view_t sv1 = iron_sv_from_cstr("Hello World");
    iron_string_view_t sv2 = iron_sv_from_cstr("Hello");
    
    ASSERT_EQ(sv1.length, 11);
    ASSERT(iron_sv_starts_with(sv1, sv2));
    
    ASSERT_EQ(iron_sv_find(sv1, 'W'), 6);
    ASSERT_EQ(iron_sv_find(sv1, 'X'), -1);
}

TEST(error_strings)
{
    ASSERT_STR_EQ(iron_error_str(IRON_OK), "Success");
    ASSERT_STR_EQ(iron_error_str(IRON_ERR_OUT_OF_MEMORY), "Out of memory");
    ASSERT_STR_EQ(iron_error_str(IRON_ERR_FILE_NOT_FOUND), "File not found");
    ASSERT_STR_EQ(iron_error_str(IRON_ERR_ARGUMENT_NULL), "Argument cannot be null");
    ASSERT_STR_EQ(iron_error_str(IRON_ERR_ARGUMENT_OUT_OF_RANGE), "Argument is outside the valid range");
}

TEST(element_types)
{
    ASSERT_EQ(iron_element_type_size(IRON_TYPE_I4), 4);
    ASSERT_EQ(iron_element_type_size(IRON_TYPE_I8), 8);
    ASSERT_EQ(iron_element_type_size(IRON_TYPE_R4), 4);
    ASSERT_EQ(iron_element_type_size(IRON_TYPE_R8), 8);
    
    ASSERT(iron_element_type_is_primitive(IRON_TYPE_I4));
    ASSERT(iron_element_type_is_primitive(IRON_TYPE_R8));
    ASSERT(!iron_element_type_is_primitive(IRON_TYPE_CLASS));
    
    ASSERT(iron_element_type_is_reference(IRON_TYPE_STRING));
    ASSERT(iron_element_type_is_reference(IRON_TYPE_CLASS));
    ASSERT(!iron_element_type_is_reference(IRON_TYPE_I4));
}

/* ============================================================================
 * Opcode Tests
 * ============================================================================ */

TEST(opcode_decode)
{
    iron_u8 code1[] = { 0x00 };  /* nop */
    iron_u8 code2[] = { 0x2A };  /* ret */
    iron_u8 code3[] = { 0xFE, 0x01 };  /* ceq */
    iron_u32 size;
    iron_opcode_t op;
    
    op = iron_opcode_decode(code1, &size);
    ASSERT_EQ(op, IRON_CEE_NOP);
    ASSERT_EQ(size, 1);
    
    op = iron_opcode_decode(code2, &size);
    ASSERT_EQ(op, IRON_CEE_RET);
    ASSERT_EQ(size, 1);
    
    op = iron_opcode_decode(code3, &size);
    ASSERT_EQ(op, IRON_CEE_CEQ);
    ASSERT_EQ(size, 2);
}

TEST(opcode_names)
{
    ASSERT_STR_EQ(iron_opcode_name(IRON_CEE_NOP), "nop");
    ASSERT_STR_EQ(iron_opcode_name(IRON_CEE_RET), "ret");
    ASSERT_STR_EQ(iron_opcode_name(IRON_CEE_ADD), "add");
}

TEST(opcode_branch)
{
    ASSERT(iron_opcode_is_branch(IRON_CEE_BR));
    ASSERT(iron_opcode_is_branch(IRON_CEE_BR_S));
    ASSERT(iron_opcode_is_branch(IRON_CEE_BRTRUE));
    ASSERT(!iron_opcode_is_branch(IRON_CEE_NOP));
    ASSERT(!iron_opcode_is_branch(IRON_CEE_ADD));
}

/* ============================================================================
 * Stack Tests
 * ============================================================================ */

TEST(eval_stack)
{
    iron_eval_stack_t stack;
    iron_allocator_t *alloc = iron_system_allocator();
    
    iron_stack_init(&stack, alloc, 64);
    
    iron_stack_push_i32(&stack, 10);
    iron_stack_push_i32(&stack, 20);
    iron_stack_push_i64(&stack, 30);
    
    ASSERT_EQ(stack.size, 3);
    
    ASSERT_EQ(iron_stack_pop_i64(&stack), 30);
    ASSERT_EQ(iron_stack_pop_i32(&stack), 20);
    ASSERT_EQ(iron_stack_pop_i32(&stack), 10);
    
    ASSERT_EQ(stack.size, 0);
    
    iron_stack_destroy(&stack, alloc);
}

/* ============================================================================
 * Threading Tests
 * ============================================================================ */

typedef struct mutex_counter {
    iron_mutex_t *mutex;
    iron_u32 value;
} mutex_counter_t;

static void *add_under_mutex(void *argument)
{
    mutex_counter_t *counter = (mutex_counter_t *)argument;
    iron_u32 i;

    for (i = 0; i < 100000; i++) {
        iron_mutex_lock(counter->mutex);
        counter->value++;
        iron_mutex_unlock(counter->mutex);
    }
    return NULL;
}

static void *increment_thread(void *argument)
{
    volatile iron_i32 *value;

    value = (volatile iron_i32 *)argument;
    iron_atomic_inc_i32(value);
    return argument;
}

TEST(thread_lifecycle)
{
    volatile iron_i32 value;
    iron_thread_t thread;
    iron_result_t result;
    void *thread_result;

    value = 0;
    result = iron_thread_start(&thread, increment_thread, (void *)&value, 0);
    ASSERT(IRON_RESULT_OK(result));

    thread_result = NULL;
    result = iron_thread_join(&thread, &thread_result);
    ASSERT(IRON_RESULT_OK(result));
    ASSERT_EQ(thread_result, (void *)&value);
    ASSERT_EQ(iron_atomic_load_i32(&value), 1);
}

/* The distance from a frame of the thread to its stack's low bound, or 0 when the platform cannot tell the bound. */
static void *measure_stack(void *argument)
{
    iron_size *depth = (iron_size *)argument;
    uintptr_t low;

    *depth = iron_thread_get_stack_low_bound(&low) ? (iron_size)(iron_thread_stack_address() - low) : 0;
    return NULL;
}

/* A thread started with a stack size gets that size, rounded up to whole pages (POSIX) or allocation granules
 * (Windows), which divide 16 MiB, and to the platform's minimum (Wine reserves at least 1 MiB): 16 MiB is above every
 * default stack, and a 256 KiB stack is smaller. A size whose rounding overflows starts no thread. */
TEST(thread_stack_size)
{
    const iron_size small = (iron_size)256 << 10;
    const iron_size large = (iron_size)16 << 20;
    iron_thread_t thread;
    iron_result_t result;
    iron_size small_depth = 0;
    iron_size large_depth = 0;

    ASSERT(IRON_RESULT_OK(iron_thread_start(&thread, measure_stack, &small_depth, small)));
    ASSERT(IRON_RESULT_OK(iron_thread_join(&thread, NULL)));
    ASSERT(IRON_RESULT_OK(iron_thread_start(&thread, measure_stack, &large_depth, large)));
    ASSERT(IRON_RESULT_OK(iron_thread_join(&thread, NULL)));
    if (large_depth != 0) {
        ASSERT(large_depth > large / 2 && large_depth <= large);
        ASSERT(small_depth < large_depth);
    }
    result = iron_thread_start(&thread, measure_stack, &small_depth, (iron_size)-1);
    ASSERT_EQ(result.error, IRON_ERR_INVALID_ARGUMENT);
}

/* A thread that waits until released, then counts itself done. */
typedef struct detached_gate {
    iron_mutex_t mutex;
    iron_cond_t released;
    iron_bool open;
    volatile iron_i32 done;
} detached_gate_t;

static void *wait_at_gate(void *argument)
{
    detached_gate_t *gate = (detached_gate_t *)argument;

    iron_mutex_lock(&gate->mutex);
    while (!gate->open) {
        iron_cond_wait(&gate->released, &gate->mutex);
    }
    iron_mutex_unlock(&gate->mutex);
    iron_atomic_inc_i32(&gate->done);
    return NULL;
}

TEST(thread_detach)
{
    static detached_gate_t gate;
    iron_thread_t running;
    iron_thread_t ended;
    volatile iron_i32 value = 0;
    iron_u32 waited;

    ASSERT(IRON_RESULT_OK(iron_mutex_init(&gate.mutex)));
    ASSERT(IRON_RESULT_OK(iron_cond_init(&gate.released)));
    gate.open = IRON_FALSE;
    iron_atomic_store_i32(&gate.done, 0);

    /* Detached while it runs: it cannot be joined, and it still runs to its end. */
    ASSERT(IRON_RESULT_OK(iron_thread_start(&running, wait_at_gate, &gate, 0)));
    ASSERT(IRON_RESULT_OK(iron_thread_detach(&running)));
    ASSERT(!IRON_RESULT_OK(iron_thread_join(&running, NULL)));
    ASSERT(!IRON_RESULT_OK(iron_thread_detach(&running)));
    iron_mutex_lock(&gate.mutex);
    gate.open = IRON_TRUE;
    iron_cond_broadcast(&gate.released);
    iron_mutex_unlock(&gate.mutex);
    for (waited = 0; waited < 10000 && iron_atomic_load_i32(&gate.done) == 0; waited++) {
        iron_thread_sleep(1);
    }
    ASSERT_EQ(iron_atomic_load_i32(&gate.done), 1);

    /* Detached after it ended. */
    ASSERT(IRON_RESULT_OK(iron_thread_start(&ended, increment_thread, (void *)&value, 0)));
    for (waited = 0; waited < 10000 && iron_atomic_load_i32(&value) == 0; waited++) {
        iron_thread_sleep(1);
    }
    ASSERT(IRON_RESULT_OK(iron_thread_detach(&ended)));
    ASSERT_EQ(iron_atomic_load_i32(&value), 1);
}

TEST(mutex)
{
    iron_mutex_t mutex;
    iron_thread_t thread;
    mutex_counter_t counter;
    iron_u32 i;

    ASSERT(IRON_RESULT_OK(iron_mutex_init(&mutex)));
    counter.mutex = &mutex;
    counter.value = 0;
    ASSERT(IRON_RESULT_OK(iron_thread_start(&thread, add_under_mutex, &counter, 0)));
    for (i = 0; i < 100000; i++) {
        iron_mutex_lock(&mutex);
        counter.value++;
        iron_mutex_unlock(&mutex);
    }
    ASSERT(IRON_RESULT_OK(iron_thread_join(&thread, NULL)));
    ASSERT_EQ(counter.value, 200000);
    iron_mutex_destroy(&mutex);
}

TEST(thread_local_storage)
{
    iron_tls_key_t key;
    iron_result_t result;
    int value;

    value = 42;
    result = iron_tls_create(&key);
    ASSERT(IRON_RESULT_OK(result));
    ASSERT_EQ(iron_tls_get(&key), NULL);
    iron_tls_set(&key, &value);
    ASSERT_EQ(iron_tls_get(&key), &value);
    iron_tls_destroy(&key);
}

TEST(atomics)
{
    volatile iron_i32 val = 0;
    volatile iron_i64 val64 = 0;
    int first;
    int second;
    void *volatile pointer = &first;

    iron_atomic_store_i32(&val, 42);
    ASSERT_EQ(iron_atomic_load_i32(&val), 42);
    ASSERT_EQ(iron_atomic_add_i32(&val, 10), 42);
    ASSERT_EQ(iron_atomic_load_i32(&val), 52);
    ASSERT(iron_atomic_cas_i32(&val, 52, 100));
    ASSERT(!iron_atomic_cas_i32(&val, 52, 200));
    ASSERT_EQ(iron_atomic_exchange_i32(&val, 7), 100);
    ASSERT_EQ(iron_atomic_inc_i32(&val), 7);
    ASSERT_EQ(iron_atomic_dec_i32(&val), 8);
    ASSERT_EQ(iron_atomic_load_i32(&val), 7);

    iron_atomic_store_i64(&val64, 0x100000000LL);
    ASSERT_EQ(iron_atomic_add_i64(&val64, 5), 0x100000000LL);
    ASSERT(iron_atomic_cas_i64(&val64, 0x100000005LL, 9));
    ASSERT_EQ(iron_atomic_exchange_i64(&val64, 12), 9);
    ASSERT_EQ(iron_atomic_load_i64(&val64), 12);

    ASSERT_EQ(iron_atomic_load_ptr(&pointer), &first);
    ASSERT(iron_atomic_cas_ptr(&pointer, &first, &second));
    ASSERT(!iron_atomic_cas_ptr(&pointer, &first, NULL));
    ASSERT_EQ(iron_atomic_exchange_ptr(&pointer, NULL), &second);
    iron_atomic_fence_seq_cst();
}

/* ============================================================================
 * Protected Control Flow Tests
 * ============================================================================ */

static iron_interp_result_t execute_control_flow_instruction(const iron_u8 *code, iron_u32 code_size, iron_u32 *offset)
{
    iron_thread_context_t thread;
    iron_stack_frame_t frame;
    iron_interp_result_t result;

    memset(&thread, 0, sizeof(thread));
    memset(&frame, 0, sizeof(frame));
    frame.code = code;
    frame.code_size = code_size;
    frame.ip = *offset;
    thread.current_frame = &frame;

    result = iron_exec_instruction(&thread);
    *offset = frame.ip;
    return result;
}

/* Classes without fields whose instance size is a given payload size, one per size, for tests that allocate objects of
 * chosen sizes: the collector takes an object's size from its type (design/gc.md section 3.1). */
typedef struct test_blobs {
    iron_exec_context_t *ctx;
    iron_runtime_type_t **types;
    iron_size count;
} test_blobs_t;

static iron_runtime_type_t *test_blob_type(test_blobs_t *blobs, iron_size size)
{
    iron_runtime_type_t **grown;
    iron_runtime_type_t *type;
    iron_size i;

    for (i = 0; i < blobs->count; i++) {
        if (blobs->types[i]->instance_size == size) {
            return blobs->types[i];
        }
    }
    if (size > UINT32_MAX) {
        return NULL;
    }
    /* The list doubles when its count reaches a power of two. */
    if ((blobs->count & (blobs->count - 1u)) == 0) {
        grown = (iron_runtime_type_t **)realloc(blobs->types, (blobs->count ? 2 * blobs->count : 1) * sizeof(*grown));
        if (!grown) {
            return NULL;
        }
        blobs->types = grown;
    }
    type = (iron_runtime_type_t *)calloc(1, sizeof(*type));
    if (!type) {
        return NULL;
    }
    type->kind = IRON_KIND_CLASS;
    type->name = "Blob";
    type->instance_size = (iron_u32)size;
    type->layout_computed = IRON_TRUE;
    type->load_level = IRON_LOAD_COMPLETE;
    blobs->types[blobs->count++] = type;
    return type;
}

/* A zeroed object of payload size bytes; NULL when its type or the object cannot be had. */
static void *test_blob_alloc(test_blobs_t *blobs, iron_size size)
{
    iron_runtime_type_t *type = test_blob_type(blobs, size);

    return type ? iron_gc_alloc_object(&blobs->ctx->gc, type, size) : NULL;
}

static void *test_blob_copy(test_blobs_t *blobs, iron_size size, const void *source)
{
    iron_runtime_type_t *type = test_blob_type(blobs, size);

    return type ? iron_gc_alloc_copy(&blobs->ctx->gc, type, size, source) : NULL;
}

/* Releases the types, after the context that allocated their objects is destroyed. */
static void test_blobs_release(test_blobs_t *blobs, iron_domain_t *domain)
{
    iron_size i;

    for (i = 0; i < blobs->count; i++) {
        iron_gc_type_release(domain->allocator, blobs->types[i]);
        free(blobs->types[i]);
    }
    free(blobs->types);
    memset(blobs, 0, sizeof(*blobs));
}

/* Copies whose source has no root other than the pending copy: each copy reads from the previous, unrooted object,
 * and the last one from inside an object. Every allocation collects (threshold of one byte) and the heap limit is far
 * below the total allocated, so a copy that kept its source unrooted or did not collect fails here. */
TEST(gc_copy_collects_and_keeps_source)
{
    iron_domain_t *domain;
    iron_domain_config_t domain_config;
    iron_exec_context_t *ctx;
    iron_exec_config_t config = IRON_EXEC_DEFAULT_CONFIG;
    test_blobs_t blobs;
    iron_u8 *object;
    iron_u8 *half;
    iron_u32 i;
    iron_u32 j;
    iron_bool intact = IRON_TRUE;

    memset(&domain_config, 0, sizeof(domain_config));
    domain_config.name = "gc-copy";
    domain_config.base_path = ".";
    ASSERT(IRON_RESULT_OK(iron_domain_create(&domain, &domain_config, NULL)));
    config.gc.max_heap_size = 64 * 1024;
    config.gc.threshold = 1;
    ASSERT(IRON_RESULT_OK(iron_exec_create(&ctx, domain, &config)));
    memset(&blobs, 0, sizeof(blobs));
    blobs.ctx = ctx;

    object = (iron_u8 *)test_blob_alloc(&blobs, 64);
    ASSERT(object != NULL);
    for (j = 0; j < 64; j++) {
        object[j] = (iron_u8)(j * 7 + 1);
    }
    for (i = 0; i < 5000 && object; i++) {
        object = (iron_u8 *)test_blob_copy(&blobs, 64, object);
    }
    ASSERT(object != NULL);
    half = (iron_u8 *)test_blob_copy(&blobs, 32, object + 32);
    ASSERT(half != NULL);
    for (j = 0; j < 32 && intact; j++) {
        intact = half[j] == (iron_u8)((j + 32) * 7 + 1);
    }
    ASSERT(intact);

    iron_exec_destroy(ctx);
    test_blobs_release(&blobs, domain);
    iron_domain_destroy(domain);
}

/* Whether the collector knows object and every address of it (its payload, the padding of its cell, and its end) finds
 * it, and no address of its header does. */
static iron_bool object_lookups_hold(iron_gc_t *gc, iron_u8 *object, iron_size extent)
{
    iron_size k;

    if (!iron_gc_is_heap_object(gc, object) || iron_gc_is_heap_object(gc, object + 8)) {
        return IRON_FALSE;
    }
    for (k = 0; k <= extent; k++) {
        if (iron_gc_find_containing_object(gc, object + k) != object) {
            return IRON_FALSE;
        }
    }
    for (k = 1; k < sizeof(iron_gc_header_t); k++) {
        if (iron_gc_find_containing_object(gc, object - k) != NULL) {
            return IRON_FALSE;
        }
    }
    return IRON_TRUE;
}

/* The lookups of the collector against what the objects cover (object_lookups_hold), for payload sizes that fill a
 * cell exactly (whose end is the next cell's start, a block's or a chunk's end), that leave padding or a block tail,
 * that are empty (the end pointer is the start), and around the boundaries of page spans (above 8 KiB) and of large
 * objects with a reservation of their own (above 256 KiB), exact chunk multiples included. After a collection no
 * address of a dead object finds anything, an end pointer whose cell is free finds nothing, and the freed memory is
 * handed out again cleared, with the same lookups. */
TEST(gc_heap_lookups)
{
    enum { COUNT = 6000 };
    static iron_u8 *objects[COUNT];
    static iron_size sizes[COUNT];
    static iron_size extents[COUNT];
    const iron_size header = sizeof(iron_gc_header_t);
    const iron_size cells[] = { 48, 64, 80, 96, 320, 1280, 8192 };
    const iron_size spans[] = { 8193, 3 * 4096, (iron_size)256 << 10, ((iron_size)256 << 10) + 1, (iron_size)1 << 20, ((iron_size)3 << 20) + 5 };
    const iron_size span_count = sizeof(spans) / sizeof(spans[0]);
    const iron_size adjacent_cell = 160;
    iron_domain_config_t domain_config;
    iron_exec_config_t config = IRON_EXEC_DEFAULT_CONFIG;
    iron_exec_context_t *ctx;
    iron_domain_t *domain;
    test_blobs_t blobs;
    iron_gc_handle_t *kept[3];
    iron_u8 *adjacent[3];
    iron_u8 *empty;
    iron_size i;
    iron_size k;
    iron_size reused = 0;
    iron_bool found = IRON_TRUE;

    memset(&domain_config, 0, sizeof(domain_config));
    domain_config.name = "gc-heap";
    domain_config.base_path = ".";
    ASSERT(IRON_RESULT_OK(iron_domain_create(&domain, &domain_config, NULL)));
    config.gc.threshold = (iron_size)1 << 30;
    ASSERT(IRON_RESULT_OK(iron_exec_create(&ctx, domain, &config)));
    memset(&blobs, 0, sizeof(blobs));
    blobs.ctx = ctx;

    /* Three cells in a row of a class nothing else uses: the middle one dies, its neighbours are kept. */
    for (i = 0; i < 3; i++) {
        adjacent[i] = (iron_u8 *)test_blob_alloc(&blobs, adjacent_cell - header);
        ASSERT(adjacent[i] != NULL);
    }
    ASSERT(adjacent[1] == adjacent[0] + adjacent_cell && adjacent[2] == adjacent[1] + adjacent_cell);
    empty = (iron_u8 *)test_blob_alloc(&blobs, 0);
    ASSERT(empty != NULL);
    ASSERT(object_lookups_hold(&ctx->gc, empty, 0));

    for (i = 0; i < COUNT; i++) {
        iron_size cell = cells[i % (sizeof(cells) / sizeof(cells[0]))];
        iron_size before = ctx->gc.stats.current_heap_size;

        sizes[i] = i % 3 == 0 ? cell - header : i % 3 == 1 ? (i * 37) % 9000 : cell > header + 8 ? cell - header - 8 : 8;
        if (i >= COUNT - span_count) {
            sizes[i] = spans[i - (COUNT - span_count)] - header;
        }
        objects[i] = (iron_u8 *)test_blob_alloc(&blobs, sizes[i]);
        ASSERT(objects[i] != NULL);
        extents[i] = ctx->gc.stats.current_heap_size - before - header;
        memset(objects[i], 0xA5, sizes[i]);
    }
    for (i = 0; i < COUNT && found; i++) {
        found = object_lookups_hold(&ctx->gc, objects[i], extents[i]);
    }
    ASSERT(found);
    ASSERT(!iron_gc_is_heap_object(&ctx->gc, &found));
    ASSERT(iron_gc_find_containing_object(&ctx->gc, &found) == NULL);

    kept[0] = iron_gc_handle_alloc(&ctx->gc, objects[1], IRON_GC_HANDLE_NORMAL);
    kept[1] = iron_gc_handle_alloc(&ctx->gc, adjacent[0], IRON_GC_HANDLE_NORMAL);
    kept[2] = iron_gc_handle_alloc(&ctx->gc, adjacent[2], IRON_GC_HANDLE_NORMAL);
    ASSERT(kept[0] != NULL && kept[1] != NULL && kept[2] != NULL);
    iron_gc_collect(&ctx->gc);
    ASSERT(object_lookups_hold(&ctx->gc, objects[1], extents[1]));
    ASSERT(object_lookups_hold(&ctx->gc, adjacent[0], adjacent_cell - header));
    ASSERT(object_lookups_hold(&ctx->gc, adjacent[2], adjacent_cell - header));
    ASSERT(!iron_gc_is_heap_object(&ctx->gc, adjacent[1]));
    ASSERT(iron_gc_find_containing_object(&ctx->gc, adjacent[1] + 1) == NULL);
    ASSERT(iron_gc_find_containing_object(&ctx->gc, adjacent[2] - header) == NULL);
    ASSERT(!iron_gc_is_heap_object(&ctx->gc, empty) && iron_gc_find_containing_object(&ctx->gc, empty) == NULL);
    for (i = 0; i < COUNT && found; i++) {
        if (i == 1) {
            continue;
        }
        found = !iron_gc_is_heap_object(&ctx->gc, objects[i]);
        for (k = 0; k <= extents[i] && found; k++) {
            found = iron_gc_find_containing_object(&ctx->gc, objects[i] + k) == NULL;
        }
    }
    ASSERT(found);

    for (i = 2; i < COUNT && found; i++) {
        iron_u8 *object = (iron_u8 *)test_blob_alloc(&blobs, sizes[i]);

        ASSERT(object != NULL);
        for (k = 0; k < sizes[i] && found; k++) {
            found = object[k] == 0;
        }
        if (found) {
            found = object_lookups_hold(&ctx->gc, object, extents[i]);
            reused += object == objects[i];
        }
    }
    ASSERT(found);
    ASSERT(reused > 0);
    for (i = 0; i < 3; i++) {
        iron_gc_handle_free(&ctx->gc, kept[i]);
    }

    iron_exec_destroy(ctx);
    test_blobs_release(&blobs, domain);
    iron_domain_destroy(domain);
}

/* The heap gives memory back: after a collection that finds tens of megabytes of cells, spans and large objects dead,
 * only the chunks of live objects and config.retained_chunks empty ones (1 MiB each, design/gc.md section 4.1) stay
 * committed, and the second round of the same allocations reuses that memory: it commits no more than the first. */
TEST(gc_heap_returns_memory)
{
    const iron_size chunk = (iron_size)1 << 20;
    iron_domain_config_t domain_config;
    iron_exec_config_t config = IRON_EXEC_DEFAULT_CONFIG;
    iron_exec_context_t *ctx;
    iron_domain_t *domain;
    test_blobs_t blobs;
    iron_gc_handle_t *kept;
    iron_u8 *object;
    iron_size committed[2];
    iron_size limit;
    int round;
    int i;

    memset(&domain_config, 0, sizeof(domain_config));
    domain_config.name = "gc-memory";
    domain_config.base_path = ".";
    ASSERT(IRON_RESULT_OK(iron_domain_create(&domain, &domain_config, NULL)));
    config.gc.threshold = (iron_size)1 << 30;
    ASSERT(IRON_RESULT_OK(iron_exec_create(&ctx, domain, &config)));
    memset(&blobs, 0, sizeof(blobs));
    blobs.ctx = ctx;
    limit = (ctx->gc.config.retained_chunks + 1) * chunk;

    object = (iron_u8 *)test_blob_alloc(&blobs, 100);
    ASSERT(object != NULL);
    kept = iron_gc_handle_alloc(&ctx->gc, object, IRON_GC_HANDLE_NORMAL);
    ASSERT(kept != NULL);
    for (round = 0; round < 2; round++) {
        for (i = 0; i < 40000; i++) {
            ASSERT(test_blob_alloc(&blobs, 1000) != NULL);
        }
        for (i = 0; i < 100; i++) {
            ASSERT(test_blob_alloc(&blobs, (iron_size)100 << 10) != NULL);
        }
        for (i = 0; i < 8; i++) {
            ASSERT(test_blob_alloc(&blobs, (iron_size)2 << 20) != NULL);
        }
        committed[round] = ctx->gc.stats.committed_heap_size;
        ASSERT(committed[round] > 60 * chunk);
        ASSERT_EQ(ctx->gc.stats.collection_count, (iron_u32)round);
        iron_gc_collect(&ctx->gc);
        ASSERT(ctx->gc.stats.committed_heap_size <= limit);
        ASSERT(iron_gc_is_heap_object(&ctx->gc, object));
    }
    ASSERT_EQ(committed[1], committed[0]);
    iron_gc_handle_free(&ctx->gc, kept);

    iron_exec_destroy(ctx);
    test_blobs_release(&blobs, domain);
    iron_domain_destroy(domain);
}

/* The pages of dead spans are handed out again cleared while a live span keeps their paged chunk in use: a span that
 * starts on written pages and runs on into pages never handed out reads as zero throughout, and so does one placed on
 * pages never handed out (design/gc.md section 4.6). */
TEST(gc_heap_span_reuse)
{
    const iron_size header = sizeof(iron_gc_header_t);
    const iron_size page = 4096;
    iron_domain_config_t domain_config;
    iron_exec_config_t config = IRON_EXEC_DEFAULT_CONFIG;
    iron_exec_context_t *ctx;
    iron_domain_t *domain;
    test_blobs_t blobs;
    iron_gc_handle_t *kept;
    iron_u8 *spans[3];
    iron_u8 *reused;
    iron_u8 *fresh;
    iron_size i;
    iron_size k;
    iron_bool zero = IRON_TRUE;

    memset(&domain_config, 0, sizeof(domain_config));
    domain_config.name = "gc-spans";
    domain_config.base_path = ".";
    ASSERT(IRON_RESULT_OK(iron_domain_create(&domain, &domain_config, NULL)));
    config.gc.threshold = (iron_size)1 << 30;
    ASSERT(IRON_RESULT_OK(iron_exec_create(&ctx, domain, &config)));
    memset(&blobs, 0, sizeof(blobs));
    blobs.ctx = ctx;

    for (i = 0; i < 3; i++) {
        spans[i] = (iron_u8 *)test_blob_alloc(&blobs, 10 * page - header);
        ASSERT(spans[i] != NULL);
        memset(spans[i], 0xA5, 10 * page - header);
    }
    ASSERT(spans[1] == spans[0] + 10 * page && spans[2] == spans[1] + 10 * page);
    kept = iron_gc_handle_alloc(&ctx->gc, spans[0], IRON_GC_HANDLE_NORMAL);
    ASSERT(kept != NULL);
    iron_gc_collect(&ctx->gc);
    ASSERT(iron_gc_is_heap_object(&ctx->gc, spans[0]) && !iron_gc_is_heap_object(&ctx->gc, spans[1]));

    reused = (iron_u8 *)test_blob_alloc(&blobs, 25 * page - header);
    ASSERT(reused == spans[1]);
    for (k = 0; k < 25 * page - header && zero; k++) {
        zero = reused[k] == 0;
    }
    ASSERT(zero);
    fresh = (iron_u8 *)test_blob_alloc(&blobs, 10 * page - header);
    ASSERT(fresh == reused + 25 * page);
    for (k = 0; k < 10 * page - header && zero; k++) {
        zero = fresh[k] == 0;
    }
    ASSERT(zero);
    ASSERT(iron_gc_find_containing_object(&ctx->gc, fresh - header) == reused);
    ASSERT(iron_gc_find_containing_object(&ctx->gc, fresh - header + 1) == NULL);
    iron_gc_handle_free(&ctx->gc, kept);

    iron_exec_destroy(ctx);
    test_blobs_release(&blobs, domain);
    iron_domain_destroy(domain);
}

/* Spans are placed first fit, and the runs of free pages too short for a request are passed over: ten spans of ten
 * pages, the odd ones dead, leave holes of ten pages and one run from the last dead span to the end of the chunk; a span
 * of fifteen pages goes to that run, one of ten to the first hole, one of eleven after the fifteen (design/gc.md
 * section 4.6). */
TEST(gc_heap_span_first_fit)
{
    const iron_size header = sizeof(iron_gc_header_t);
    const iron_size page = 4096;
    iron_domain_config_t domain_config;
    iron_exec_config_t config = IRON_EXEC_DEFAULT_CONFIG;
    iron_exec_context_t *ctx;
    iron_domain_t *domain;
    test_blobs_t blobs;
    iron_gc_handle_t *kept[5];
    iron_gc_handle_t *chunk_kept[18];
    iron_u8 *spans[10];
    iron_u8 *chunk_spans[18];
    iron_size i;

    memset(&domain_config, 0, sizeof(domain_config));
    domain_config.name = "gc-first-fit";
    domain_config.base_path = ".";
    ASSERT(IRON_RESULT_OK(iron_domain_create(&domain, &domain_config, NULL)));
    config.gc.threshold = (iron_size)1 << 30;
    ASSERT(IRON_RESULT_OK(iron_exec_create(&ctx, domain, &config)));
    memset(&blobs, 0, sizeof(blobs));
    blobs.ctx = ctx;

    for (i = 0; i < 10; i++) {
        spans[i] = (iron_u8 *)test_blob_alloc(&blobs, 10 * page - header);
        ASSERT(spans[i] != NULL);
        ASSERT(i == 0 || spans[i] == spans[i - 1] + 10 * page);
        if (i % 2 == 0) {
            kept[i / 2] = iron_gc_handle_alloc(&ctx->gc, spans[i], IRON_GC_HANDLE_NORMAL);
            ASSERT(kept[i / 2] != NULL);
        }
    }
    iron_gc_collect(&ctx->gc);
    ASSERT(test_blob_alloc(&blobs, 15 * page - header) == spans[9]);
    ASSERT(test_blob_alloc(&blobs, 10 * page - header) == spans[1]);
    ASSERT(test_blob_alloc(&blobs, 11 * page - header) == spans[9] + 15 * page);
    for (i = 0; i < 5; i++) {
        iron_gc_handle_free(&ctx->gc, kept[i]);
    }
    iron_exec_destroy(ctx);

    /* Three paged chunks of six 40-page spans each (240 of 256 pages). After a collection chunk A has one free span
     * and its 16-page tail, chunk B two adjacent free spans, chunk C its tail only. A 60-page span skips A by its
     * longest free run (40 pages) and lands at B's hole, whichever order the chunks are searched in; a 30-page span
     * takes A's hole; a 20-page one skips A (10 and 16 pages left) and C (16) and lands after the first in B. */
    ASSERT(IRON_RESULT_OK(iron_exec_create(&ctx, domain, &config)));
    blobs.ctx = ctx;
    for (i = 0; i < 18; i++) {
        chunk_spans[i] = (iron_u8 *)test_blob_alloc(&blobs, 40 * page - header);
        ASSERT(chunk_spans[i] != NULL);
        ASSERT(i % 6 == 0 || chunk_spans[i] == chunk_spans[i - 1] + 40 * page);
        chunk_kept[i] = NULL;
        if (i != 1 && i != 7 && i != 8) {
            chunk_kept[i] = iron_gc_handle_alloc(&ctx->gc, chunk_spans[i], IRON_GC_HANDLE_NORMAL);
            ASSERT(chunk_kept[i] != NULL);
        }
    }
    iron_gc_collect(&ctx->gc);
    ASSERT(test_blob_alloc(&blobs, 60 * page - header) == chunk_spans[7]);
    ASSERT(test_blob_alloc(&blobs, 30 * page - header) == chunk_spans[1]);
    ASSERT(test_blob_alloc(&blobs, 20 * page - header) == chunk_spans[7] + 60 * page);
    for (i = 0; i < 18; i++) {
        if (chunk_kept[i]) {
            iron_gc_handle_free(&ctx->gc, chunk_kept[i]);
        }
    }

    iron_exec_destroy(ctx);
    test_blobs_release(&blobs, domain);
    iron_domain_destroy(domain);
}

/* An allocator that fails the next fail_next allocations, then forwards to inner. */
typedef struct test_failing_allocator {
    iron_allocator_t base;
    iron_allocator_t *inner;
    iron_u32 fail_next;
    iron_u32 failures;
} test_failing_allocator_t;

static void *test_failing_alloc(iron_allocator_t *self, iron_size size, iron_size align)
{
    test_failing_allocator_t *allocator = (test_failing_allocator_t *)self;

    if (allocator->fail_next != 0) {
        allocator->fail_next--;
        allocator->failures++;
        return NULL;
    }
    return allocator->inner->vt->alloc(allocator->inner, size, align);
}

static void *test_failing_realloc(iron_allocator_t *self, void *ptr, iron_size old_size, iron_size new_size, iron_size align)
{
    test_failing_allocator_t *allocator = (test_failing_allocator_t *)self;

    return allocator->inner->vt->realloc(allocator->inner, ptr, old_size, new_size, align);
}

static void test_failing_free(iron_allocator_t *self, void *ptr, iron_size size)
{
    test_failing_allocator_t *allocator = (test_failing_allocator_t *)self;

    allocator->inner->vt->free(allocator->inner, ptr, size);
}

static void test_failing_reset(iron_allocator_t *self)
{
    (void)self;
}

static const iron_allocator_vtable_t test_failing_vtable = {
    test_failing_alloc, test_failing_realloc, test_failing_free, test_failing_reset, test_failing_reset
};

/* When the heap cannot get memory for an allocation, it collects and tries once more (design/gc.md section 7): for a
 * large object whose descriptor cannot be allocated, and for a small chunk whose mark bits cannot be (the collection
 * empties the chunk already used, which keeps its bits). Each time one allocation of the collector fails, one
 * collection runs and the allocation succeeds. */
TEST(gc_heap_retries_after_collecting)
{
    const iron_size large = (iron_size)300 << 10;
    iron_domain_config_t domain_config;
    iron_exec_config_t config = IRON_EXEC_DEFAULT_CONFIG;
    iron_exec_context_t *ctx;
    iron_domain_t *domain;
    test_blobs_t blobs;
    test_failing_allocator_t failing;
    iron_u32 collections;
    iron_u32 i;

    memset(&domain_config, 0, sizeof(domain_config));
    domain_config.name = "gc-retry";
    domain_config.base_path = ".";
    ASSERT(IRON_RESULT_OK(iron_domain_create(&domain, &domain_config, NULL)));
    config.gc.threshold = (iron_size)1 << 30;
    ASSERT(IRON_RESULT_OK(iron_exec_create(&ctx, domain, &config)));
    memset(&blobs, 0, sizeof(blobs));
    blobs.ctx = ctx;
    memset(&failing, 0, sizeof(failing));
    failing.base.vt = &test_failing_vtable;
    failing.inner = ctx->gc.allocator;
    ctx->gc.allocator = &failing.base;

    ASSERT(test_blob_alloc(&blobs, 48) != NULL);
    ASSERT(test_blob_alloc(&blobs, large) != NULL);
    collections = ctx->gc.stats.collection_count;
    failing.fail_next = 1;
    ASSERT(test_blob_alloc(&blobs, large) != NULL);
    ASSERT_EQ(failing.failures, 1u);
    ASSERT_EQ(ctx->gc.stats.collection_count, collections + 1);

    failing.fail_next = 1;
    for (i = 0; i < 100000 && failing.failures < 2; i++) {
        ASSERT(test_blob_alloc(&blobs, 48) != NULL);
    }
    ASSERT_EQ(failing.failures, 2u);
    ASSERT_EQ(ctx->gc.stats.collection_count, collections + 2);
    ASSERT(test_blob_alloc(&blobs, 48) != NULL);

    ctx->gc.allocator = failing.inner;
    iron_exec_destroy(ctx);
    test_blobs_release(&blobs, domain);
    iron_domain_destroy(domain);
}

/* An allocator that forwards to inner and records the blocks it hands out and gets back, up to 16 of each. */
typedef struct test_recording_allocator {
    iron_allocator_t base;
    iron_allocator_t *inner;
    void *allocated[16];
    void *freed[16];
    iron_u32 allocations;
    iron_u32 frees;
} test_recording_allocator_t;

static void *test_recording_alloc(iron_allocator_t *self, iron_size size, iron_size align)
{
    test_recording_allocator_t *allocator = (test_recording_allocator_t *)self;
    void *block = allocator->inner->vt->alloc(allocator->inner, size, align);

    if (block && allocator->allocations < 16) {
        allocator->allocated[allocator->allocations] = block;
    }
    allocator->allocations++;
    return block;
}

static void *test_recording_realloc(iron_allocator_t *self, void *ptr, iron_size old_size, iron_size new_size, iron_size align)
{
    test_recording_allocator_t *allocator = (test_recording_allocator_t *)self;

    return allocator->inner->vt->realloc(allocator->inner, ptr, old_size, new_size, align);
}

static void test_recording_free(iron_allocator_t *self, void *ptr, iron_size size)
{
    test_recording_allocator_t *allocator = (test_recording_allocator_t *)self;

    if (allocator->frees < 16) {
        allocator->freed[allocator->frees] = ptr;
    }
    allocator->frees++;
    allocator->inner->vt->free(allocator->inner, ptr, size);
}

static const iron_allocator_vtable_t test_recording_vtable = {
    test_recording_alloc, test_recording_realloc, test_recording_free, test_failing_reset, test_failing_reset
};

/* Real monitors in the sync word next to NO_FINALIZE (design/gc.md section 3.2): the sweep destroys the monitor of a
 * dead object whose NO_FINALIZE flag is set, once, through the flag-free pointer, and only that one; a live object keeps
 * its monitor and its flag, and the monitor still works after the collection. Monitors are aligned to clear the flag. */
TEST(gc_sweep_destroys_monitors)
{
    iron_domain_config_t domain_config;
    iron_exec_config_t config = IRON_EXEC_DEFAULT_CONFIG;
    iron_exec_context_t *ctx;
    iron_domain_t *domain;
    test_blobs_t blobs;
    test_recording_allocator_t recording;
    iron_gc_handle_t *kept;
    void *dead;
    void *live;
    void *bare;
    void *dead_monitor;
    void *live_monitor;
    iron_bool entered;

    memset(&domain_config, 0, sizeof(domain_config));
    domain_config.name = "gc-monitors";
    domain_config.base_path = ".";
    ASSERT(IRON_RESULT_OK(iron_domain_create(&domain, &domain_config, NULL)));
    config.gc.threshold = (iron_size)1 << 30;
    ASSERT(IRON_RESULT_OK(iron_exec_create(&ctx, domain, &config)));
    memset(&blobs, 0, sizeof(blobs));
    blobs.ctx = ctx;
    memset(&recording, 0, sizeof(recording));
    recording.base.vt = &test_recording_vtable;
    recording.inner = ctx->allocator;
    ctx->allocator = &recording.base;

    dead = test_blob_alloc(&blobs, 40);
    live = test_blob_alloc(&blobs, 40);
    bare = test_blob_alloc(&blobs, 40);
    ASSERT(dead && live && bare);
    kept = iron_gc_handle_alloc(&ctx->gc, live, IRON_GC_HANDLE_NORMAL);
    ASSERT(kept != NULL);
    iron_gc_suppress_finalize(dead);
    iron_gc_suppress_finalize(live);
    iron_gc_suppress_finalize(bare);

    ASSERT(IRON_RESULT_OK(iron_monitor_enter(ctx, dead)));
    ASSERT(IRON_RESULT_OK(iron_monitor_exit(ctx, dead)));
    ASSERT_EQ(recording.allocations, 1u);
    dead_monitor = iron_gc_get_sync_block(dead);
    ASSERT(dead_monitor == recording.allocated[0]);
    ASSERT(IRON_RESULT_OK(iron_monitor_enter(ctx, live)));
    ASSERT_EQ(recording.allocations, 2u);
    live_monitor = iron_gc_get_sync_block(live);
    ASSERT(live_monitor == recording.allocated[1]);
    ASSERT(((uintptr_t)dead_monitor & IRON_GC_SYNC_FLAGS) == 0 && ((uintptr_t)live_monitor & IRON_GC_SYNC_FLAGS) == 0);
    ASSERT((IRON_GC_HEADER(dead)->sync & IRON_GC_SYNC_NO_FINALIZE) != 0);
    ASSERT((IRON_GC_HEADER(live)->sync & IRON_GC_SYNC_NO_FINALIZE) != 0);
    ASSERT_EQ(recording.frees, 0u);

    iron_gc_collect(&ctx->gc);
    ASSERT_EQ(recording.frees, 1u);
    ASSERT(recording.freed[0] == dead_monitor);
    ASSERT(!iron_gc_is_heap_object(&ctx->gc, dead) && !iron_gc_is_heap_object(&ctx->gc, bare));
    ASSERT(iron_gc_get_sync_block(live) == live_monitor);
    ASSERT((IRON_GC_HEADER(live)->sync & IRON_GC_SYNC_NO_FINALIZE) != 0);
    entered = IRON_FALSE;
    ASSERT(IRON_RESULT_OK(iron_monitor_is_entered(ctx, live, &entered)));
    ASSERT(entered);
    ASSERT(IRON_RESULT_OK(iron_monitor_exit(ctx, live)));
    ASSERT(IRON_RESULT_OK(iron_monitor_is_entered(ctx, live, &entered)));
    ASSERT(!entered);

    iron_gc_handle_free(&ctx->gc, kept);
    iron_gc_collect(&ctx->gc);
    ASSERT_EQ(recording.frees, 2u);
    ASSERT(recording.freed[1] == live_monitor);
    ASSERT_EQ(recording.allocations, 2u);

    ctx->allocator = recording.inner;
    iron_exec_destroy(ctx);
    test_blobs_release(&blobs, domain);
    iron_domain_destroy(domain);
}

/* The two-word header (design/gc.md sections 3.1 and 3.2): an object needs a type; its size comes from the type, or
 * from the length of an array or a string; the sync word holds the monitor and the NO_FINALIZE flag side by side, and
 * refuses a monitor address that would overwrite the flag; the collection frees objects whose monitor was cleared
 * without touching a monitor. */
TEST(gc_header_words)
{
    static iron_runtime_type_t string_type, element_type;
    static uintptr_t monitor_storage[4];
    iron_domain_config_t domain_config;
    iron_exec_config_t config = IRON_EXEC_DEFAULT_CONFIG;
    iron_exec_context_t *ctx;
    iron_domain_t *domain;
    test_blobs_t blobs;
    iron_u8 *object;
    iron_u8 *text;
    iron_u8 *array;
    iron_u32 length;

    ASSERT_EQ(sizeof(iron_gc_header_t), 2 * sizeof(void *));
    memset(&string_type, 0, sizeof(string_type));
    string_type.kind = IRON_KIND_CLASS;
    string_type.element_type = IRON_TYPE_STRING;
    string_type.instance_size = 8;
    string_type.layout_computed = IRON_TRUE;
    string_type.load_level = IRON_LOAD_COMPLETE;
    memset(&element_type, 0, sizeof(element_type));
    element_type.kind = IRON_KIND_VALUETYPE;
    element_type.instance_size = 2;
    element_type.layout_computed = IRON_TRUE;
    element_type.load_level = IRON_LOAD_COMPLETE;

    memset(&domain_config, 0, sizeof(domain_config));
    domain_config.name = "gc-header";
    domain_config.base_path = ".";
    ASSERT(IRON_RESULT_OK(iron_domain_create(&domain, &domain_config, NULL)));
    config.gc.threshold = (iron_size)1 << 30;
    ASSERT(IRON_RESULT_OK(iron_exec_create(&ctx, domain, &config)));
    memset(&blobs, 0, sizeof(blobs));
    blobs.ctx = ctx;

    ASSERT(iron_gc_alloc_object(&ctx->gc, NULL, 32) == NULL);
    ASSERT_EQ(iron_gc_get_size(NULL), 0u);
    object = (iron_u8 *)test_blob_alloc(&blobs, 40);
    ASSERT(object != NULL);
    ASSERT(iron_gc_get_type(object) == test_blob_type(&blobs, 40));
    ASSERT_EQ(iron_gc_get_size(object), 40u);

    text = (iron_u8 *)iron_gc_alloc_object(&ctx->gc, &string_type, sizeof(iron_u32) + 5 * sizeof(iron_u16));
    ASSERT(text != NULL);
    length = 5;
    memcpy(text, &length, sizeof(length));
    ASSERT_EQ(iron_gc_get_size(text), sizeof(iron_u32) + 5 * sizeof(iron_u16));
    length = 1;
    memcpy(text, &length, sizeof(length));
    ASSERT_EQ(iron_gc_get_size(text), 8u);
    array = (iron_u8 *)iron_gc_alloc_array_raw(&ctx->gc, &element_type, 2, 7);
    ASSERT(array != NULL);
    ASSERT_EQ(iron_gc_get_size(array), (iron_size)((iron_u8 *)iron_array_get_data(array) - array) + 14u);

    iron_gc_suppress_finalize(object);
    ASSERT(iron_gc_get_sync_block(object) == NULL);
    ASSERT(iron_gc_set_sync_block(object, monitor_storage));
    ASSERT(iron_gc_get_sync_block(object) == (void *)monitor_storage);
    ASSERT((IRON_GC_HEADER(object)->sync & IRON_GC_SYNC_NO_FINALIZE) != 0);
    ASSERT(iron_gc_reregister_finalize(&ctx->gc, object));
    ASSERT((IRON_GC_HEADER(object)->sync & IRON_GC_SYNC_NO_FINALIZE) == 0);
    ASSERT(iron_gc_get_sync_block(object) == (void *)monitor_storage);
    iron_gc_suppress_finalize(object);
    ASSERT(!iron_gc_set_sync_block(object, (iron_u8 *)monitor_storage + 1));
    ASSERT(iron_gc_get_sync_block(object) == (void *)monitor_storage);
    ASSERT((IRON_GC_HEADER(object)->sync & IRON_GC_SYNC_NO_FINALIZE) != 0);
    ASSERT(iron_gc_set_sync_block(object, NULL));
    ASSERT(iron_gc_get_sync_block(object) == NULL);
    ASSERT((IRON_GC_HEADER(object)->sync & IRON_GC_SYNC_NO_FINALIZE) != 0);

    iron_gc_collect(&ctx->gc);
    ASSERT_EQ(ctx->gc.stats.object_count, 0u);
    ASSERT(!iron_gc_is_heap_object(&ctx->gc, object) && !iron_gc_is_heap_object(&ctx->gc, text));
    ASSERT(!iron_gc_is_heap_object(&ctx->gc, array));

    iron_exec_destroy(ctx);
    test_blobs_release(&blobs, domain);
    iron_gc_type_release(domain->allocator, &string_type);
    iron_gc_type_release(domain->allocator, &element_type);
    iron_domain_destroy(domain);
}

/* A chain of 1,000,000 one-element object arrays, each holding the previous one, kept by a handle: marking follows the
 * chain from an explicit mark stack, so its depth does not reach the C stack (marking recursed once per link before,
 * and a chain this long overflowed an 8 MB stack). Every link survives the collection. */
TEST(gc_marks_deep_chain)
{
    static iron_runtime_type_t element;
    iron_domain_t *domain;
    iron_domain_config_t domain_config;
    iron_exec_context_t *ctx;
    iron_exec_config_t config = IRON_EXEC_DEFAULT_CONFIG;
    iron_gc_handle_t *head_handle;
    void *head = NULL;
    void *link;
    iron_u32 links = 1000000;
    iron_u32 count;
    iron_u32 i;

    memset(&domain_config, 0, sizeof(domain_config));
    domain_config.name = "gc-deep-chain";
    domain_config.base_path = ".";
    ASSERT(IRON_RESULT_OK(iron_domain_create(&domain, &domain_config, NULL)));
    config.gc.max_heap_size = 0;
    config.gc.threshold = (iron_size)1 << 30;
    ASSERT(IRON_RESULT_OK(iron_exec_create(&ctx, domain, &config)));
    memset(&element, 0, sizeof(element));
    element.kind = IRON_KIND_CLASS;
    element.name = "Link";

    head_handle = iron_gc_handle_alloc(&ctx->gc, NULL, IRON_GC_HANDLE_NORMAL);
    ASSERT(head_handle != NULL);
    for (i = 0; i < links; i++) {
        link = iron_gc_alloc_array_raw(&ctx->gc, &element, sizeof(void *), 1);
        ASSERT(link != NULL);
        memcpy(iron_array_get_data(link), &head, sizeof(head));
        head = link;
        iron_gc_handle_set_target(head_handle, head);
    }
    iron_gc_collect(&ctx->gc);

    count = 0;
    for (link = iron_gc_handle_get_target(head_handle); link; count++) {
        memcpy(&link, iron_array_get_data(link), sizeof(link));
    }
    ASSERT_EQ(count, links);
    ASSERT_EQ(ctx->gc.stats.object_count, links);

    iron_gc_handle_free(&ctx->gc, head_handle);
    iron_exec_destroy(ctx);
    iron_domain_destroy(domain);
}

/* The handle table: slots in chunks of one kind each, freed slots reused, values from managed code checked (only
 * managed handles resolve, and a freed handle's value no longer does once its slot is reused); weak short
 * and weak long handles cleared when their target dies, kept while a strong or pinned handle holds it, and kept when
 * the target is not a heap object (a type descriptor is one, in managed code). */
TEST(gc_handle_table)
{
    static int outside_heap;
    iron_domain_t *domain;
    iron_domain_config_t domain_config;
    iron_exec_context_t *ctx;
    iron_exec_config_t config = IRON_EXEC_DEFAULT_CONFIG;
    iron_gc_handle_t *handles[600];
    iron_gc_handle_t *strong;
    iron_gc_handle_t *pinned;
    iron_gc_handle_t *weak[6];
    iron_gc_handle_t *reused;
    test_blobs_t blobs;
    uintptr_t freed_value;
    void *kept;
    void *held;
    void *dead;
    iron_u32 i;

    memset(&domain_config, 0, sizeof(domain_config));
    domain_config.name = "gc-handles";
    domain_config.base_path = ".";
    ASSERT(IRON_RESULT_OK(iron_domain_create(&domain, &domain_config, NULL)));
    ASSERT(IRON_RESULT_OK(iron_exec_create(&ctx, domain, &config)));
    memset(&blobs, 0, sizeof(blobs));
    blobs.ctx = ctx;

    ASSERT(iron_gc_handle_from_value(&ctx->gc, 1) == NULL);
    for (i = 0; i < 600; i++) {
        handles[i] = iron_gc_handle_alloc_managed(&ctx->gc, NULL, IRON_GC_HANDLE_NORMAL);
        ASSERT(handles[i] != NULL);
        ASSERT(iron_gc_handle_to_value(handles[i]) != 0);
        ASSERT(iron_gc_handle_from_value(&ctx->gc, iron_gc_handle_to_value(handles[i])) == handles[i]);
        ASSERT_EQ(iron_gc_handle_get_type(&ctx->gc, handles[i]), IRON_GC_HANDLE_NORMAL);
    }
    ASSERT(iron_gc_handle_alloc(&ctx->gc, NULL, IRON_GC_HANDLE_TYPE_COUNT) == NULL);
    ASSERT(iron_gc_handle_from_value(&ctx->gc, 0) == NULL);
    ASSERT(iron_gc_handle_from_value(&ctx->gc, UINTPTR_MAX) == NULL);
    ASSERT(iron_gc_handle_from_value(&ctx->gc, (uintptr_t)handles[0]) == NULL);
    for (i = 0; i < 600; i += 2) {
        iron_gc_handle_free(&ctx->gc, handles[i]);
    }
    freed_value = iron_gc_handle_to_value(handles[598]);
    ASSERT(iron_gc_handle_from_value(&ctx->gc, freed_value) == NULL);
    reused = iron_gc_handle_alloc(&ctx->gc, NULL, IRON_GC_HANDLE_NORMAL);
    ASSERT(reused == handles[598]);
    ASSERT(iron_gc_handle_from_value(&ctx->gc, freed_value) == NULL);
    ASSERT(iron_gc_handle_from_value(&ctx->gc, iron_gc_handle_to_value(reused)) == NULL);
    iron_gc_handle_free(&ctx->gc, reused);
    reused = iron_gc_handle_alloc_managed(&ctx->gc, NULL, IRON_GC_HANDLE_NORMAL);
    ASSERT(reused == handles[598]);
    ASSERT(iron_gc_handle_to_value(reused) != freed_value);
    ASSERT(iron_gc_handle_from_value(&ctx->gc, freed_value) == NULL);
    ASSERT(iron_gc_handle_from_value(&ctx->gc, iron_gc_handle_to_value(reused)) == reused);
    iron_gc_handle_free(&ctx->gc, reused);
    for (i = 1; i < 600; i += 2) {
        iron_gc_handle_free(&ctx->gc, handles[i]);
    }

    kept = test_blob_alloc(&blobs, 32);
    ASSERT(kept != NULL);
    strong = iron_gc_handle_alloc(&ctx->gc, NULL, IRON_GC_HANDLE_NORMAL);
    ASSERT(strong != NULL);
    *iron_gc_handle_target_slot(strong) = kept;
    ASSERT(iron_gc_handle_get_target(strong) == kept);
    held = test_blob_alloc(&blobs, 32);
    pinned = iron_gc_handle_alloc(&ctx->gc, held, IRON_GC_HANDLE_PINNED);
    ASSERT(held != NULL && pinned != NULL);
    ASSERT_EQ(iron_gc_handle_get_type(&ctx->gc, pinned), IRON_GC_HANDLE_PINNED);
    dead = test_blob_alloc(&blobs, 32);
    ASSERT(dead != NULL);
    weak[0] = iron_gc_handle_alloc(&ctx->gc, kept, IRON_GC_HANDLE_WEAK);
    weak[1] = iron_gc_handle_alloc(&ctx->gc, held, IRON_GC_HANDLE_WEAK_TRACK);
    weak[2] = iron_gc_handle_alloc(&ctx->gc, dead, IRON_GC_HANDLE_WEAK);
    weak[3] = iron_gc_handle_alloc(&ctx->gc, dead, IRON_GC_HANDLE_WEAK_TRACK);
    weak[4] = iron_gc_handle_alloc(&ctx->gc, &outside_heap, IRON_GC_HANDLE_WEAK);
    weak[5] = iron_gc_handle_alloc(&ctx->gc, &outside_heap, IRON_GC_HANDLE_WEAK_TRACK);
    for (i = 0; i < 6; i++) {
        ASSERT(weak[i] != NULL);
    }
    ASSERT_EQ(iron_gc_handle_get_type(&ctx->gc, weak[3]), IRON_GC_HANDLE_WEAK_TRACK);
    iron_gc_collect(&ctx->gc);
    ASSERT(iron_gc_handle_get_target(weak[0]) == kept);
    ASSERT(iron_gc_handle_get_target(weak[1]) == held);
    ASSERT(iron_gc_handle_get_target(weak[2]) == NULL);
    ASSERT(iron_gc_handle_get_target(weak[3]) == NULL);
    ASSERT(iron_gc_handle_get_target(weak[4]) == (void *)&outside_heap);
    ASSERT(iron_gc_handle_get_target(weak[5]) == (void *)&outside_heap);
    ASSERT_EQ(ctx->gc.stats.object_count, 2u);

    iron_gc_handle_free(&ctx->gc, strong);
    iron_gc_handle_free(&ctx->gc, pinned);
    iron_gc_collect(&ctx->gc);
    ASSERT(iron_gc_handle_get_target(weak[0]) == NULL);
    ASSERT(iron_gc_handle_get_target(weak[1]) == NULL);
    ASSERT_EQ(ctx->gc.stats.object_count, 0u);

    iron_exec_destroy(ctx);
    test_blobs_release(&blobs, domain);
    iron_domain_destroy(domain);
}

/* The roots a test reports through the root visitor (gc_root_visitor_reports). */
typedef struct test_visitor_roots {
    void *reference;
    void *interior;
    void *end_pointer;
    void *outside;
    void *value_storage;
    iron_runtime_type_t *value_type;
} test_visitor_roots_t;

static void test_report_roots(const iron_gc_root_visitor_t *visitor, void *user_data)
{
    test_visitor_roots_t *roots = (test_visitor_roots_t *)user_data;

    visitor->reference(visitor->context, &roots->reference);
    visitor->interior(visitor->context, roots->interior);
    visitor->interior(visitor->context, roots->end_pointer);
    visitor->interior(visitor->context, roots->outside);
    visitor->value(visitor->context, roots->value_storage, roots->value_type);
}

/* The three callbacks of the root visitor (docs/design/gc.md section 6.1), driven through the embedder's root scanner:
 * a reference slot, a managed pointer into an object and one just past its end keep their objects, a managed pointer
 * outside the heap is ignored, and value-type storage keeps what its reference field holds, through the field
 * metadata and then through the descriptor. */
TEST(gc_root_visitor_reports)
{
    static iron_runtime_type_t object_type, ref_struct;
    static iron_runtime_field_t ref_field;
    static iron_runtime_field_t *ref_fields[1];
    static int outside_heap;
    iron_domain_t *domain;
    iron_domain_config_t domain_config;
    iron_exec_context_t *ctx;
    iron_exec_config_t config = IRON_EXEC_DEFAULT_CONFIG;
    test_visitor_roots_t roots;
    test_blobs_t blobs;
    iron_gc_handle_t *weak[5];
    void *objects[5];
    void *value_storage[2];
    iron_u32 pass;
    iron_u32 i;

    memset(&object_type, 0, sizeof(object_type));
    object_type.kind = IRON_KIND_CLASS;
    memset(&ref_field, 0, sizeof(ref_field));
    ref_field.field_type = &object_type;
    ref_field.offset = sizeof(void *);
    ref_fields[0] = &ref_field;
    memset(&ref_struct, 0, sizeof(ref_struct));
    ref_struct.kind = IRON_KIND_VALUETYPE;
    ref_struct.fields = ref_fields;
    ref_struct.field_count = 1;
    ref_struct.layout_computed = IRON_TRUE;
    ref_struct.load_level = IRON_LOAD_COMPLETE;

    memset(&domain_config, 0, sizeof(domain_config));
    domain_config.name = "gc-visitor";
    domain_config.base_path = ".";
    ASSERT(IRON_RESULT_OK(iron_domain_create(&domain, &domain_config, NULL)));
    ASSERT(IRON_RESULT_OK(iron_exec_create(&ctx, domain, &config)));
    memset(&blobs, 0, sizeof(blobs));
    blobs.ctx = ctx;

    for (pass = 0; pass < 2; pass++) {
        for (i = 0; i < 5; i++) {
            objects[i] = test_blob_alloc(&blobs, 32);
            ASSERT(objects[i] != NULL);
            weak[i] = iron_gc_handle_alloc(&ctx->gc, objects[i], IRON_GC_HANDLE_WEAK);
            ASSERT(weak[i] != NULL);
        }
        value_storage[0] = objects[4];
        value_storage[1] = objects[3];
        roots.reference = objects[0];
        roots.interior = (iron_u8 *)objects[1] + 8;
        roots.end_pointer = (iron_u8 *)objects[2] + 32;
        roots.outside = &outside_heap;
        roots.value_storage = value_storage;
        roots.value_type = &ref_struct;
        iron_gc_set_root_scanner(&ctx->gc, test_report_roots, &roots);
        iron_gc_collect(&ctx->gc);
        for (i = 0; i < 4; i++) {
            ASSERT(iron_gc_handle_get_target(weak[i]) == objects[i]);
        }
        ASSERT(iron_gc_handle_get_target(weak[4]) == NULL);
        ASSERT_EQ(ctx->gc.stats.object_count, 4u);

        iron_gc_set_root_scanner(&ctx->gc, NULL, NULL);
        iron_gc_collect(&ctx->gc);
        ASSERT_EQ(ctx->gc.stats.object_count, 0u);
        for (i = 0; i < 5; i++) {
            iron_gc_handle_free(&ctx->gc, weak[i]);
        }
        if (pass == 0) {
            ASSERT(IRON_RESULT_OK(iron_gc_type_prepare(iron_system_allocator(), &ref_struct)));
            ASSERT(ref_struct.gc_descriptor != NULL);
        }
    }
    iron_gc_type_release(iron_system_allocator(), &ref_struct);
    iron_exec_destroy(ctx);
    test_blobs_release(&blobs, domain);
    iron_domain_destroy(domain);
}

/* iron_gc_type_contains_references, CoreCLR's ContainsGCPointers rule behind Marshal.IsPinnable: true when an instance
 * field, inherited or inside an embedded struct, holds a reference, or an array's elements do; checked from field
 * metadata (no descriptor built) and from the descriptor iron_gc_type_prepare builds. */
TEST(gc_type_contains_references)
{
    static iron_runtime_type_t object_type, int_struct, ref_struct, holder, derived, embedding, int_array, ref_struct_array, object_array;
    static iron_runtime_field_t int_field, ref_field, ref_struct_field;
    static iron_runtime_field_t *int_fields[1], *ref_fields[1], *embedding_fields[1];
    iron_runtime_type_t *all[] = { &object_type, &int_struct, &ref_struct, &holder, &derived, &embedding, &int_array, &ref_struct_array, &object_array };
    const iron_bool expected[] = { IRON_FALSE, IRON_FALSE, IRON_TRUE, IRON_TRUE, IRON_TRUE, IRON_TRUE, IRON_FALSE, IRON_TRUE, IRON_TRUE };
    iron_allocator_t *allocator = iron_system_allocator();
    iron_u32 pass;
    iron_u32 i;

    memset(&int_field, 0, sizeof(int_field));
    int_field.element_type = IRON_TYPE_I4;
    memset(&ref_field, 0, sizeof(ref_field));
    ref_field.field_type = &object_type;
    ref_field.offset = 8;
    memset(&ref_struct_field, 0, sizeof(ref_struct_field));
    ref_struct_field.field_type = &ref_struct;
    int_fields[0] = &int_field;
    ref_fields[0] = &ref_field;
    embedding_fields[0] = &ref_struct_field;
    for (i = 0; i < sizeof(all) / sizeof(all[0]); i++) {
        memset(all[i], 0, sizeof(*all[i]));
        all[i]->layout_computed = IRON_TRUE;
        all[i]->load_level = IRON_LOAD_COMPLETE;
    }
    object_type.kind = IRON_KIND_CLASS;
    int_struct.kind = IRON_KIND_VALUETYPE;
    int_struct.fields = int_fields;
    int_struct.field_count = 1;
    ref_struct.kind = IRON_KIND_VALUETYPE;
    ref_struct.fields = ref_fields;
    ref_struct.field_count = 1;
    holder.kind = IRON_KIND_CLASS;
    holder.fields = ref_fields;
    holder.field_count = 1;
    derived.kind = IRON_KIND_CLASS;
    derived.base_type = &holder;
    embedding.kind = IRON_KIND_CLASS;
    embedding.fields = embedding_fields;
    embedding.field_count = 1;
    int_array.kind = IRON_KIND_ARRAY;
    int_array.element = &int_struct;
    ref_struct_array.kind = IRON_KIND_ARRAY;
    ref_struct_array.element = &ref_struct;
    object_array.kind = IRON_KIND_ARRAY;
    object_array.element = &object_type;

    for (pass = 0; pass < 2; pass++) {
        for (i = 0; i < sizeof(all) / sizeof(all[0]); i++) {
            ASSERT_EQ(iron_gc_type_contains_references(all[i]), expected[i]);
        }
        for (i = 0; pass == 0 && i < sizeof(all) / sizeof(all[0]); i++) {
            ASSERT(IRON_RESULT_OK(iron_gc_type_prepare(allocator, all[i])));
            ASSERT(all[i]->gc_descriptor != NULL);
        }
    }
    for (i = 0; i < sizeof(all) / sizeof(all[0]); i++) {
        iron_gc_type_release(allocator, all[i]);
    }
}

TEST(leave_full_width_displacement)
{
    static iron_u8 code[70006];
    iron_u32 offset;

    code[0] = IRON_CEE_LEAVE;
    iron_write_u32_le(code + 1, 70000);
    offset = 0;
    ASSERT_EQ(execute_control_flow_instruction(code, sizeof(code), &offset), IRON_INTERP_OK);
    ASSERT_EQ(offset, 70005);

    code[70000] = IRON_CEE_LEAVE;
    iron_write_u32_le(code + 70001, (iron_u32)(iron_i32)-70005);
    offset = 70000;
    ASSERT_EQ(execute_control_flow_instruction(code, sizeof(code), &offset), IRON_INTERP_OK);
    ASSERT_EQ(offset, 0);
}

TEST(leave_operand_validation)
{
    iron_u8 code[5] = { IRON_CEE_LEAVE, 0, 0, 0, 0 };
    iron_u32 offset;
    iron_u32 length;

    for (length = 1; length < sizeof(code); length++) {
        offset = 0;
        ASSERT_EQ(execute_control_flow_instruction(code, length, &offset), IRON_INTERP_ERROR);
    }

    offset = 0;
    ASSERT_EQ(execute_control_flow_instruction(code, sizeof(code), &offset), IRON_INTERP_ERROR);

    iron_write_u32_le(code + 1, (iron_u32)(iron_i32)-6);
    ASSERT_EQ(execute_control_flow_instruction(code, sizeof(code), &offset), IRON_INTERP_ERROR);

    code[0] = IRON_CEE_LEAVE_S;
    ASSERT_EQ(execute_control_flow_instruction(code, 1, &offset), IRON_INTERP_ERROR);

    code[1] = 3;
    ASSERT_EQ(execute_control_flow_instruction(code, sizeof(code), &offset), IRON_INTERP_ERROR);
}

TEST(endfinally_requires_active_handler)
{
    const iron_u8 code[] = { IRON_CEE_ENDFINALLY };
    iron_u32 offset;

    offset = 0;
    ASSERT_EQ(execute_control_flow_instruction(code, sizeof(code), &offset), IRON_INTERP_ERROR);
}

TEST(fault_preserves_suspended_exception)
{
    const iron_u8 code[] = { IRON_CEE_NOP, IRON_CEE_ENDFINALLY };
    iron_thread_context_t thread;
    iron_exec_context_t context;
    iron_stack_frame_t frame;
    iron_runtime_method_t method;
    iron_method_body_t body;
    iron_exception_clause_t clause;
    iron_u64 exception_storage[2];
    iron_exception_t *exception = (iron_exception_t *)(void *)exception_storage;
    iron_bool entered;
    iron_interp_result_t result;

    memset(&thread, 0, sizeof(thread));
    memset(&context, 0, sizeof(context));
    memset(&frame, 0, sizeof(frame));
    memset(&method, 0, sizeof(method));
    memset(&body, 0, sizeof(body));
    memset(&clause, 0, sizeof(clause));
    memset(exception_storage, 0, sizeof(exception_storage));

    context.allocator = iron_system_allocator();
    thread.exec_ctx = &context;
    thread.current_frame = &frame;
    thread.exception_state.current_exception = exception;
    frame.method = &method;
    frame.code = code;
    frame.code_size = sizeof(code);
    method.body = &body;
    body.exceptions = &clause;
    body.exception_count = 1;
    clause.flags = IRON_EX_CLAUSE_FAULT;
    clause.try_length = 1;
    clause.handler_offset = 1;
    clause.handler_length = 1;

    entered = iron_exec_enter_finally(&thread, 0, 0, 0, exception);
    ASSERT(entered);
    ASSERT_EQ(thread.exception_state.current_exception, NULL);
    ASSERT_EQ(frame.finally_continuation->exception, exception);

    result = iron_exec_instruction(&thread);
    iron_exec_discard_finally(&thread, UINT32_MAX);
    ASSERT_EQ(result, IRON_INTERP_EXCEPTION);
    ASSERT_EQ(thread.exception_state.current_exception, exception);
    ASSERT_EQ(frame.finally_continuation, NULL);
    ASSERT_EQ(frame.flags & IRON_FRAME_FINALLY, 0);
}

/* ============================================================================
 * Assembly Identity Tests
 * ============================================================================ */

static iron_bool token_of(const iron_u8 *key, iron_u32 key_size, const char *expected_hex)
{
    iron_assembly_t assembly;
    iron_u8 token[IRON_PUBLIC_KEY_TOKEN_SIZE];
    iron_u8 direct[IRON_PUBLIC_KEY_TOKEN_SIZE];
    char hex[IRON_PUBLIC_KEY_TOKEN_SIZE * 2 + 1];
    iron_u32 index;

    memset(&assembly, 0, sizeof(assembly));
    assembly.public_key = key;
    assembly.public_key_size = key_size;
    iron_public_key_token(key, key_size, direct);
    if (!iron_assembly_get_public_key_token(&assembly, token) || memcmp(token, direct, sizeof(token)) != 0) {
        return IRON_FALSE;
    }
    for (index = 0; index < IRON_PUBLIC_KEY_TOKEN_SIZE; index++) {
        snprintf(hex + index * 2, 3, "%02x", token[index]);
    }
    return strcmp(hex, expected_hex) == 0;
}

/* The token is the reversed last 8 bytes of the SHA-1 digest; the expected values are the FIPS 180-4 examples ("abc",
 * the two-block 56-byte message), messages of 55, 63 and 64 bytes around the padding boundaries (digests from Python's
 * hashlib), and the ECMA standard key (II.6.2.1.3), whose token is b77a5c561934e089. */
TEST(public_key_tokens)
{
    static const iron_u8 ecma_key[16] = { 0, 0, 0, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0 };
    static const char two_blocks[] = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    iron_u8 counting[64];
    iron_assembly_t unsigned_assembly;
    iron_u8 token[IRON_PUBLIC_KEY_TOKEN_SIZE];
    iron_u32 index;

    for (index = 0; index < sizeof(counting); index++) {
        counting[index] = (iron_u8)index;
    }
    ASSERT(token_of((const iron_u8 *)"abc", 3, "9dd8d09c6cc25078"));
    ASSERT(token_of((const iron_u8 *)two_blocks, (iron_u32)strlen(two_blocks), "f17046e5e52951f9"));
    ASSERT(token_of(counting, sizeof(counting), "c77e916956c6fab8"));
    /* 55 bytes leave room for the length in the last block; 63 bytes push it into a second one. */
    for (index = 0; index < sizeof(counting); index++) {
        counting[index] = (iron_u8)(index * 7 + 3);
    }
    ASSERT(token_of(counting, 55, "bc78b20e93989035"));
    ASSERT(token_of(counting, 63, "3221e893e7f47bfc"));
    ASSERT(token_of(ecma_key, sizeof(ecma_key), "b77a5c561934e089"));

    memset(&unsigned_assembly, 0, sizeof(unsigned_assembly));
    ASSERT(!iron_assembly_get_public_key_token(&unsigned_assembly, token));
}

TEST(assembly_name_matching)
{
    static const iron_u8 ecma_key[16] = { 0, 0, 0, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0 };
    iron_assembly_t assembly;
    iron_assembly_name_t wanted;

    memset(&assembly, 0, sizeof(assembly));
    assembly.name = "Library";
    assembly.culture = "";
    assembly.major_version = 1;
    assembly.minor_version = 2;
    memset(&wanted, 0, sizeof(wanted));
    wanted.name = "library";
    ASSERT(iron_assembly_matches_name(&assembly, &wanted));

    wanted.culture = "neutral";
    ASSERT(iron_assembly_matches_name(&assembly, &wanted));
    wanted.culture = "fr-FR";
    ASSERT(!iron_assembly_matches_name(&assembly, &wanted));
    assembly.culture = "FR-fr";
    ASSERT(iron_assembly_matches_name(&assembly, &wanted));
    wanted.culture = NULL;
    ASSERT(!iron_assembly_matches_name(&assembly, &wanted));
    assembly.culture = NULL;

    wanted.has_version = IRON_TRUE;
    wanted.version[0] = 1;
    wanted.version[1] = 2;
    ASSERT(iron_assembly_matches_name(&assembly, &wanted));
    wanted.version[1] = 1;
    wanted.version[2] = 9;
    ASSERT(iron_assembly_matches_name(&assembly, &wanted));
    wanted.version[1] = 3;
    wanted.version[2] = 0;
    ASSERT(!iron_assembly_matches_name(&assembly, &wanted));
    wanted.has_version = IRON_FALSE;

    /* The binder compares no public key token (CoreCLR's TestCandidateRefMatchesDef): a signed assembly matches by
     * name, culture and version like an unsigned one. */
    assembly.public_key = ecma_key;
    assembly.public_key_size = sizeof(ecma_key);
    ASSERT(iron_assembly_matches_name(&assembly, &wanted));

    wanted.name = "Other";
    ASSERT(!iron_assembly_matches_name(&assembly, &wanted));
}

/* ============================================================================
 * Main
 * ============================================================================ */

int main(void)
{
    printf("IronNet Unit Tests\n");
    printf("==================\n\n");
    
    printf("Platform Tests:\n");
    RUN_TEST(platform_info);
    RUN_TEST(endian_detection);
    RUN_TEST(byte_read_write);
    RUN_TEST(size_mul_add);
    printf("\n");
    
    printf("Memory Tests:\n");
    RUN_TEST(system_allocator);
    RUN_TEST(arena_allocator);
    RUN_TEST(arena_reuses_blocks_after_restore);
    RUN_TEST(arena_growing_requests_keep_bounded_memory);
    RUN_TEST(arena_aligns_and_rejects_overflowing_sizes);
    RUN_TEST(platform_random_bytes);
    RUN_TEST(platform_local_utc_offset);
    RUN_TEST(platform_debug_log);
    RUN_TEST(pool_allocator);
    RUN_TEST(string_builder);
    RUN_TEST(string_builder_long_printf);
    RUN_TEST(string_builder_caller_buffer);
    RUN_TEST(hashmap);
    RUN_TEST(hashmap_many_keys);
    RUN_TEST(pointer_set);
    RUN_TEST(platform_virtual_memory);
    printf("\n");
    
    printf("Type Tests:\n");
    RUN_TEST(string_view);
    RUN_TEST(error_strings);
    RUN_TEST(element_types);
    printf("\n");
    
    printf("Opcode Tests:\n");
    RUN_TEST(opcode_decode);
    RUN_TEST(opcode_names);
    RUN_TEST(opcode_branch);
    printf("\n");
    
    printf("Stack Tests:\n");
    RUN_TEST(eval_stack);
    RUN_TEST(gc_copy_collects_and_keeps_source);
    RUN_TEST(gc_heap_lookups);
    RUN_TEST(gc_heap_returns_memory);
    RUN_TEST(gc_heap_span_reuse);
    RUN_TEST(gc_heap_span_first_fit);
    RUN_TEST(gc_heap_retries_after_collecting);
    RUN_TEST(gc_header_words);
    RUN_TEST(gc_sweep_destroys_monitors);
    RUN_TEST(gc_marks_deep_chain);
    RUN_TEST(gc_handle_table);
    RUN_TEST(gc_type_contains_references);
    RUN_TEST(gc_root_visitor_reports);
    RUN_TEST(leave_full_width_displacement);
    RUN_TEST(leave_operand_validation);
    RUN_TEST(endfinally_requires_active_handler);
    RUN_TEST(fault_preserves_suspended_exception);
    printf("\n");
    
    printf("Assembly Identity Tests:\n");
    RUN_TEST(public_key_tokens);
    RUN_TEST(assembly_name_matching);
    printf("\n");

    printf("Threading Tests:\n");
    RUN_TEST(thread_lifecycle);
    RUN_TEST(thread_stack_size);
    RUN_TEST(thread_detach);
    RUN_TEST(mutex);
    RUN_TEST(thread_local_storage);
    RUN_TEST(atomics);
    printf("\n");
    
    printf("==================\n");
    printf("Results: %d/%d tests passed\n", g_tests_passed, g_tests_run);
    
    return (g_tests_passed == g_tests_run) ? 0 : 1;
}
