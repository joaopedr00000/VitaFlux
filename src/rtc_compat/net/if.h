#pragma once
#define IFNAMSIZ 16
#define IFF_UP 1
#define IFF_BROADCAST 2
#define IFF_LOOPBACK 8
#define IFF_RUNNING 64
#define IFF_MULTICAST 0x8000
#ifdef __cplusplus
extern "C" {
#endif
unsigned int if_nametoindex(const char *name);
#ifdef __cplusplus
}
#endif
