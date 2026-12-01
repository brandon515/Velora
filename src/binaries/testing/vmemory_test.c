#include "vmemory_test.h"
#include "test_framework.h"
#include "core/memory/vmemory.h"

#ifndef __STDC_NO_THREADS__
#include <threads.h>
#endif

#define MEMORY_SIZE 128

static void test_set_copy_zero(void) {
  u8* test_mem = (u8*)vallocate(MEMORY_SIZE, MEMORY_TAG_APPLICATION);
  REQUIRE(test_mem != NULL, "vallocate returned NULL");

  vset_memory((void*)test_mem, 1, MEMORY_SIZE);
  b8 all_set = TRUE;
  for(int i = 0; i < MEMORY_SIZE; i++){
    all_set = all_set && test_mem[i] == 1;
  }
  CHECK(all_set, "vset_memory did not set every byte to 1");

  u8* copy_mem = (u8*)vallocate(MEMORY_SIZE, MEMORY_TAG_APPLICATION);
  vcopy_memory((void*)copy_mem, (void*)test_mem, MEMORY_SIZE);
  b8 all_copied = TRUE;
  for(int i = 0; i < MEMORY_SIZE; i++){
    all_copied = all_copied && copy_mem[i] == test_mem[i];
  }
  CHECK(all_copied, "vcopy_memory did not copy every byte");

  vzero_memory((void*)test_mem, MEMORY_SIZE);
  b8 all_zero = TRUE;
  for(int i = 0; i < MEMORY_SIZE; i++){
    all_zero = all_zero && test_mem[i] == 0;
  }
  CHECK(all_zero, "vzero_memory did not zero every byte");

  vfree((void*)copy_mem);
  vfree((void*)test_mem);
}

static void test_allocation_tracking(void) {
  u64 before = get_memory_allocated();
  void* block = vallocate(MEMORY_SIZE, MEMORY_TAG_APPLICATION);
  CHECK(get_memory_allocated() == before + MEMORY_SIZE, "vallocate not counted");
  block = vreallocate(block, MEMORY_SIZE * 2);
  REQUIRE(block != NULL, "vreallocate returned NULL");
  CHECK(get_memory_allocated() == before + MEMORY_SIZE * 2, "vreallocate not counted");
  vfree(block);
  CHECK(get_memory_allocated() == before, "vfree not counted");
}

static void test_move_overlapping(void) {
  u8 buf[10] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
  vmove_memory(buf + 2, buf, 6);
  u8 right[10] = {0, 1, 0, 1, 2, 3, 4, 5, 8, 9};
  b8 ok = TRUE;
  for(int i = 0; i < 10; i++) {
    ok = ok && buf[i] == right[i];
  }
  CHECK(ok, "vmove_memory shifts right over an overlapping range");

  u8 buf2[10] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
  vmove_memory(buf2, buf2 + 3, 7);
  u8 left[10] = {3, 4, 5, 6, 7, 8, 9, 7, 8, 9};
  ok = TRUE;
  for(int i = 0; i < 10; i++) {
    ok = ok && buf2[i] == left[i];
  }
  CHECK(ok, "vmove_memory shifts left over an overlapping range");
}

static void test_vallocate_zeroes(void) {
  u8* block = vallocate(MEMORY_SIZE, MEMORY_TAG_APPLICATION);
  REQUIRE(block != NULL, "vallocate returned NULL");
  b8 zero = TRUE;
  for(int i = 0; i < MEMORY_SIZE; i++) {
    zero = zero && block[i] == 0;
  }
  CHECK(zero, "vallocate returns zeroed memory");
  vfree(block);
}

static void test_reallocate_keeps_contents(void) {
  u8* block = vallocate(MEMORY_SIZE, MEMORY_TAG_APPLICATION);
  for(int i = 0; i < MEMORY_SIZE; i++) {
    block[i] = (u8)i;
  }
  block = vreallocate(block, MEMORY_SIZE * 64);
  REQUIRE(block != NULL, "vreallocate returned NULL");
  b8 kept = TRUE;
  for(int i = 0; i < MEMORY_SIZE; i++) {
    kept = kept && block[i] == (u8)i;
  }
  CHECK(kept, "vreallocate keeps the old contents");
  vfree(block);
}

