#include "video_360.h"
#include "video_yuv.h"
#include <assert.h>
int main(void){
 unsigned w,h;
 assert(vf_video_fit_at(1920,1080,540,&w,&h)&&w==960&&h==540);
 assert(vf_video_fit_at(1280,720,540,&w,&h)&&w==960&&h==540);
 assert(vf_video_fit(1920,1080,&w,&h)&&w==640&&h==360);
 assert(vf_video_fit_at(1920,1080,480,&w,&h)&&w==854&&h==480);
 assert(vf_video_fit_at(1280,720,240,&w,&h)&&w==426&&h==239);
 assert(vf_video_fit_at(320,240,480,&w,&h)&&w==320&&h==240);
 assert(vf_video_fit(1280,720,&w,&h)&&w==640&&h==360);
 assert(vf_video_fit(640,480,&w,&h)&&w==480&&h==360);
 assert(vf_video_fit(360,640,&w,&h)&&w==202&&h==360);
 assert(vf_video_fit(320,240,&w,&h)&&w==320&&h==240);
 assert(!vf_video_fit(3840,2160,&w,&h)&&!vf_video_fit(0,360,&w,&h));
 /* SPS fixtures from libx264 baseline test streams, 30 fps. */
 const uint8_t s360[]={0x67,0x42,0xc0,0x1e,0xda,0x02,0x80,0xbf,0xe5,0xc0,0x44,0,0,3,0,4,0,0,3,0,0xf0,0x3c,0x58,0xba,0x80};
 const uint8_t s720[]={0x67,0x42,0xc0,0x1f,0xda,0x01,0x40,0x16,0xec,0x04,0x40,0,0,3,0,0x40,0,0,0x0f,3,0xc6,0x0c,0xa8};
 const uint8_t s1080[]={0x67,0x42,0xc0,0x28,0xda,0x01,0xe0,0x08,0x9f,0x97,1,0x10,0,0,3,0,0x10,0,0,3,3,0xc0,0xf1,0x83,0x2a};
 const uint8_t s1200[]={0x67,0x42,0xc0,0x32,0xda,1,0xe0,9,0x7b,1,0x10,0,0,3,0,0x10,0,0,3,3,0xc0,0xf1,0x83,0x2a};
 vf_sps_size s;
 assert(vf_sps_parse(s360,sizeof s360,&s)&&s.w==640&&s.h==360&&s.coded_h==368);
 assert(vf_sps_parse(s720,sizeof s720,&s)&&s.w==1280&&s.h==720);
 assert(vf_sps_parse(s1080,sizeof s1080,&s)&&s.w==1920&&s.h==1080&&s.coded_h==1088);
 assert(!vf_sps_parse(s1200,sizeof s1200,&s)&&!vf_sps_parse(s360,5,&s));
 uint8_t au[sizeof s360+9]={0,0,0,1};for(size_t i=0;i<sizeof s360;i++)au[4+i]=s360[i];au[sizeof s360+7]=1;au[sizeof s360+8]=0x65;
 assert(vf_au_sps(au,sizeof au,&s)==1&&s.w==640&&vf_au_has_idr(au,sizeof au));
 assert(vf_au_has_nal(au,sizeof au,7)&&vf_au_has_nal(au,sizeof au,5)&&!vf_au_has_nal(au,sizeof au,8));
 uint8_t src[4*4*4],dst[2*2*4];for(unsigned i=0;i<sizeof src;i++)src[i]=(uint8_t)i;
 vf_rgba_fit(dst,8,2,2,src,16,4,4);
 assert(dst[0]==0&&dst[4]==8&&dst[8]==32&&dst[12]==40);
 uint8_t odd[7*5*4],scaled[3*3*4];for(unsigned i=0;i<sizeof odd;i++)odd[i]=(uint8_t)i;
 vf_rgba_fit(scaled,12,3,3,odd,28,7,5);
 for(unsigned y=0;y<3;y++)for(unsigned x=0;x<3;x++)assert(!memcmp(scaled+(y*3+x)*4,odd+((y*5/3)*7+x*7/3)*4,4));
 uint8_t cached[3*3*4],scratch[7*4];
 vf_rgba_fit_cached(cached,12,3,3,odd,28,7,5,scratch,sizeof scratch);
 assert(!memcmp(cached,scaled,sizeof cached));
 vf_rgba_fit_cached(cached,12,3,3,odd,28,7,5,scratch,1);
 assert(!memcmp(cached,scaled,sizeof cached));
 uint8_t yy[64*16],uu[32*8],vv[32*8],nv[32*8*3/2];
 for(unsigned i=0;i<sizeof yy;i++)yy[i]=(uint8_t)i;
 for(unsigned i=0;i<sizeof uu;i++){uu[i]=(uint8_t)(i+17);vv[i]=(uint8_t)(255-i);}
 vf_i420_scale_nv12(nv,32,8,yy,uu,vv,64,64,16);
 for(unsigned j=0;j<8;j++)for(unsigned i=0;i<32;i++)assert(nv[j*32+i]==yy[j*2*64+i*2]);
 for(unsigned j=0;j<4;j++)for(unsigned i=0;i<16;i++){assert(nv[256+j*32+2*i]==uu[j*2*32+i*2]);assert(nv[257+j*32+2*i]==vv[j*2*32+i*2]);}
 uint8_t other[26*10*3/2];vf_i420_scale_nv12(other,26,10,yy,uu,vv,64,64,16);
 for(unsigned j=0;j<10;j++)for(unsigned i=0;i<26;i++)assert(other[j*26+i]==yy[(j*16/10)*64+i*64/26]);
 for(unsigned j=0;j<5;j++)for(unsigned i=0;i<13;i++){assert(other[260+j*26+2*i]==uu[(j*8/5)*32+i*32/13]);assert(other[261+j*26+2*i]==vv[(j*8/5)*32+i*32/13]);}
 assert(vf_video_target_fps(540,1,30)==24&&vf_video_target_fps(540,0,30)==24);
 assert(vf_video_target_fps(540,1,15)==15&&vf_video_target_fps(480,0,30)==30);
 assert(vf_video_target_fps(240,1,30)==10&&vf_video_target_fps(144,0,30)==5);
 vf_video_pacer pacer={0};unsigned kept=0;
 for(unsigned i=0;i<300;i++)kept+=vf_video_pace(&pacer,1000000ull+(uint64_t)i*1000000/30,24);
 assert(kept>=239&&kept<=240);
 assert(vf_video_pace(&pacer,20000000ull,24));
 assert(!vf_video_pace(&pacer,20000001ull,24));
 assert(vf_video_pace(&pacer,20000002ull,15));
 assert(!vf_video_pace(&pacer,20000003ull,15));
 return 0;
}
