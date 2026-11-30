#include "vmesh_test.h"
#include "test_framework.h"
#include "assets/vgltf.h"
#include "render/vmesh.h"

// A triangle: positions and normals are VEC3, texture coordinates VEC2, u16 indices.
typedef struct {
  f32 vectors[9];
  u16 indices[3];
} triangle_data;

static b8 convert_triangle(u64 position_count, u64 normal_index) {
  triangle_data data = {.vectors = {1, 2, 3, 4, 5, 6, 7, 8, 9}, .indices = {0, 1, 2}};
  gltf_buffer buffer = {.buffer = (u8*)&data, .size = sizeof(data)};
  gltf_buffer_view view = {.size = sizeof(data)};
  gltf_accessor accessors[3] = {
    {.componentType = GLTF_FLOAT, .type = "VEC3", .count = position_count},
    {.componentType = GLTF_FLOAT, .type = "VEC2", .count = 3},
    {.componentType = 5123, .type = "SCALAR", .count = 3, .offset = sizeof(data.vectors)},
  };
  u64 tex_coords[1] = {1};
  gltf_mesh_primitive primitive = {
    .attributes = {.position = 0, .normal = normal_index, .texCoords = tex_coords, .texCount = 1},
    .indicies = 2, .material = U64_MAX, .mode = GLTF_MODE_TRIANGLES,
  };
  gltf_mesh mesh = {.primitives = &primitive, .primitiveCount = 1};
  gltf_object gltf = {
    .buffers = &buffer, .bufferCount = 1,
    .bufferViews = &view, .bufferViewCount = 1,
    .accessors = accessors, .accessorCount = 3,
    .meshes = &mesh, .meshCount = 1,
  };
  vmesh out = {0};
  if(vmesh_from_gltf(&gltf, 0, &out) == FALSE) {
    return FALSE;
  }
  CHECK(out.vertexCount == 3 && out.indexCount == 3, "counts");
  CHECK(out.vertices[1].pos.x == 4 && out.vertices[2].texCoord.y == 6 && out.indicies[2] == 2, "values");
  CHECK(out.vertices[1].normal.x == (normal_index == U64_MAX ? 0 : 4), "normals");
  free_vmesh(&out);
  return TRUE;
}

static void test_triangle(void) {
  CHECK(convert_triangle(3, 0) == TRUE, "mesh with normals converts");
}

static void test_no_normals(void) {
  CHECK(convert_triangle(3, U64_MAX) == TRUE, "mesh without normals converts");
}

static void test_bad_accessors_rejected(void) {
  CHECK(convert_triangle(400, U64_MAX) == FALSE, "positions past the buffer are rejected");
  CHECK(convert_triangle(3, 2) == FALSE, "normals that aren't VEC3 are rejected");
}

static b8 convert(void) {
  return convert_triangle(3, 0);
}

static void test_allocation_failures(void) {
  check_every_allocation_failure(convert);
}

void vmesh_test(void) {
  RUN_TEST(test_triangle);
  RUN_TEST(test_no_normals);
  RUN_TEST(test_bad_accessors_rejected);
  RUN_TEST(test_allocation_failures);
}