// What the failure handler below saw. Reset by watch_failures.
static u64 failures_seen;
static memory_failure last_failure;

static void record_failure(const memory_failure* failure) {
  failures_seen++;
  last_failure = *failure;
}

static void watch_failures(memory_failure_logger handler) {
  failures_seen = 0;
  last_failure = (memory_failure){0};
  set_memory_failure_handler(handler);
}

// Test cases share a process on Windows, so none may leave its handler or a
// pending failure behind. initialize_logging puts the logger's handler back.
static void stop_watching(void) {
  vmemory_fail_next_allocations(0);
  initialize_logging();
}

static void check_last_failure(u64 requested, memory_tag tag, u64 error_code) {
  CHECK(failures_seen == 1, "the handler is called once");
  CHECK(last_failure.requested == requested, "the handler gets the requested size");
  CHECK(last_failure.tag == tag, "the handler gets the tag");
  CHECK(last_failure.error_code == error_code, "the handler gets the error code");
}

static void test_out_of_memory_is_reported(void) {
  u64 before = get_memory_allocated();
  watch_failures(record_failure);
  vmemory_fail_next_allocations(1);
  void* block = vallocate(MEMORY_SIZE, MEMORY_TAG_GAME);
  CHECK(block == NULL, "vallocate returns NULL");
  check_last_failure(MEMORY_SIZE, MEMORY_TAG_GAME, VMEM_ERR_OUT_OF_MEMORY);
  CHECK(get_memory_allocated() == before, "a failed allocation is not counted");

  block = vallocate(MEMORY_SIZE, MEMORY_TAG_GAME);
  CHECK(block != NULL, "the next allocation succeeds");
  CHECK(failures_seen == 1, "a successful allocation reports nothing");
  vfree(block);
  stop_watching();
}

static void test_failure_without_handler(void) {
  set_memory_failure_handler(NULL);
  vmemory_fail_next_allocations(1);
  CHECK(vallocate(MEMORY_SIZE, MEMORY_TAG_GAME) == NULL, "vallocate returns NULL with no handler set");
  stop_watching();
}

static void test_size_beyond_type_limit(void) {
  watch_failures(record_failure);
  CHECK(vallocate(U64_MAX, MEMORY_TAG_GAME) == NULL, "vallocate returns NULL");
  check_last_failure(U64_MAX, MEMORY_TAG_GAME, VMEM_ERR_BEYOND_TYPE_LIMIT);
  stop_watching();
}

static void test_reallocate_out_of_memory(void) {
  u8* block = vallocate(MEMORY_SIZE, MEMORY_TAG_GAME);
  REQUIRE(block != NULL, "vallocate returned NULL");
  vset_memory(block, 7, MEMORY_SIZE);
  u64 before = get_memory_allocated_by_tag(MEMORY_TAG_GAME);

  watch_failures(record_failure);
  vmemory_fail_next_allocations(1);
  CHECK(vreallocate(block, MEMORY_SIZE * 2) == NULL, "vreallocate returns NULL");
  check_last_failure(MEMORY_SIZE * 2, MEMORY_TAG_GAME, VMEM_ERR_OUT_OF_MEMORY);
  CHECK(get_memory_allocated_by_tag(MEMORY_TAG_GAME) == before, "the old block is still counted");
  b8 kept = TRUE;
  for(int i = 0; i < MEMORY_SIZE; i++) {
    kept = kept && block[i] == 7;
  }
  CHECK(kept, "the old block keeps its contents");
  vfree(block);
  stop_watching();
}

