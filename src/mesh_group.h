#pragma once
#include "mesh_signal.h"
#define VF_GROUP_REMOTE_MAX 3
#define VF_GROUP_QUEUE_MAX 8
typedef struct {char conn[129],uid[24];unsigned generation;json_t *in[VF_GROUP_QUEUE_MAX];unsigned n;} vf_group_peer;
typedef struct {vf_group_peer peer[VF_GROUP_REMOTE_MAX];unsigned serial;} vf_group_mesh;
static inline int vf_group_uid_ok(const char *s){return s&&*s&&strlen(s)<24&&strspn(s,"0123456789")==strlen(s);}
static inline void vf_group_peer_clear(vf_group_peer *p){for(unsigned i=0;i<p->n;i++)json_decref(p->in[i]);memset(p,0,sizeof *p);}
static inline void vf_group_clear(vf_group_mesh *m){for(unsigned i=0;i<VF_GROUP_REMOTE_MAX;i++)vf_group_peer_clear(&m->peer[i]);}
static inline int vf_group_find(const vf_group_mesh *m,const char *conn,const char *uid){
 if(!conn||!uid)return -1;
 for(unsigned i=0;i<VF_GROUP_REMOTE_MAX;i++)if(m->peer[i].conn[0]&&!strcmp(m->peer[i].conn,conn)&&!strcmp(m->peer[i].uid,uid))return (int)i;
 return -1;
}
/* Caller holds session mutex and has verified authenticated channel roster,
 * matching connection and explicit P2P consent. No networking in this layer. */
static inline int vf_group_add(vf_group_mesh *m,const char *conn,const char *uid,int consent){
 if(!consent||!vf_mesh_conn_ok(conn)||!vf_group_uid_ok(uid))return -1;
 int found=vf_group_find(m,conn,uid);if(found>=0)return found;
 int free_slot=-1;
 for(unsigned i=0;i<VF_GROUP_REMOTE_MAX;i++){vf_group_peer *p=&m->peer[i];
  if(!p->conn[0]){if(free_slot<0)free_slot=(int)i;}
  else if(!strcmp(p->conn,conn)||!strcmp(p->uid,uid))return -1;
 }
 if(free_slot<0)return -1;
 vf_group_peer *p=&m->peer[free_slot];strcpy(p->conn,conn);strcpy(p->uid,uid);
 if(++m->serial==0)++m->serial;
 p->generation=m->serial;return free_slot;
}
static inline int vf_group_remove(vf_group_mesh *m,const char *conn,const char *uid){int i=vf_group_find(m,conn,uid);if(i<0)return 0;vf_group_peer_clear(&m->peer[i]);return 1;}
static inline int vf_group_enqueue(vf_group_mesh *m,const char *conn,const char *uid,json_t *signal){
 int i=vf_group_find(m,conn,uid);if(i<0||!signal||!vf_mesh_signal_ok(signal))return 0;
 vf_group_peer *p=&m->peer[i];if(p->n>=VF_GROUP_QUEUE_MAX)return 0;
 p->in[p->n++]=json_incref(signal);return 1;
}
static inline json_t *vf_group_take(vf_group_mesh *m,unsigned slot,unsigned generation){
 if(slot>=VF_GROUP_REMOTE_MAX)return NULL;
 vf_group_peer *p=&m->peer[slot];if(!p->conn[0]||p->generation!=generation||!p->n)return NULL;
 json_t *j=p->in[0];memmove(p->in,p->in+1,(--p->n)*sizeof *p->in);return j;
}
