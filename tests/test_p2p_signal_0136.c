#include "p2p_signal_0136.h"
#include <assert.h>
static void check(const char *s,int kind){json_t *j=json_loads(s,0,NULL);assert(j);assert((int)vf_mesh_parse(j)==kind);json_decref(j);}
int main(void){check("{\"t\":\"offer\",\"g\":1,\"sdp\":\"v=0\"}",VF_MESH_OFFER);check("{\"t\":\"ice\",\"g\":2,\"c\":null}",VF_MESH_ICE);check("{\"t\":\"want\",\"v\":0,\"sids\":[\"TR_a_camera\"]}",VF_MESH_WANT);check("{\"t\":\"answer\",\"g\":-1,\"sdp\":\"v=0\"}",VF_MESH_INVALID);check("{\"t\":\"tracks\",\"v\":1,\"tracks\":[{\"src\":\"camera\",\"sid\":\"TR_a_camera\",\"m\":false}]}",VF_MESH_TRACKS);return 0;}
