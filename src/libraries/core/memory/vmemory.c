#include "core/memory/vmemory.h"

#include "core/platform/platform.h"
#include "defines.h"

#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <stdalign.h>
#ifndef __STDC_NO_THREADS__
#include <threads.h>
#endif
#ifndef __STDC_NO_ATOMICS__
#include <stdatomic.h>
#endif

typedef struct _memory_state{
  au64 total_allocated;
  au64 tagged_allocations[MEMORY_TAG_END_TAG];
  memory_failure_logger logger;
} memory_state;

typedef struct _memory_header{
  alignas(16) u64 size;
  memory_tag tag;
} memory_header;
STATIC_ASSERT(sizeof(memory_header) % 16 == 0, "The header must be aligned on 16 bytes, SIMD calls mandate it");

static memory_state vMemState;

// The counters are shared by every thread that allocates (vgltf frees from its
// worker threads), so every update and read is atomic. Relaxed ordering is
// enough: they are statistics and order nothing else.
#ifdef __STDC_NO_ATOMICS__
#define STAT_ADD(counter, amount) __atomic_fetch_add(&(counter), (amount), __ATOMIC_RELAXED)
#define STAT_SUB(counter, amount) __atomic_fetch_sub(&(counter), (amount), __ATOMIC_RELAXED)
#define STAT_READ(counter) __atomic_load_n(&(counter), __ATOMIC_RELAXED)
#else
#define STAT_ADD(counter, amount) atomic_fetch_add_explicit(&(counter), (amount), memory_order_relaxed)
#define STAT_SUB(counter, amount) atomic_fetch_sub_explicit(&(counter), (amount), memory_order_relaxed)
#define STAT_READ(counter) atomic_load_explicit(&(counter), memory_order_relaxed)
#endif



void initialize_memory(){
  vMemState.total_allocated = 0;
  for(int i = 0; i < MEMORY_TAG_END_TAG; i++){
    vMemState.tagged_allocations[i] = 0;
  }
  vMemState.logger = NULL;
}

void set_memory_failure_handler(memory_failure_logger logger){
  vMemState.logger = logger;
}

void shutdown_memory(){

}

#ifdef VELORA_MEMORY_FAULT_INJECTION
#ifdef __STDC_NO_THREADS__
static u64 pending_failures = 0;
#else
static thread_local u64 pending_failures = 0;
#endif

void vmemory_fail_next_allocations(u64 count){
  pending_failures = count;
}

static au64 fail_first;
static au64 fail_count;
static au64 calls_made;
static au64 failures_injected;

void vmemory_fail_allocations_from(u64 first, u64 count){
  fail_first = first;
  fail_count = count;
  calls_made = 0;
  failures_injected = 0;
}

u64 vmemory_failures_injected(void){
  return STAT_READ(failures_injected);
}

static b8 take_injected_failure(){
  u64 call = STAT_ADD(calls_made, 1);
  u64 first = STAT_READ(fail_first);
  if(call >= first && call-first < STAT_READ(fail_count)){
    STAT_ADD(failures_injected, 1);
    errno = ENOMEM;
    return TRUE;
  }
  if(pending_failures == 0){
    return FALSE;
  }
  pending_failures--;
  errno = ENOMEM;
  return TRUE;
}
#else
#define take_injected_failure() FALSE
#endif

static void report_failure(u64 size, memory_tag tag, u64 err_code){
  if(vMemState.logger == NULL){
    return;
  }
  #ifdef __STDC_NO_THREADS__
  static b8 is_recursing = FALSE;
  #else
  static thread_local b8 is_recursing = FALSE;
  #endif
  if(is_recursing == TRUE){
    return;
  }
  is_recursing = TRUE;
  memory_failure failInfo = {
    .tag = tag,
    .requested = size,
    .error_code = err_code,
  };
  vMemState.logger(&failInfo);
  is_recursing = FALSE;
}