static void test_reallocate_beyond_type_limit(void) {
  void* block = vallocate(MEMORY_SIZE, MEMORY_TAG_GAME);
  REQUIRE(block != NULL, "vallocate returned NULL");
  u64 before = get_memory_allocated();
  watch_failures(record_failure);
  CHECK(vreallocate(block, U64_MAX) == NULL, "vreallocate returns NULL");
  check_last_failure(U64_MAX, MEMORY_TAG_GAME, VMEM_ERR_BEYOND_TYPE_LIMIT);
  CHECK(get_memory_allocated() == before, "the old block is still counted");
  vfree(block);
  stop_watching();
}

static void test_reallocate_null(void) {
  watch_failures(record_failure);
  CHECK(vreallocate(NULL, MEMORY_SIZE) == NULL, "vreallocate returns NULL");
  // There is no block to read a tag from.
  check_last_failure(MEMORY_SIZE, MEMORY_TAG_UNKNOWN, VMEM_ERR_PROVIDED_NULL_POINTER);
  stop_watching();
}

static void test_out_of_range_tag(void) {
  u64 total_before = get_memory_allocated();
  u64 unknown_before = get_memory_allocated_by_tag(MEMORY_TAG_UNKNOWN);
  // The first is the tag just past the counters, the second is far past them.
  memory_tag tags[] = {MEMORY_TAG_END_TAG, (memory_tag)100000};
  for(int i = 0; i < 2; i++) {
    void* block = vallocate(MEMORY_SIZE, tags[i]);
    REQUIRE(block != NULL, "vallocate still allocates");
    CHECK(get_memory_allocated() == total_before + MEMORY_SIZE, "the block is counted in the total");
    CHECK(get_memory_allocated_by_tag(MEMORY_TAG_UNKNOWN) == unknown_before + MEMORY_SIZE, "the block is counted as unknown");
    vfree(block);
    CHECK(get_memory_allocated_by_tag(MEMORY_TAG_UNKNOWN) == unknown_before, "vfree takes it off the unknown tag");
  }
}

static void test_usage_string(void) {
  char* usage = get_memory_usage_str();
  REQUIRE(usage != NULL, "get_memory_usage_str returns a string");
  vfree(usage);

  watch_failures(record_failure);
  vmemory_fail_next_allocations(1);
  CHECK(get_memory_usage_str() == NULL, "get_memory_usage_str returns NULL when it can't allocate");
  CHECK(failures_seen == 1, "the handler is called once");
  stop_watching();
}

static void test_free_null_does_nothing(void) {
  u64 before = get_memory_allocated();
  watch_failures(record_failure);
  vfree(NULL);
  CHECK(failures_seen == 0, "vfree(NULL) reports nothing");
  CHECK(get_memory_allocated() == before, "vfree(NULL) changes no counter");
  stop_watching();
}

static void allocate_in_handler(const memory_failure* failure) {
  failures_seen++;
  // Fails as well, which must not call this handler again. Bounded, so a
  // missing guard is a failed check and not a stack overflow.
  if(failures_seen < 3) {
    vfree(vallocate(MEMORY_SIZE, MEMORY_TAG_LOGGER));
  }
}

static void test_handler_that_fails_to_allocate(void) {
  watch_failures(allocate_in_handler);
  vmemory_fail_next_allocations(2);
  CHECK(vallocate(MEMORY_SIZE, MEMORY_TAG_GAME) == NULL, "vallocate returns NULL");
  CHECK(failures_seen == 1, "a failure inside the handler does not call it again");

  watch_failures(record_failure);
  vmemory_fail_next_allocations(1);
  CHECK(vallocate(MEMORY_SIZE, MEMORY_TAG_GAME) == NULL, "vallocate returns NULL");
  CHECK(failures_seen == 1, "the handler is called again for a later failure");
  stop_watching();
}

#ifndef __STDC_NO_THREADS__
static int fail_one_allocation(void* unused) {
  vmemory_fail_next_allocations(1);
  return vallocate(MEMORY_SIZE, MEMORY_TAG_GAME) == NULL;
}

