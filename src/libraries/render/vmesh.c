#include "render/vmesh.h"
#include "assets/vgltf.h"
#include "core/memory/vmemory.h"
#include "core/logger.h"

static void free_vertex_data(vmesh *mesh){
  vfree(mesh->vertices);
  vfree(mesh->indicies);
}

b8 vmesh_from_gltf(gltf_object *obj, u64 meshIndex, vmesh *outMesh){
  if(meshIndex >= obj->meshCount){
    return FALSE;
  }
  vmesh scratchMesh = {0};
  gltf_mesh mesh = obj->meshes[meshIndex];
  for(int i = 0; i < mesh.primitiveCount; i++){
    gltf_mesh_primitive prim = mesh.primitives[i];
    if(prim.mode != GLTF_MODE_TRIANGLES){
      VERROR("Primitive %d in Mesh %llu is not a triangle mesh mode, Velora currently only supports triangles", i, meshIndex);
      return FALSE;
    }
    if(prim.attributes.position == U64_MAX){
      VERROR("Primitive %d in Mesh %llu does not contain a position for the vertices. Velora currently does not support positionless primitives", i, meshIndex);
      return FALSE;
    }
    VEL_CHECK(gltf_accessor_get_element_count(obj, prim.attributes.position, &scratchMesh.vertexCount));
    scratchMesh.vertices = vallocate(scratchMesh.vertexCount*sizeof(vertex), MEMORY_TAG_RENDERER);
    scratchMesh.indicies = NULL;
    if(scratchMesh.vertices == NULL){
      return FALSE;
    }
    vec3 positions[scratchMesh.vertexCount];
    if(gltf_accessor_get_vec3_array(obj, prim.attributes.position, positions) == FALSE){
      free_vertex_data(&scratchMesh);
      return FALSE;
    }
    vec3 normals[scratchMesh.vertexCount];
    vset_memory(normals, 0, sizeof(vec3)*scratchMesh.vertexCount);
    if(prim.attributes.normal != U64_MAX && gltf_accessor_get_vec3_array(obj, prim.attributes.normal, normals) == FALSE){
      free_vertex_data(&scratchMesh);
      return FALSE;
    }
    vec2 texCoords[scratchMesh.vertexCount];
    vset_memory(texCoords, 0, sizeof(vec2)*scratchMesh.vertexCount);
    if(prim.attributes.texCount >= 1 && gltf_accessor_get_vec2_array(obj, prim.attributes.texCoords[0], texCoords) == FALSE){
      free_vertex_data(&scratchMesh);
      return FALSE;
    }
    for(int i = 0; i < scratchMesh.vertexCount; i++){
      vec3 position = positions[i];
      vec3 normal = normals[i];
      vec2 texCoord = texCoords[i];
      scratchMesh.vertices[i].pos = position;
      scratchMesh.vertices[i].normal = normal;
      scratchMesh.vertices[i].texCoord = texCoord;
    }
    if(gltf_accessor_get_element_count(obj, prim.indicies, &scratchMesh.indexCount) == FALSE){
      free_vertex_data(&scratchMesh);
      return FALSE;
    }
    scratchMesh.indicies = vallocate(scratchMesh.indexCount*sizeof(u32), MEMORY_TAG_RENDERER);
    if(scratchMesh.indicies == NULL || gltf_accessor_get_u32_array(obj, prim.indicies, scratchMesh.indicies) == FALSE){
      free_vertex_data(&scratchMesh);
      return FALSE;
    }
    vmaterial_from_gltf(obj, prim.material, &scratchMesh.material);
    vcopy_memory(outMesh, &scratchMesh, sizeof(vmesh));
  }
  return TRUE;
}

void free_vmesh(vmesh *mesh){
  vfree(mesh->vertices);
  vfree(mesh->indicies);
  free_vmaterial(&mesh->material);
}