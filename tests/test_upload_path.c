#include "upload_path.h"
#include <assert.h>
int main(void){
 char p[1024];
 assert(vf_upload_path("photo0:/CAMERA/a.jpg",p,sizeof p)==2&&!strcmp(p,"photo0:CAMERA/a.jpg"));
 assert(vf_upload_path("photo0:SCREENSHOT/a.png",p,sizeof p)==2);
 assert(vf_upload_path("ux0:/picture/a.jpg",p,sizeof p)==1&&!strcmp(p,"ux0:picture/a.jpg"));
 assert(vf_upload_path("ux0:video/CAMERA/a.mp4",p,sizeof p)==1);
 assert(vf_upload_path("ux0:data/VitaFlux/media/a.txt",p,sizeof p)==1);
 assert(!vf_upload_path("ux0:data/VitaFlux/token.bin",p,sizeof p));
 assert(!vf_upload_path("ux0:data/VitaFlux/media/../token.bin",p,sizeof p));
 assert(!vf_upload_path("photo0:../a.jpg",p,sizeof p));
 assert(!vf_upload_path("photo0:CAMERA/..",p,sizeof p));
 assert(!vf_upload_path("ur0:shell/a",p,sizeof p));
 assert(!vf_upload_path("photo0:",p,sizeof p));
 assert(!vf_upload_path("photo0:a\\b",p,sizeof p));
 return 0;
}
