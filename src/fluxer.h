#pragma once
#include <jansson.h>
#include <stddef.h>
typedef struct {char api[512], gateway[512], token[512], code[32], secret[512]; long http; unsigned long long blocked_until;} vf_session;
int vf_secure_endpoint(const char *url,const char *scheme);
int vf_id(const char *s);
int vf_token(const char *s);
int vf_discovery(vf_session *s,json_t *root);
int vf_handoff(vf_session *s,json_t *root);
int vf_poll(vf_session *s,json_t *root);
void vf_clear(void *p,size_t n);
json_t *vf_request(vf_session *s,const char *method,const char *path,json_t *body,int auth);
int vf_discover(vf_session *s);
