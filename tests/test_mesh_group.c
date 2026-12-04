#include <assert.h>
#include "mesh_group.h"
int main(void){
 vf_group_mesh m={0};
 assert(vf_group_add(&m,"peer1","1",0)<0);
 int a=vf_group_add(&m,"peer1","1",1),b=vf_group_add(&m,"peer2","2",1),c=vf_group_add(&m,"peer3","3",1);
 assert(a==0&&b==1&&c==2&&vf_group_add(&m,"peer4","4",1)<0);
 assert(vf_group_add(&m,"peer1","9",1)<0&&vf_group_add(&m,"peer9","1",1)<0);
 unsigned old=m.peer[b].generation;
 json_t *j=json_pack("{s:s,s:i}","t","need-offer","g",1);
 assert(j&&vf_group_enqueue(&m,"peer1","1",j)&&vf_group_enqueue(&m,"peer2","2",j));
 assert(!vf_group_enqueue(&m,"peer2","1",j)&&!vf_group_enqueue(&m,"peer4","4",j));
 for(unsigned i=1;i<VF_GROUP_QUEUE_MAX;i++)assert(vf_group_enqueue(&m,"peer1","1",j));
 assert(!vf_group_enqueue(&m,"peer1","1",j)&&m.peer[b].n==1);
 assert(vf_group_remove(&m,"peer2","2"));
 assert(vf_group_add(&m,"peer4","4",1)==b&&m.peer[b].generation!=old);
 assert(vf_group_enqueue(&m,"peer4","4",j)&&!vf_group_take(&m,b,old));
 json_t *x=vf_group_take(&m,b,m.peer[b].generation);assert(x==j);json_decref(x);
 assert(m.peer[a].n==VF_GROUP_QUEUE_MAX&&m.peer[c].n==0);
 vf_group_clear(&m);json_decref(j);return 0;
}
