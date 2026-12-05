#pragma once
#include <jansson.h>
typedef struct {char cid[24],mid[24],author[80],preview[256];int available;} vf_saved_row;
int vf_saved_list(const char *before,vf_saved_row *rows,int cap);
int vf_saved_change(const char *cid,const char *mid,int save);
int vf_saved_contains(const char *cid,const char *mid);
json_t *vf_report_flow(const char *target,const char *locale,int *status);
int vf_report_submit(const char *target,const char *cid,const char *id,const char *revision,const char *locale,json_t *steps);
int vf_p2p_warning_hidden(void);
int vf_p2p_warning_set(int hidden);
int vf_history_joinable(const char *cid,const char *mid);
int vf_typing_names_locked(const char *cid,char *out,unsigned cap);
void vf_typing_send(const char *cid);

#include "favorites_wire.h"
int vf_favorite_list(vf_favorite_row *rows,int cap);
int vf_favorite_change(const char *cid,const char *gid,int add);

/* Official per-user slowmode state; -1 means unknown. */
int vf_slowmode_state(const char *cid,int *seconds,int *retry_ms,int *bypass);
