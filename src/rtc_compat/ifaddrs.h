#pragma once
#include <sys/socket.h>
#ifdef __cplusplus
extern "C" {
#endif
struct ifaddrs {struct ifaddrs *ifa_next;char *ifa_name;unsigned int ifa_flags;struct sockaddr *ifa_addr,*ifa_netmask;};
int getifaddrs(struct ifaddrs **p);
void freeifaddrs(struct ifaddrs *p);
#ifdef __cplusplus
}
#endif
