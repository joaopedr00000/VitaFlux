#pragma once
#ifndef FIONBIO
#define FIONBIO 0x8004667eUL
#endif
#ifdef __cplusplus
extern "C" {
#endif
int ioctl(int fd,unsigned long op,...);
#ifdef __cplusplus
}
#endif
