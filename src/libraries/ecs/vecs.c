#include "ecs/vecs.h"
#include "core/memory/vmemory.h"

static entity_component_system componentLists;
static b8 ECS_INIT = FALSE;

b8 initilize_entity_component_system(){
  if(ECS_INIT == TRUE){
    return FALSE;
  }
  componentLists.list = darray_new(sizeof(vcomponent_list));
  if(componentLists.list == NULL){
    return FALSE;
  }
  for(int i = 0; i < VELORA_MAX_OBJECTS; i++){
    componentLists.entities[i] = 0;
  }
  ECS_INIT = TRUE;
  return TRUE;
}

u64 create_new_entity(){
  for(int i = 0; i < VELORA_MAX_OBJECTS; i++){
    if(componentLists.entities[i] == 0){
      return i;
    }
  }
  return U64_MAX;
}

b8 get_component_list(vcomponent_list *outList, vcomponent_type requestedType){
  if(ECS_INIT == FALSE){
    return FALSE;
  }
  vcomponent_list *compLists = componentLists.list->data;
  for(int i = 0; i < componentLists.list->length; i++){
    if(compLists[i].type == requestedType){
      vcopy_memory(outList, &compLists[i], sizeof(vcomponent_list));
      return TRUE;
    }
  }
  return FALSE;
}

void* get_component_data(u64 entityID, vcomponent_type compType){
  if(ECS_INIT == FALSE || entityID >= VELORA_MAX_OBJECTS){
    return NULL;
  }
  vcomponent_list compList;
  if(get_component_list(&compList, compType) == FALSE){
    return NULL;
  }
  iterator it = darray_create_iterator(compList.data);
  vcomponent *dat;
  while(iterator_next(&it, (void**)&dat)){
    if(dat->entityID == entityID){
      return dat->data;
    }
  }
  return NULL;
}

b8 attach_component(vcomponent_type compType, u64 entityID, u64 dataSize, void *data){
  if(ECS_INIT == FALSE || entityID >= VELORA_MAX_OBJECTS){
    return FALSE;
  }
  vcomponent_list compTypeList;
  vcomponent newComp = {
    .data = vallocate(dataSize, MEMORY_TAG_ECS),
    .dataSize = dataSize,
    .entityID = entityID,
  };
  if(newComp.data == NULL){
    return FALSE;
  }
  vcopy_memory(newComp.data, data, dataSize);
  if(get_component_list(&compTypeList, compType) == FALSE){
    vcomponent_list newList = {
      .type = compType,
      .data = darray_new(sizeof(vcomponent)),
    };
    if(
      newList.data == NULL ||
      darray_push(newList.data, &newComp) == NULL ||
      darray_push(componentLists.list, &newList) == NULL
    ){
      darray_free(newList.data);
      vfree(newComp.data);
      return FALSE;
    }
    componentLists.entities[entityID] += 1;
    return TRUE;
  }
  iterator it = darray_create_iterator(compTypeList.data);
  vcomponent *comp;
  while(iterator_next(&it, (void**)&comp)){
    if(comp->entityID == newComp.entityID){
      vfree(newComp.data);
      return FALSE;
    }
    if(comp->entityID > newComp.entityID){
      u64 i = iterator_index_of_last_Item(&it);
      if(darray_insert(compTypeList.data, &newComp, i) == NULL){
        vfree(newComp.data);
        return FALSE;
      }
      componentLists.entities[entityID] += 1;
      return TRUE;
    }
  }
  // If we got here, that means comp has the highest entityID in the list, just push it to the end
  if(darray_push(compTypeList.data, &newComp) == NULL){
    vfree(newComp.data);
    return FALSE;
  }
  componentLists.entities[entityID] += 1;
  return TRUE;
}

void free_component(vcomponent comp){
  vfree(comp.data);
}

void free_component_list(vcomponent_list compList){
  vcomponent *comps = compList.data->data;
  for(int i = 0; i < compList.data->length; i++){
    free_component(comps[i]);
  }
  darray_free(compList.data);
}

b8 shutdown_entity_component_system(){
  if(ECS_INIT == FALSE){
    return FALSE;
  }
  vcomponent_list *compLists = componentLists.list->data;
  for(int i = 0; i < componentLists.list->length; i++){
    free_component_list(compLists[i]);
  }
  darray_free(componentLists.list);
  ECS_INIT = FALSE;
  return TRUE;
}

b8 delete_component(vcomponent_type type, u64 entityID){
  if(ECS_INIT == FALSE || entityID >= VELORA_MAX_OBJECTS){
    return FALSE;
  }
  vcomponent_list compTypeList;
  if(get_component_list(&compTypeList, type) == FALSE){
    return FALSE;
  }
  vcomponent *comps = compTypeList.data->data;
  for(int i = 0; i < compTypeList.data->length; i++){
    if(comps[i].entityID == entityID){
      free_component(comps[i]);
      darray_delete(compTypeList.data, i);
      componentLists.entities[entityID] -= 1;
      return TRUE;
    }
  }
  return FALSE;
}

b8 get_components(vcomponent_type type, darray** outList){
  if(ECS_INIT == FALSE){
    return FALSE;
  }
  vcomponent_list *data = componentLists.list->data;
  for(int i = 0; i < componentLists.list->length; i++){
    if(data[i].type == type){
      (*outList) = data[i].data;
      return TRUE;
    }
  }
  return FALSE;
}

b8 delete_entity(u64 entityID){
  if(ECS_INIT == FALSE || entityID >= VELORA_MAX_OBJECTS || componentLists.entities[entityID] == 0){
    return FALSE;
  }
  vcomponent_list *compTypeList = componentLists.list->data;
  for(int i = 0; i < componentLists.list->length; i++){
    vcomponent *components = compTypeList[i].data->data;
    for(int j = 0; j < compTypeList[i].data->length; j++){
      if(components[j].entityID == entityID){
        free_component(components[j]);
        darray_delete(compTypeList[i].data, j);
        break;
      }
    }
  }
  componentLists.entities[entityID] = 0;
  return TRUE;
}