#include "login_url.h"
#include <assert.h>
#include <string.h>
int main(void){
    char url[160];
    assert(vf_login_url(url,sizeof url,"ABCD-1234"));
#ifdef VF_SELFHOST_ORIGIN
    assert(!strcmp(url,"https://example.org/login?handoff=1&code=ABCD-1234"));
#else
    assert(!strcmp(url,"https://fluxer.com/login?desktop_handoff=1&utm_source"));
    assert(!strstr(url,"ABCD-1234"));
#endif
    assert(!vf_login_url(url,sizeof url,"ABC&token=x")&&!url[0]);
    assert(!vf_login_url(url,sizeof url,"")&&!url[0]);
    assert(!vf_login_url(url,8,"ABCD")&&!url[0]);
    assert(!vf_login_url(url,sizeof url,NULL)&&!url[0]);
    return 0;
}
