#include "vimage_test.h"
#include "test_framework.h"
#include "assets/vimage.h"

#define PNG_PATH "vt_image.png"

static void check_png(u32 width, u32 height, u32 chunk_size) {
  REQUIRE(write_test_png(PNG_PATH, width, height, chunk_size), "write image");
  velora_pixels pixels = {0};
  b8 ok = import_pixels(PNG_PATH, &pixels);
  remove_test_file(PNG_PATH);
  REQUIRE(ok == TRUE, "image imports");
  CHECK(pixels.width == width && pixels.height == height, "size");
  REQUIRE(pixels.size == (u64)width * height * 4, "4 bytes per pixel");
  const u8* bytes = (const u8*)pixels.pixels;
  b8 same = TRUE;
  for(u64 i = 0; i < pixels.size; i++) {
    same = same && bytes[i] == (u8)(i * 7);
  }
  CHECK(same, "every byte is what was written");
  free_pixels(&pixels);
}

static void test_single_chunk(void) {
  check_png(4, 4, 65536);
}

/*
 * stb_image grows its buffer as it reads IDAT chunks. The allocator shim in stb_image.c used to
 * reallocate a pointer into the middle of the block.
 */
static void test_many_chunks(void) {
  check_png(120, 120, 3000);
}

static void test_missing_file(void) {
  velora_pixels pixels = {0};
  CHECK(import_pixels("vt_image_missing.png", &pixels) == FALSE, "missing file fails");
}

static b8 import_image(void) {
  velora_pixels pixels = {0};
  if(import_pixels(PNG_PATH, &pixels) == FALSE) {
    return FALSE;
  }
  free_pixels(&pixels);
  return TRUE;
}

static void test_allocation_failures(void) {
  REQUIRE(write_test_png(PNG_PATH, 120, 120, 3000), "write image");
  check_every_allocation_failure(import_image);
  remove_test_file(PNG_PATH);
}

void vimage_test(void) {
  RUN_TEST(test_single_chunk);
  RUN_TEST(test_many_chunks);
  RUN_TEST(test_missing_file);
  RUN_TEST(test_allocation_failures);
}
