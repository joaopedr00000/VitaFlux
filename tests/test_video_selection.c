#include "video_selection.h"
#include <assert.h>
int main(void){
 vf_video_list l={0};
 assert(vf_video_preview_allowed(&l,1,1));
 assert(!vf_video_preview_allowed(&l,0,1));
 vf_video_item items[3]={{"TR_A","123",1},{"TR_B","456",1},{"TR_C","789",3}};
 vf_video_list_update(&l,items,3);
 assert(!l.selected[0]&&!vf_video_preview_allowed(&l,1,1));
 assert(vf_video_find_user(&l,"456")==1);
 vf_video_item both[2]={{"TR_CAM","456",1},{"TR_SCREEN","456",3}};
 vf_video_list_update(&l,both,2);
 assert(vf_video_find_user(&l,"456")==1);
 assert(vf_video_find_source(&l,"456",1)==0);
 assert(vf_video_find_source(&l,"456",3)==1);
 assert(vf_video_find_source(&l,"999",3)==-1);
 vf_video_list_update(&l,items,3);
 assert(vf_video_list_select(&l,"TR_B")&&!strcmp(l.selected,"TR_B"));
 vf_video_item reordered[3]={items[2],items[0],items[1]};
 vf_video_list_update(&l,reordered,3);
 assert(!strcmp(l.selected,"TR_B")&&vf_video_find(&l,l.selected)==2);
 assert(vf_video_list_select(&l,"TR_C")&&!strcmp(l.selected,"TR_C"));
 assert(!vf_video_list_select(&l,NULL)&&!l.selected[0]);
 assert(vf_video_list_select(&l,"TR_B"));
 vf_video_list_update(&l,items,1);
 assert(!l.selected[0]&&!vf_video_preview_allowed(&l,1,1));
 vf_video_list_update(&l,NULL,0);
 assert(vf_video_preview_allowed(&l,1,1));
 return 0;
}