static u64 failures_on_main;
static u64 failures_on_worker;
static thrd_t handler_thread;

// Runs on the main thread, and fails an allocation on another thread before it
// returns. That failure must be reported even though this thread's guard is up.
static void fail_on_another_thread(const memory_failure* failure) {
  if(!thrd_equal(thrd_current(), handler_thread)) {
    failures_on_worker++;
    return;
  }
  failures_on_main++;
  thrd_t worker;
  if(thrd_create(&worker, fail_one_allocation, NULL) == thrd_success) {
    (void)thrd_join(worker, NULL);
  }
}

static void test_guard_is_per_thread(void) {
  failures_on_main = 0;
  failures_on_worker = 0;
  handler_thread = thrd_current();
  set_memory_failure_handler(fail_on_another_thread);
  vmemory_fail_next_allocations(1);
  CHECK(vallocate(MEMORY_SIZE, MEMORY_TAG_GAME) == NULL, "vallocate returns NULL");
  CHECK(failures_on_main == 1, "the main thread's failure is reported");
  CHECK(failures_on_worker == 1, "another thread's failure is reported while this thread is in the handler");
  stop_watching();
}

#define COUNTER_THREADS 8
#define COUNTER_ROUNDS 100000

static int allocate_and_free_repeatedly(void* unused) {
  for(int i = 0; i < COUNTER_ROUNDS; i++) {
    void* block = vallocate(40, MEMORY_TAG_GLTF);
    vfree(block);
  }
  return 0;
}

/*
 * vgltf frees blocks from its worker threads, so vmemory's counters must stay
 * right when several threads allocate and free at once. Every thread frees
 * everything it allocates, so both counters must end where they started.
 */
static void test_counters_balance_across_threads(void) {
  u64 total_before = get_memory_allocated();
  u64 tag_before = get_memory_allocated_by_tag(MEMORY_TAG_GLTF);
  thrd_t threads[COUNTER_THREADS];
  int started = 0;
  for(int i = 0; i < COUNTER_THREADS; i++) {
    if(thrd_create(&threads[i], allocate_and_free_repeatedly, NULL) == thrd_success) {
      started++;
    }
  }
  REQUIRE(started == COUNTER_THREADS, "every thread starts");
  for(int i = 0; i < started; i++) {
    (void)thrd_join(threads[i], NULL);
  }
  i64 total_drift = (i64)(get_memory_allocated() - total_before);
  if(total_drift != 0) {
    VERROR("    total is off by %lld bytes after %d threads x %d allocate/free pairs", (long long)total_drift, COUNTER_THREADS, COUNTER_ROUNDS);
  }
  CHECK(get_memory_allocated() == total_before, "the total is back where it started");
  CHECK(get_memory_allocated_by_tag(MEMORY_TAG_GLTF) == tag_before, "the GLTF tag is back where it started");
}
#endif

void vmemory_test(void) {
  RUN_TEST(test_set_copy_zero);
  RUN_TEST(test_allocation_tracking);
  RUN_TEST(test_move_overlapping);
  RUN_TEST(test_vallocate_zeroes);
  RUN_TEST(test_reallocate_keeps_contents);
  RUN_TEST(test_out_of_memory_is_reported);
  RUN_TEST(test_failure_without_handler);
  RUN_TEST(test_size_beyond_type_limit);
  RUN_TEST(test_reallocate_out_of_memory);
  RUN_TEST(test_reallocate_beyond_type_limit);
  RUN_TEST(test_reallocate_null);
  RUN_TEST(test_free_null_does_nothing);
  RUN_TEST(test_out_of_range_tag);
  RUN_TEST(test_usage_string);
  RUN_TEST(test_handler_that_fails_to_allocate);
#ifndef __STDC_NO_THREADS__
  RUN_TEST(test_guard_is_per_thread);
  RUN_TEST(test_counters_balance_across_threads);
#endif
}
