#include "defines.h"
#include "core/memory/vmemory.h"
#include "core/asserts.h"
void *stb_vallocate(u64 size){ return vallocate(size, MEMORY_TAG_IMAGE); }
void *stb_vreallocate(void *b, u64 n){ return b == NULL ? stb_vallocate(n) : vreallocate(b, n); }
void stb_vfree(void *b){ vfree(b); }
#define STBI_ASSERT(x) VASSERT_MSG(x, "STB_Image ran into an error")
#define STBI_MALLOC(sz)           stb_vallocate(sz)
#define STBI_REALLOC(p,newsz)     stb_vreallocate(p,newsz)
#define STBI_FREE(p)              stb_vfree(p)

#define STBI_ASSERT(x) VASSERT_MSG(x, "STB_Image ran into an error")

#define STB_IMAGE_IMPLEMENTATION
#include "assets/stb_image.h"