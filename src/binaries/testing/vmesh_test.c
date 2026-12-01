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

/*
 * Issue #83: vmesh_from_gltf sizes its normal and texture coordinate arrays from
 * POSITION's count but fills them from each accessor's own count.
 */
static void test_attribute_count_mismatch_rejected(void) {
  f32 data[36] = {0};
  u16 indices[3] = {0, 1, 2};
  gltf_buffer buffers[2] = {
    {.buffer = (u8*)data, .size = sizeof(data)},
    {.buffer = (u8*)indices, .size = sizeof(indices)},
  };
  gltf_buffer_view views[2] = {{.size = sizeof(data)}, {.size = sizeof(indices), .bufferIndex = 1}};
  gltf_accessor accessors[4] = {
    {.componentType = GLTF_FLOAT, .type = "VEC3", .count = 3},
    {.componentType = GLTF_FLOAT, .type = "VEC3", .count = 12},
    {.componentType = GLTF_FLOAT, .type = "VEC2", .count = 18},
    {.componentType = GLTF_U16, .type = "SCALAR", .count = 3, .bufferViewIndex = 1},
  };
  u64 tex_coords[1] = {2};
  gltf_mesh_primitive primitives[2] = {
    {.attributes = {.position = 0, .normal = 1}, .indicies = 3, .material = U64_MAX, .mode = GLTF_MODE_TRIANGLES},
    {.attributes = {.position = 0, .normal = U64_MAX, .texCoords = tex_coords, .texCount = 1},
     .indicies = 3, .material = U64_MAX, .mode = GLTF_MODE_TRIANGLES},
  };
  for(int i = 0; i < 2; i++) {
    gltf_mesh mesh = {.primitives = &primitives[i], .primitiveCount = 1};
    gltf_object gltf = {
      .buffers = buffers, .bufferCount = 2,
      .bufferViews = views, .bufferViewCount = 2,
      .accessors = accessors, .accessorCount = 4,
      .meshes = &mesh, .meshCount = 1,
    };
    vmesh out = {0};
    b8 converted = vmesh_from_gltf(&gltf, 0, &out);
    CHECK(converted == FALSE, "an attribute whose count differs from POSITION's is rejected");
    if(converted == TRUE) {
      free_vmesh(&out);
    }
  }
}

// Issue #84: a material without a base color texture has textureIndex U64_MAX.
static void test_material_without_texture(void) {
  gltf_image images[1] = {{.uriData = {.width = 1, .height = 1, .size = 4}}};
  gltf_texture textures[1] = {{.source = 0}};
  gltf_material materials[1] = {{.pbrMetallicRoughness = {.baseColorTexture = {.textureIndex = U64_MAX}}}};
  gltf_object gltf = {
    .images = images, .imageCount = 1,
    .textures = textures, .textureCount = 1,
    .materials = materials, .materialCount = 1,
  };
  vmaterial material = {0};
  CHECK(vmaterial_from_gltf(&gltf, 0, &material) == FALSE, "a material with no base color texture is reported");
  CHECK(material.baseColor.pixels == NULL && material.baseColor.size == 0, "the output is left alone");
}

// Issue #85: the material and the glTF object both free the image's pixels.
static void test_material_outlives_gltf(void) {
  const char* json =
    "{\"asset\": {\"version\": \"2.0\"},"
    " \"images\": [{\"uri\": \"vt_mesh_image.png\"}],"
    " \"textures\": [{\"source\": 0}],"
    " \"materials\": [{\"pbrMetallicRoughness\": {\"baseColorTexture\": {\"index\": 0}}}]}";
  REQUIRE(write_test_png("vt_mesh_image.png", 2, 2, 64), "write image");
  REQUIRE(write_test_text_file("vt_mesh_model.gltf", json), "write model");
  gltf_object gltf = {0};
  REQUIRE(import_gltf("vt_mesh_model.gltf", &gltf), "model imports");
  vmaterial material = {0};
  REQUIRE(vmaterial_from_gltf(&gltf, 0, &material), "material converts");
  free_gltf(&gltf);
  CHECK(((u8*)material.baseColor.pixels)[1] == 7, "the material's pixels survive free_gltf");
  free_vmaterial(&material);
}

void vmesh_test(void) {
  RUN_TEST(test_triangle);
  RUN_TEST(test_no_normals);
  RUN_TEST(test_bad_accessors_rejected);
  RUN_TEST(test_allocation_failures);
  RUN_TEST_KNOWN_BUG_WITH(test_attribute_count_mismatch_rejected, 83, KNOWN_BUG_SANITIZER_ONLY);
  RUN_TEST_KNOWN_BUG_WITH(test_material_without_texture, 84, KNOWN_BUG_SANITIZER_ONLY);
  RUN_TEST_KNOWN_BUG_WITH(test_material_outlives_gltf, 85, KNOWN_BUG_SANITIZER_ONLY);
}
