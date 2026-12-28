#include <assert.h>
#include <stdio.h>
#include "background_lease.h"
int main(void){
 vf_bg_request r={0};vf_bg_state st={0};
 r.magic=VF_BG_MAGIC;r.issued=1000000;r.mic=1;r.nonce[0]=17;
 st.stage=3;st.tick=2000000;st.nonce[0]=17;
 assert(vf_bg_resume_allowed(&r,&st,r.issued,6000000));
 assert(!vf_bg_resume_allowed(&r,&st,r.issued,5999999));
 assert(!vf_bg_resume_allowed(&r,&st,r.issued,r.issued+VF_BG_MAX_US));
 assert(!vf_bg_resume_allowed(&r,&st,r.issued+1,6000000));
 assert(!vf_bg_resume_allowed(&r,&st,r.issued,0));
 st.stage=1;assert(!vf_bg_resume_allowed(&r,&st,r.issued,6000000));
 st.stage=5;assert(!vf_bg_resume_allowed(&r,&st,r.issued,6000000));
 st.stage=3;st.nonce[0]=18;assert(!vf_bg_resume_allowed(&r,&st,r.issued,6000000));
 st.nonce[0]=17;r.mic=VF_BG_P2P;assert(vf_bg_resume_allowed(&r,&st,r.issued,6000000));
 r.mic=VF_BG_P2P|VF_BG_MIC;assert(vf_bg_resume_allowed(&r,&st,r.issued,6000000));
 r.mic=4;assert(!vf_bg_resume_allowed(&r,&st,r.issued,6000000));
 r.mic=0;st.rc=-1;assert(!vf_bg_resume_allowed(&r,&st,r.issued,6000000));
 assert(!vf_bg_lease_live(0,6000000));
 assert(!vf_bg_lease_live(6000000,5000000));
 puts("background lease checks passed");return 0;
}
