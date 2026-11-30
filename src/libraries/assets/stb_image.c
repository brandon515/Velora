#include "defines.h"
#include "core/memory/vmemory.h"
#include "core/asserts.h"

void *stb_vallocate(u64 size){
  return vallocate(size, MEMORY_TAG_IMAGE);
}

// vreallocate has no tag to give a new block, so a NULL block is allocated here.
void *stb_vreallocate(void *block, u64 new_size){
  if(block == NULL){
    return stb_vallocate(new_size);
  }
  return vreallocate(block, new_size);
}

void stb_vfree(void *block){
  vfree(block);
}

#define STBI_ASSERT(x) VASSERT_MSG(x, "STB_Image ran into an error")
#define STBI_MALLOC(sz)           stb_vallocate(sz)
#define STBI_REALLOC(p,newsz)     stb_vreallocate(p,newsz)
#define STBI_FREE(p)              stb_vfree(p)

#define STBI_ASSERT(x) VASSERT_MSG(x, "STB_Image ran into an error")

#define STB_IMAGE_IMPLEMENTATION
#include "assets/stb_image.h"