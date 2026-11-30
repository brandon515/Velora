#include "core/container/map.h"
#include "core/container/darray.h"
#include "core/memory/vmemory.h"

int_map* map_new(u64 item_size){
  int_map* ret_map = vallocate(sizeof(int_map), MEMORY_TAG_INT_MAP);
  if(ret_map == NULL){
    return NULL;
  }
  ret_map->data = darray_new(item_size);
  ret_map->keys = darray_new(sizeof(u64));
  if(ret_map->data == NULL || ret_map->keys == NULL){
    map_free(ret_map);
    return NULL;
  }
  return ret_map;
}

u64 map_get_index(int_map* map, u64 key){
  int key_index = -1;
  u64* map_keys = (u64*)map->keys->data;
  for(int i = 0; i < map->keys->length; i++){
    if(map_keys[i] == key){
      key_index = i;
      break;
    }
  }
  return key_index;
}

b8 map_get_item(int_map* map, u64 key, void* dest){
  int key_index = map_get_index(map, key);
  if(key_index == -1){
    return FALSE;
  }
  vcopy_memory(dest, map->data->data+(map->data->stride*key_index), map->data->stride);
  return TRUE;
}

b8 map_set_item(int_map* map, u64 key, void* item){
  int key_index = map_get_index(map, key);
  if(key_index != -1){ // The key does exist, replace the current thing with the new thing
    vcopy_memory(map->data->data+(map->data->stride*key_index), item, map->data->stride);
    return TRUE;
  }
  // The key doesn't exist, just slam it into the end
  if(darray_push(map->keys, &key) == NULL){
    return FALSE;
  }
  if(darray_push(map->data, item) == NULL){
    // Take the key back out so keys and data stay in step
    darray_delete(map->keys, map->keys->length-1);
    return FALSE;
  }
  return TRUE;
}

void map_free(int_map* map){
  if(map == NULL){
    return;
  }
  darray_free(map->data);
  darray_free(map->keys);
  vfree(map);
}
