#pragma once
#include <jansson.h>
#include <string.h>
#include <stdint.h>
enum {VF_FOLDER_CREATE=0,VF_FOLDER_RENAME=1,VF_FOLDER_REMOVE=2,VF_FOLDER_IMPORT=3};
typedef struct {char id[24],folder[32],name[96];unsigned color;} vf_folder_local;
static inline int vf_folder_id_ok(const char *s){return s&&*s&&strlen(s)<=20&&strspn(s,"0123456789")==strlen(s);}
static inline json_int_t vf_folder_id(json_t *f){json_t *v=json_object_get(f,"id");return json_is_integer(v)?json_integer_value(v):-1;}
static inline int vf_folder_layout_ok(json_t *a){
 if(!json_is_array(a)||json_array_size(a)>100)return 0;
 size_t i,k;json_t *f,*v;json_array_foreach(a,i,f){
  json_t *id=json_object_get(f,"id"),*ids=json_object_get(f,"guild_ids");
  if(!json_is_object(f)||(!json_is_integer(id)&&!json_is_null(id))||vf_folder_id(f)<-1||!json_is_array(ids)||json_array_size(ids)>200)return 0;
  json_array_foreach(ids,k,v)if(!vf_folder_id_ok(json_string_value(v)))return 0;
 }
 return 1;
}
static inline json_t *vf_folder_find(json_t *a,const char *gid){
 size_t i,k;json_t *f,*v;json_array_foreach(a,i,f)json_array_foreach(json_object_get(f,"guild_ids"),k,v)if(!strcmp(json_string_value(v),gid))return f;
 return NULL;
}
static inline json_t *vf_folder_new(json_int_t id,const char *name,unsigned color){
 return json_pack("{s:I,s:o,s:i,s:i,s:s,s:[]}","id",id,"name",name?json_string(name):json_null(),"color",(int)(color&0xffffffu),"flags",0,"icon","folder","guild_ids");
}
static inline int vf_folder_next_id(json_t *a,json_int_t *out){
 for(json_int_t n=1;n<=101;n++){int used=0;size_t i;json_t *f;json_array_foreach(a,i,f)if(vf_folder_id(f)==n){used=1;break;}if(!used){*out=n;return 1;}}return 0;
}
static inline void vf_folder_remove_id(json_t *a,const char *gid){
 size_t i;json_t *f;json_array_foreach(a,i,f){json_t *ids=json_object_get(f,"guild_ids");for(size_t k=0;k<json_array_size(ids);)if(!strcmp(json_string_value(json_array_get(ids,k)),gid))json_array_remove(ids,k);else k++;}
}
static inline void vf_folder_prune(json_t *a){
 for(size_t i=0;i<json_array_size(a);){json_t *f=json_array_get(a,i);if(vf_folder_id(f)>=0&&!json_array_size(json_object_get(f,"guild_ids")))json_array_remove(a,i);else i++;}
}
/* Operate on fresh complete remote layout, including invisible guild IDs. */
static inline int vf_folder_create(json_t *a,const char (*ids)[24],int n,const char *name,unsigned color){
 if(!name||!*name||strlen(name)>95||n<2||n>100)return 0;
 for(int i=0;i<n;i++){if(!vf_folder_id_ok(ids[i]))return 0;for(int k=0;k<i;k++)if(!strcmp(ids[i],ids[k]))return 0;}
 json_int_t id;if(!vf_folder_next_id(a,&id))return 0;
 json_t *f=vf_folder_new(id,name,color);if(!f)return 0;
 for(int i=0;i<n;i++){vf_folder_remove_id(a,ids[i]);if(json_array_append_new(json_object_get(f,"guild_ids"),json_string(ids[i]))<0){json_decref(f);return 0;}}
 vf_folder_prune(a);if(json_array_size(a)>=100){json_decref(f);return 0;}
 return json_array_append_new(a,f)==0;
}
static inline int vf_folder_edit(json_t *a,int op,const char (*ids)[24],int n,const char *name,unsigned color){
 if(!vf_folder_layout_ok(a)||!ids||n<1||!vf_folder_id_ok(ids[0]))return 0;
 if(op==VF_FOLDER_CREATE)return vf_folder_create(a,ids,n,name,color);
 json_t *f=vf_folder_find(a,ids[0]);if(!f||vf_folder_id(f)<0)return 0;
 if(op==VF_FOLDER_RENAME)return name&&*name&&strlen(name)<=95&&json_object_set_new(f,"name",json_string(name))==0;
 if(op!=VF_FOLDER_REMOVE)return 0;
 vf_folder_remove_id(a,ids[0]);vf_folder_prune(a);
 size_t i;json_t *u;json_array_foreach(a,i,u)if(vf_folder_id(u)==-1)break;
 if(i==json_array_size(a)){if(i>=100)return 0;u=vf_folder_new(-1,NULL,0);if(!u||json_array_append_new(a,u)<0)return 0;}
 json_t *list=json_object_get(u,"guild_ids");if(json_array_size(list)>=200)return 0;
 return json_array_append_new(list,json_string(ids[0]))==0;
}
/* Explicit migration only: leave existing named PC groups untouched. */
static inline int vf_folder_import(json_t *a,const vf_folder_local *rows,int n){
 if(!vf_folder_layout_ok(a)||!rows||n<0||n>100)return 0;
 int changed=0;for(int i=0;i<n;i++){
  if(!rows[i].folder[0]||!rows[i].name[0])continue;
  int first=1;for(int k=0;k<i;k++)if(!strcmp(rows[k].folder,rows[i].folder)){first=0;break;}if(!first)continue;
  char ids[100][24];int count=0;for(int k=i;k<n;k++)if(!strcmp(rows[k].folder,rows[i].folder)&&vf_folder_id_ok(rows[k].id)){
   json_t *f=vf_folder_find(a,rows[k].id);if(f&&vf_folder_id(f)>=0)continue;
   memcpy(ids[count++],rows[k].id,24);
  }
  if(count>=2){if(!vf_folder_create(a,ids,count,rows[i].name,rows[i].color))return 0;changed=1;}
 }
 return changed;
}
