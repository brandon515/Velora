#include "core/memory/vmemory.h"

#include "core/logger.h"
#include "core/platform/platform.h"

#include <stdio.h>
#include <string.h>
#include <errno.h>
#ifndef __STDC_NO_ATOMICS__
#include <stdatomic.h>
#endif

#define VERR_UNK 0
#define VERR_OOM 1

typedef struct _memory_state{
  au64 total_allocated;
  au64 tagged_allocations[MEMORY_TAG_END_TAG];
} memory_state;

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
}

void shutdown_memory(){

}

//The reason to process the errno into something velora specific is so that these error codes can propogate when the custom memory allocator is created
void* vallocate_raw(u64 size, memory_tag tag, u8 *out_error_code){
  void* ret_block = platform_allocate(size, FALSE);
  if(ret_block == NULL){
    if(errno == ENOMEM){
      (*out_error_code) = VERR_OOM;
      return NULL;
    }else{
      (*out_error_code) = VERR_UNK;
      return NULL;
    }
  }
  platform_zero_memory(ret_block, size);

  STAT_ADD(vMemState.total_allocated, size);
  STAT_ADD(vMemState.tagged_allocations[tag], size);
  return ret_block;
}

//Vallocate is only used once everything is initiated so we can log correctly here
void* vallocate(u64 size, memory_tag tag){
  if(tag == MEMORY_TAG_UNKNOWN){
    VWARN("Memory tag unknown was used, reclassify soon");
  }
  u8 errCode = 0;
  void* ret_block = vallocate_raw(size, tag, &errCode);
  if(ret_block == NULL){
    if(errCode == VERR_OOM){
      VERROR("Attempted to allocat %llu bytes, not enough memory is remaining", size);
      return NULL;
    }
  }
  return ret_block;
}

void* vreallocate(void *block, u64 old_size, u64 new_size, memory_tag tag){
  void *retPoint = platform_reallocate(block, new_size);
  if(retPoint == NULL){
    return NULL;
  }
  STAT_SUB(vMemState.total_allocated, old_size);
  STAT_SUB(vMemState.tagged_allocations[tag], old_size);
  STAT_ADD(vMemState.total_allocated, new_size);
  STAT_ADD(vMemState.tagged_allocations[tag], new_size);
  return retPoint;
}

void vfree_raw(void* block, u64 size, memory_tag tag){
  platform_free(block, FALSE);
  STAT_SUB(vMemState.total_allocated, size);
  STAT_SUB(vMemState.tagged_allocations[tag], size);
}

void vfree(void* block, u64 size, memory_tag tag){
  vfree_raw(block, size, tag);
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

  char* buffer = platform_allocate(16384, FALSE);
  sprintf(buffer, "%s", "System memory use (tagged):\n");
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
    i32 length = snprintf(buffer+offset, 16384, "%s: %.2f %s\n", memory_tag_strings[i], amount, size_desc);
    offset += length;
  }
  return buffer;
}
