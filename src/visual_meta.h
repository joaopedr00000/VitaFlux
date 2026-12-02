#pragma once
#include <jansson.h>
void vf_visual_bot_note(const char *id,int bot);
int vf_visual_bot(const char *id);
void vf_visual_channel_note(const char *id,const char *gid,json_t *data);
int vf_visual_locked(const char *id);
int vf_visual_limit(const char *id);

void vf_visual_name_note(const char *id,const char *name);
int vf_visual_name(const char *id,char out[80]);
unsigned vf_visual_name_revision(void);
