#pragma once

#include "defines.h"
#include "core/core_api.h"


#define FOREACH_MEM_TAG(MEM_TAG)          \
  MEM_TAG(MEMORY_TAG_UNKNOWN)             \
  MEM_TAG(MEMORY_TAG_ARRAY)               \
  MEM_TAG(MEMORY_TAG_DARRAY)              \
  MEM_TAG(MEMORY_TAG_DICT)                \
  MEM_TAG(MEMORY_TAG_RING_QUEUE)          \
  MEM_TAG(MEMORY_TAG_BST)                 \
  MEM_TAG(MEMORY_TAG_STRING)              \
  MEM_TAG(MEMORY_TAG_APPLICATION)         \
  MEM_TAG(MEMORY_TAG_JOB)                 \
  MEM_TAG(MEMORY_TAG_TEXTURE)             \
  MEM_TAG(MEMORY_TAG_MATERIAL_INSTANCE)   \
  MEM_TAG(MEMORY_TAG_GLTF)                \
  MEM_TAG(MEMORY_TAG_RENDERER)            \
  MEM_TAG(MEMORY_TAG_GAME)                \
  MEM_TAG(MEMORY_TAG_TRANSFORM)           \
  MEM_TAG(MEMORY_TAG_ENTITY)              \
  MEM_TAG(MEMORY_TAG_ENTITY_NODE)         \
  MEM_TAG(MEMORY_TAG_SCENE)               \
  MEM_TAG(MEMORY_TAG_INT_MAP)             \
  MEM_TAG(MEMORY_TAG_EVENT_DATA)          \
  MEM_TAG(MEMORY_TAG_INPUT_DATA)          \
  MEM_TAG(MEMORY_TAG_IMAGE)               \
  MEM_TAG(MEMORY_TAG_JSON)                \
  MEM_TAG(MEMORY_TAG_FILE)                \
  MEM_TAG(MEMORY_TAG_ECS)                 \
  MEM_TAG(MEMORY_TAG_LOGGER)              \
  MEM_TAG(MEMORY_TAG_END_TAG)             \

#define GENERATE_ENUM(ENUM) ENUM,
#define GENERATE_STRING(STRING) #STRING,

typedef enum _memory_tag {
  FOREACH_MEM_TAG(GENERATE_ENUM)
} memory_tag;

static const char* memory_tag_strings[] ={
  FOREACH_MEM_TAG(GENERATE_STRING)
};

VCORE_API void initialize_memory();
VCORE_API void shutdown_memory();

VCORE_API void* vallocate_raw(u64 size, memory_tag tag, u8 *out_error_code);
VCORE_API void* vallocate(u64 size, memory_tag tag);
VCORE_API void vfree(void* block, u64 size, memory_tag tag);
VCORE_API void vfree_raw(void* block, u64 size, memory_tag tag);
VCORE_API void* vreallocate(void *block, u64 old_size, u64 new_size, memory_tag tag);
VCORE_API void* vzero_memory(void* block, u64 size);
VCORE_API void* vcopy_memory(void* dest, const void* src, u64 size);
VCORE_API void* vset_memory(void* block, i32 value, u64 size);
VCORE_API void* vmove_memory(void* dest, const void* src, u64 size);

VCORE_API char* get_memory_usage_str();

/*!
 * @brief Total bytes currently allocated through vallocate/vreallocate and not yet freed
 * @return Number of bytes outstanding across every memory tag
 */
VCORE_API u64 get_memory_allocated();

/*!
 * @brief Bytes currently allocated under one memory tag and not yet freed
 * @param tag The memory tag to report on
 * @return Number of bytes outstanding for that tag, or 0 for an out of range tag
 */
VCORE_API u64 get_memory_allocated_by_tag(memory_tag tag);