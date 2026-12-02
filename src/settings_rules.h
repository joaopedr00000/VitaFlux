#pragma once
static inline int vf_settings_clamp(int v,int max){if(max<0)max=0;return v<0?0:v>max?max:v;}
static inline int vf_settings_reveal(int scroll,int max,int y,int h,int top,int bottom){
 if(y<top)scroll+=y-top;
 else if(y+h>bottom)scroll+=y+h-bottom;
 return vf_settings_clamp(scroll,max);
}
static inline int vf_settings_next_flags(int field,int op,int value,int current){
 if(field<0||field>=11||current<0||value<0)return -1;
 int next=value;
 if(op==1){if(field!=1&&field!=4)return -1;next=current^value;}
 else if(op==2){if(field!=4)return -1;next=(current&32)|value;}
 else if(op==3){if(field!=2&&field!=3&&field!=6&&field!=10)return -1;next=!current;}
 else if(op!=0)return -1;
 if(next<0||(field==0&&next>2)||(field==1&&(next&~7))||((field==2||field==3||field==6||field==10)&&next>1)||(field==4&&(next&~63))||(field==5&&(next&~31))||(field>=7&&field<=9&&next>(field==9?1:2)))return -1;
 return next;
}
