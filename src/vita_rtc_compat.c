/* PS Vita network interface and pthread stack adapters for RTC dependencies. */
#include "rtc_compat/ifaddrs.h"
#include "rtc_compat/net/if.h"
#include "rtc_compat/sys/ioctl.h"
#include <psp2/net/netctl.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <pthread.h>
#ifdef VF_BG_SERVICE
#include <psp2/appmgr.h>
static void vf_thread_budget(int rc,unsigned stack){SceAppMgrBudgetInfo b={0};b.size=sizeof b;int r=sceAppMgrGetBudgetInfo(&b);console_logf("[bg] thread rc=%d stack=%u budget_rc=%d free=%u",rc,stack,r,b.free_user_rw/1024);}
#endif
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include "console.h"
static int vf_pthread_ready;
void vf_rtc_pthread_boot(void){int rc=pthread_init();vf_pthread_ready=(rc!=0);console_logf("[rtc] pthread init=%d",rc);}
int vf_rtc_pthread_ready(void){return vf_pthread_ready;}
unsigned long long vf_rtc_clock_ms(void){return sceKernelGetProcessTimeWide()/1000ull;}
void vf_rtc_delay_ms(unsigned ms){sceKernelDelayThread(ms*1000u);}
#include <fcntl.h>
#include <stdarg.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
typedef struct {struct ifaddrs item;struct sockaddr_in ip,mask;char name[8];} vf_iface;
int getifaddrs(struct ifaddrs **out){
 if(!out){errno=EINVAL;return -1;}*out=NULL;
 SceNetCtlInfo ip={0},mask={0};
 if(sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_IP_ADDRESS,&ip)<0)return 0;
 vf_iface *p=calloc(1,sizeof *p);if(!p)return -1;
 p->ip.sin_len=sizeof p->ip;p->mask.sin_len=sizeof p->mask;
 p->ip.sin_family=AF_INET;p->mask.sin_family=AF_INET;
 if(inet_pton(AF_INET,ip.ip_address,&p->ip.sin_addr)!=1||!p->ip.sin_addr.s_addr){free(p);return 0;}
 if(sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_NETMASK,&mask)>=0)inet_pton(AF_INET,mask.netmask,&p->mask.sin_addr);
 strcpy(p->name,"wlan0");p->item.ifa_name=p->name;p->item.ifa_flags=IFF_UP|IFF_RUNNING;
 p->item.ifa_addr=(struct sockaddr*)&p->ip;p->item.ifa_netmask=(struct sockaddr*)&p->mask;
 *out=&p->item;return 0;
}
void freeifaddrs(struct ifaddrs *p){free(p);}
unsigned int if_nametoindex(const char *n){return n&&!strcmp(n,"wlan0")?1:0;}
int ioctl(int fd,unsigned long op,...){
 if(op!=FIONBIO){errno=ENOSYS;return -1;}
 va_list a;va_start(a,op);int *on=va_arg(a,int*);va_end(a);
 if(!on){errno=EINVAL;return -1;}
 int flags=fcntl(fd,F_GETFL,0);if(flags<0)return -1;
 if(fcntl(fd,F_SETFL,*on?flags|O_NONBLOCK:flags&~O_NONBLOCK)<0)return -1;
 int actual=fcntl(fd,F_GETFL,0);if(actual<0)return -1;
 if(!!(actual&O_NONBLOCK)!=!!*on){errno=EIO;return -1;}return 0;
}
int __real_pthread_create(pthread_t*,const pthread_attr_t*,void*(*)(void*),void*);
int __wrap_pthread_create(pthread_t *t,const pthread_attr_t *a,void *(*f)(void*),void *arg){
 /* Preserve caller-specified attributes. Only supply a larger default stack. */
 if(a){int r=__real_pthread_create(t,a,f,arg);
#ifdef VF_BG_SERVICE
 vf_thread_budget(r,0);
#endif
 if(r)console_logf("[rtc] pthread create rc=%d stack=%u",r,0u);return r;}
 pthread_attr_t tmp;int r=pthread_attr_init(&tmp);if(r)return r;
 r=pthread_attr_setstacksize(&tmp,256*1024);
 if(!r)r=__real_pthread_create(t,&tmp,f,arg);
 pthread_attr_destroy(&tmp);
#ifdef VF_BG_SERVICE
 vf_thread_budget(r,256u*1024u);
#endif
 if(r)console_logf("[rtc] pthread create rc=%d stack=%u",r,256u*1024u);return r;
}
