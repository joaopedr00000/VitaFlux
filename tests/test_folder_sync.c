#include <assert.h>
#include "folder_sync.h"
int main(void){
 json_t *a=json_loads("[{\"id\":-1,\"name\":null,\"guild_ids\":[\"1\",\"2\",\"999\"]},{\"id\":42,\"name\":\"PC\",\"flags\":1,\"icon\":\"star\",\"guild_ids\":[\"3\",\"888\"]}]",0,NULL);assert(vf_folder_layout_ok(a));
 char ids[2][24]={"1","2"};
 assert(vf_folder_edit(a,VF_FOLDER_CREATE,ids,2,"Vita",0x112233));
 assert(vf_folder_id(vf_folder_find(a,"999"))==-1);
 assert(vf_folder_id(vf_folder_find(a,"888"))==42);
 assert(!strcmp(json_string_value(json_object_get(vf_folder_find(a,"888"),"icon")),"star"));
 assert(vf_folder_edit(a,VF_FOLDER_RENAME,ids,1,"Renamed",0));
 assert(!strcmp(json_string_value(json_object_get(vf_folder_find(a,"2"),"name")),"Renamed"));
 assert(vf_folder_edit(a,VF_FOLDER_REMOVE,ids,1,"",0));assert(vf_folder_id(vf_folder_find(a,"1"))==-1);
 vf_folder_local rows[3]={{"3","local","Local",0},{"1","local","Local",0},{"999","local","Local",0}};
 assert(vf_folder_import(a,rows,3));assert(vf_folder_id(vf_folder_find(a,"3"))==42);assert(vf_folder_id(vf_folder_find(a,"1"))>=0);
 assert(vf_folder_layout_ok(a));json_decref(a);return 0;
}
