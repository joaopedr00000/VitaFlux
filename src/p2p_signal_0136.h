#pragma once
#include <jansson.h>
#include <string.h>
/* Protocol parsing only. No direct network media starts from these helpers. */
enum vf_mesh_type { VF_MESH_INVALID, VF_MESH_OFFER, VF_MESH_ANSWER, VF_MESH_ICE, VF_MESH_NEED_OFFER, VF_MESH_TRACKS, VF_MESH_WANT };
static inline int vf_mesh_counter(json_t *v){return json_is_integer(v)&&json_integer_value(v)>=0&&json_integer_value(v)<=9007199254740991LL;}
static inline int vf_mesh_string(json_t *v,size_t max){return json_is_string(v)&&json_string_length(v)<=max;}
static inline int vf_mesh_conn(json_t *v){return vf_mesh_string(v,96)&&json_string_length(v)>0;}
static inline enum vf_mesh_type vf_mesh_parse(json_t *d){
 const char *t=json_string_value(json_object_get(d,"t"));if(!t)return VF_MESH_INVALID;
 if(!strcmp(t,"offer")||!strcmp(t,"answer"))return vf_mesh_counter(json_object_get(d,"g"))&&vf_mesh_string(json_object_get(d,"sdp"),65536)?(!strcmp(t,"offer")?VF_MESH_OFFER:VF_MESH_ANSWER):VF_MESH_INVALID;
 if(!strcmp(t,"ice")){json_t *c=json_object_get(d,"c");return vf_mesh_counter(json_object_get(d,"g"))&&(json_is_null(c)||(json_is_object(c)&&vf_mesh_string(json_object_get(c,"candidate"),2048)))?VF_MESH_ICE:VF_MESH_INVALID;}
 if(!strcmp(t,"need-offer"))return vf_mesh_counter(json_object_get(d,"g"))&&(!json_object_get(d,"restart")||json_is_true(json_object_get(d,"restart")))?VF_MESH_NEED_OFFER:VF_MESH_INVALID;
 if(!strcmp(t,"tracks")||!strcmp(t,"want")){
  if(!vf_mesh_counter(json_object_get(d,"v")))return VF_MESH_INVALID;
  int track=!strcmp(t,"tracks");json_t *a=json_object_get(d,track?"tracks":"sids");if(!json_is_array(a)||json_array_size(a)>4)return VF_MESH_INVALID;
  size_t i;json_t *v;json_array_foreach(a,i,v){
   if(!track){if(!vf_mesh_conn(v))return VF_MESH_INVALID;continue;}
   const char *src=json_string_value(json_object_get(v,"src"));
   if(!src||(strcmp(src,"microphone")&&strcmp(src,"camera")&&strcmp(src,"screen_share")&&strcmp(src,"screen_share_audio"))||!vf_mesh_conn(json_object_get(v,"sid"))||!json_is_boolean(json_object_get(v,"m")))return VF_MESH_INVALID;
  }return track?VF_MESH_TRACKS:VF_MESH_WANT;
 }return VF_MESH_INVALID;
}
