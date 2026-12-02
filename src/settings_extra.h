#pragma once
/* Bounded views; never expose tokens, raw export URLs or gift codes. */
typedef struct {char id[256],type[16],name[128];int verified,visibility;} vf_connection_row;
typedef struct {int available,total,unredeemed;char status[48];} vf_account_service;
int vf_connection_fetch(vf_connection_row *rows,int cap);
int vf_connection_change(const vf_connection_row *row,int op,int visibility);
int vf_account_service_get(int service,int request,vf_account_service *out);
