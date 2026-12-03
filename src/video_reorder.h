#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#define VF_REORDER_SLOTS 64u
#define VF_REORDER_BYTES 2048u
typedef struct {uint16_t seq;uint32_t ts;size_t n;int marker;unsigned char data[VF_REORDER_BYTES];} vf_reorder_packet;
typedef struct {vf_reorder_packet p[VF_REORDER_SLOTS];uint16_t next;int started;uint64_t gap_since;} vf_reorder;
static inline void vf_reorder_reset(vf_reorder *r){memset(r,0,sizeof *r);}
/* Return -1 on an unrecoverable gap; the incoming packet is retained if bounded.
 * Ignore duplicates/late packets. Window and timeout bound latency/memory. */
static inline int vf_reorder_offer(vf_reorder *r,const uint8_t *p,size_t n,uint16_t seq,uint32_t ts,int marker,uint64_t now){
 if(!n||n>VF_REORDER_BYTES){vf_reorder_reset(r);return -1;}
 if(!r->started){r->started=1;r->next=seq;}
 int d=(int16_t)(seq-r->next),lost=0;
 if(d<0)return 0;
 if((unsigned)d>=VF_REORDER_SLOTS){
  vf_reorder_reset(r);r->started=1;r->next=seq;d=0;lost=1;
 }
 if(d&&!r->gap_since)r->gap_since=now?now:1;
 vf_reorder_packet *q=&r->p[seq%VF_REORDER_SLOTS];
 if(q->n)return lost?-1:0;
 q->seq=seq;q->ts=ts;q->marker=marker;q->n=n;memcpy(q->data,p,n);
 /* On timeout, retain buffered packets rather than throwing away a possible
  * picture start. Resume at earliest available sequence. */
 if(d&&r->gap_since&&now-r->gap_since>180000ull){
  unsigned step=1;for(;step<VF_REORDER_SLOTS;step++){uint16_t sn=(uint16_t)(r->next+step);vf_reorder_packet *v=&r->p[sn%VF_REORDER_SLOTS];if(v->n&&v->seq==sn)break;}
  if(step<VF_REORDER_SLOTS){r->next=(uint16_t)(r->next+step);r->gap_since=0;lost=1;}
 }
 return lost?-1:1;
}
static inline int vf_reorder_pop(vf_reorder *r,vf_reorder_packet *out){
 if(!r->started)return 0;
 vf_reorder_packet *q=&r->p[r->next%VF_REORDER_SLOTS];
 if(!q->n||q->seq!=r->next)return 0;
 *out=*q;q->n=0;r->next++;
 /* Progress closes the previous gap. A subsequent offer starts a new timer. */
 r->gap_since=0;
 return 1;
}
