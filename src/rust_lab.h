#pragma once
#include <stddef.h>
#include <stdint.h>
typedef struct {size_t offset,length;uint16_t seq;} vf_rust_rtp_span;
int vf_rust_rtp(const unsigned char *p,size_t n,uint32_t pt,vf_rust_rtp_span *out);
extern int vf_rust_enabled;
void vf_rust_lab_boot(void);
