/* Phosphor Core (MIT), NanoSVG (zlib). Bounded demand-loaded atlas. */
#include "ui/phosphor.h"
#include <vita2d.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "console.h"
#define NANOSVG_IMPLEMENTATION
#include "nanosvg.h"
#define NANOSVGRAST_IMPLEMENTATION
#include "nanosvgrast.h"
#include "ui/phosphor_data.h"
#define CELL 48
#define COLS 16
#define ROWS 8
#define SLOTS (COLS*ROWS)
static vita2d_texture *atlas;
static NSVGrasterizer *rast;
static FILE *pack;
static unsigned clock_id;
static int ids[SLOTS];
static unsigned touched[SLOTS];
static int tried,usable,reported;
static void icon_failure(int cx,int cy,int size,unsigned color){
 if(!reported){reported=1;console_logf("[icons] raster or atlas unavailable; fallback active");}
 int w=size/2;if(w<4)w=4;
 vita2d_draw_rectangle(cx-w/2,cy-w/2,w,2,color);
 vita2d_draw_rectangle(cx-w/2,cy+w/2-2,w,2,color);
 vita2d_draw_rectangle(cx-w/2,cy-w/2,2,w,color);
 vita2d_draw_rectangle(cx+w/2-2,cy-w/2,2,w,color);
}
static int initialize(void){
 if(tried)return usable;
 tried=1;
 pack=fopen("app0:data/icons/phosphor.bin","rb");
 rast=nsvgCreateRasterizer();
 atlas=vita2d_create_empty_texture(CELL*COLS,CELL*ROWS);
 if(!pack||!rast||!atlas||!vita2d_texture_get_datap(atlas)||vita2d_texture_get_stride(atlas)<CELL*COLS*4)return 0;
 memset(vita2d_texture_get_datap(atlas),0,vita2d_texture_get_stride(atlas)*CELL*ROWS);
 for(int i=0;i<SLOTS;i++)ids[i]=-1;
 usable=1;return 1;
}
static int load_icon(int icon){
 unsigned tick=++clock_id;
 int slot=-1;
 for(int i=0;i<SLOTS;i++){
  if(ids[i]==icon){touched[i]=tick;return i;}
  if(slot<0||ids[i]<0||(ids[slot]>=0&&touched[i]<touched[slot]))slot=i;
 }
 unsigned len=pi_index[icon].length;
 if(!len||len>65535)return -1;
 char *svg=malloc(len+1);if(!svg)return -1;
 if(fseek(pack,(long)pi_index[icon].offset,SEEK_SET)||fread(svg,1,len,pack)!=len){free(svg);return -1;}
 svg[len]=0;NSVGimage *im=nsvgParse(svg,"px",96.f);free(svg);
 if(!im)return -1;
 if(im->width<=0||im->height<=0){nsvgDelete(im);return -1;}
 unsigned char *px=calloc(CELL*CELL,4);if(!px){nsvgDelete(im);return -1;}
 float sc=(CELL-4.f)/(im->width>im->height?im->width:im->height);
 nsvgRasterize(rast,im,(CELL-im->width*sc)/2,(CELL-im->height*sc)/2,sc,px,CELL,CELL,CELL*4);nsvgDelete(im);
 int visible=0;for(int i=3;i<CELL*CELL*4;i+=4)if(px[i]){visible=1;break;}
 if(!visible){free(px);return -1;}
 /* Never overwrite atlas cells used by an outstanding GPU frame.
    The UI uses fewer than 128 distinct icons; reuse only after a GPU fence. */
 vita2d_wait_rendering_done();
 unsigned char *dst=vita2d_texture_get_datap(atlas);unsigned stride=vita2d_texture_get_stride(atlas);
 for(int y=0;y<CELL;y++)for(int x=0;x<CELL;x++){
  unsigned char *d=dst+((slot/COLS)*CELL+y)*stride+((slot%COLS)*CELL+x)*4;
  d[0]=d[1]=d[2]=255;d[3]=px[(y*CELL+x)*4+3];
 }
 free(px);ids[slot]=icon;touched[slot]=tick;return slot;
}
void pi_draw(phosphor_icon icon,int cx,int cy,int size,unsigned color){
 if(size<=0)return;
 if(icon<0||icon>=PI_COUNT||!initialize()){icon_failure(cx,cy,size,color);return;}
 int slot=load_icon(icon);if(slot<0){icon_failure(cx,cy,size,color);return;}
 if(size>=20&&size<=30)size+=3;
 size=(size*6+2)/5;
 float sc=(float)size/CELL;
 vita2d_draw_texture_tint_part_scale(atlas,cx-size/2.f,cy-size/2.f,(slot%COLS)*CELL,(slot/COLS)*CELL,CELL,CELL,sc,sc,color);
}