// Safe to call before logging starts: a failure is only reported once a
// handler has been set.
void* vallocate(u64 size, memory_tag tag){
  // The tag indexes the counters, so one that doesn't exist counts as unknown.
  if(tag >= MEMORY_TAG_END_TAG){
    tag = MEMORY_TAG_UNKNOWN;
  }
  if(size > U64_MAX-sizeof(memory_header)){
    report_failure(size, tag, VMEM_ERR_BEYOND_TYPE_LIMIT);
    return NULL;
  }
  u64 total_size = size+sizeof(memory_header);
  memory_header* ret_block = take_injected_failure() ? NULL : platform_allocate(total_size, FALSE);

  if(ret_block == NULL){
    u64 error_code = VMEM_ERR_UNK;
    if(errno == ENOMEM){
      error_code = VMEM_ERR_OUT_OF_MEMORY;
    }
    report_failure(size, tag, error_code);
    return NULL;
  }

  platform_zero_memory(ret_block, total_size);
  ret_block->size = size;
  ret_block->tag = tag;
  STAT_ADD(vMemState.total_allocated, size);
  STAT_ADD(vMemState.tagged_allocations[tag], size);
  return ret_block+1;
}

void* vreallocate(void *block, u64 new_size){
  if(block == NULL){
    report_failure(new_size, MEMORY_TAG_UNKNOWN, VMEM_ERR_PROVIDED_NULL_POINTER);
    return NULL;
  }
  memory_header *old_head = block-sizeof(memory_header);
  u64 old_size = old_head->size;
  memory_tag tag = old_head->tag;
  if(new_size > U64_MAX-sizeof(memory_header)){
    report_failure(new_size, tag, VMEM_ERR_BEYOND_TYPE_LIMIT);
    return NULL;
  }
  void *retPoint = take_injected_failure() ? NULL : platform_reallocate((void*)old_head, new_size+sizeof(memory_header));
  if(retPoint == NULL){
    u64 error_code = VMEM_ERR_UNK;
    if(errno == ENOMEM){
      error_code = VMEM_ERR_OUT_OF_MEMORY;
    }
    report_failure(new_size, tag, error_code);
    return NULL;
  }
  memory_header *new_head = (memory_header*)retPoint;
  new_head->size = new_size;
  new_head->tag = tag;

  STAT_SUB(vMemState.total_allocated, old_size);
  STAT_SUB(vMemState.tagged_allocations[tag], old_size);
  STAT_ADD(vMemState.total_allocated, new_size);
  STAT_ADD(vMemState.tagged_allocations[tag], new_size);
  return retPoint+sizeof(memory_header);
}

void vfree(void* block){
  if(block == NULL){
    return;
  }
  memory_header* total_block = block-sizeof(memory_header);
  STAT_SUB(vMemState.total_allocated, total_block->size);
  STAT_SUB(vMemState.tagged_allocations[total_block->tag], total_block->size);
  platform_free(total_block, FALSE);
}

void* vzero_memory(void* block, u64 size){
  platform_zero_memory(block, size);
  return block;
}

void* vcopy_memory(void* dest, const void* src, u64 size){
  platform_copy_memory(dest, src, size);
  return dest;
}

void* vset_memory(void* block, i32 value, u64 size){
  platform_set_memory(block, value, size);
  return block;
}

void* vmove_memory(void* dest, const void* src, u64 size){
  return platform_move_memory(dest, src, size);
}

u64 get_memory_allocated() {
  return STAT_READ(vMemState.total_allocated);
}

u64 get_memory_allocated_by_tag(memory_tag tag) {
  if(tag >= MEMORY_TAG_END_TAG){
    return 0;
  }
  return STAT_READ(vMemState.tagged_allocations[tag]);
}

char* get_memory_usage_str(){
  const u64 kib = 1024;
  const u64 mib = kib * 1024;
  const u64 gib = mib * 1024;

  const u64 capacity = 16384;
  char* buffer = vallocate(capacity, MEMORY_TAG_STRING);
  if(buffer == NULL){
    return NULL;
  }
  (void)snprintf(buffer, capacity, "%s", "System memory use (tagged):\n");
  u64 offset = strlen(buffer);
  for(int i = 0; i < MEMORY_TAG_END_TAG; i++){
    char size_desc[4] = "Xib";
    u64 bytes = STAT_READ(vMemState.tagged_allocations[i]);
    float amount = bytes;
    if(bytes > gib){
      size_desc[0] = 'g';
      amount /= gib;
    }else if(bytes > mib){
      size_desc[0] = 'm';
      amount /= mib;
    }else if(bytes > kib){
      size_desc[0] = 'k';
      amount /= kib;
    }else{
      size_desc[0] = 'b';
      size_desc[1] = 0;
    }
    i32 length = snprintf(buffer+offset, capacity-offset, "%s: %.2f %s\n", memory_tag_strings[i], amount, size_desc);
    if(length < 0 || (u64)length >= capacity-offset){
      break; // snprintf already cut the string off at the end of the buffer
    }
    offset += length;
  }
  return buffer;
}
