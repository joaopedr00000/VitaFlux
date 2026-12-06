#ifndef VF_SCROLL_PHYSICS_H
#define VF_SCROLL_PHYSICS_H
/* Native pixels/ms, no dynamic memory or platform dependencies. */
typedef struct { float v, decel, frac; unsigned elapsed; } vf_scroll_motion;
static inline float vf_scroll_abs(float v){return v<0?-v:v;}
static inline float vf_scroll_clamp(float v,float lo,float hi){return v<lo?lo:v>hi?hi:v;}
static inline float vf_scroll_sample(float prev,int pixels,long long dt,int have_previous){
    if(dt>120||dt<0)have_previous=0;
    if(dt<=0)dt=16;
    else if(dt<8)dt=8;
    else if(dt>1000)dt=1000;
    float v=vf_scroll_clamp((float)pixels/(float)dt,-4.0f,4.0f);
    if(!have_previous||prev*v<=0)return v;
    return prev*0.25f+v*0.75f;
}
static inline vf_scroll_motion vf_scroll_launch(float v,long long age){
    vf_scroll_motion m={0};
    if(age<0||age>=120)return m;
    /* A pause before lifting the finger means less momentum. */
    if(age>40)v*=1.0f-(float)(age-40)/80.0f;
    v=vf_scroll_clamp(v,-4.0f,4.0f);
    if(vf_scroll_abs(v)<0.18f)return m;
    m.v=v;
    /* Fast flicks retain momentum longer; slow gestures stop sooner. */
    float ratio=vf_scroll_clamp((vf_scroll_abs(v)-0.18f)/3.82f,0,1);
    m.decel=0.010f-0.005f*ratio;
    return m;
}
static inline int vf_scroll_step(vf_scroll_motion *m,unsigned dt){
    if(!dt||!m->v)return 0;
    if(dt>150||m->elapsed>=850){m->v=0;return 0;}
    if(dt>850-m->elapsed)dt=850-m->elapsed;
    if(dt>50)dt=50;
    float speed=vf_scroll_abs(m->v), t=(float)dt;
    float stop=speed/m->decel;
    if(t>stop)t=stop;
    float dist=speed*t-0.5f*m->decel*t*t;
    m->frac+=m->v<0?-dist:dist;
    int pixels=(int)m->frac;m->frac-=pixels;
    float next=speed-m->decel*t;
    m->v=next<0.045f?0:(m->v<0?-next:next);
    m->elapsed+=dt;
    if(m->elapsed>=850)m->v=0;
    return pixels;
}
#endif
