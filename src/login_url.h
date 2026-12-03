#ifndef VF_LOGIN_URL_H
#define VF_LOGIN_URL_H
#include <stdio.h>
#include <string.h>
#include <stddef.h>
#include "instance_build.h"

/* Official handoff uses a public landing page and manual code entry.
 * Self-hosted packages retain their existing isolated approval route. */
#define VF_OFFICIAL_LOGIN_URL "https://fluxer.com/login?desktop_handoff=1&utm_source"
static inline int vf_login_url(char *out, size_t cap, const char *code){
    if(!out || !cap) return 0;
    out[0]=0;
    if(!code || !*code ||
       strspn(code,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-")!=strlen(code)) return 0;
#ifdef VF_SELFHOST_ORIGIN
    int n=snprintf(out,cap,VF_SELFHOST_ORIGIN "/login?handoff=1&code=%s",code);
#else
    int n=snprintf(out,cap,"%s",VF_OFFICIAL_LOGIN_URL);
#endif
    if(n<0 || (size_t)n>=cap){out[0]=0;return 0;}
    return 1;
}
#endif
