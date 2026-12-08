/* One-peer audio and experimental video mesh. No media is enabled until DTLS/SRTP,
 * roster validation and local explicit consent. Gateway owns signal transport. */
#include "mesh_signal.h"
static json_t *mesh_track_info(const char *self,int mute,int camera,json_int_t version){
 char sid[160];snprintf(sid,sizeof sid,"TR_%s_microphone",self);
 json_t *list=json_array();if(!list)return NULL;
 if(json_array_append_new(list,json_pack("{s:s,s:s,s:b}","src","microphone","sid",sid,"m",mute))<0){json_decref(list);return NULL;}
 if(camera){snprintf(sid,sizeof sid,"TR_%s_camera",self);if(json_array_append_new(list,json_pack("{s:s,s:s,s:b,s:i,s:i}","src","camera","sid",sid,"m",0,"w",320,"h",240))<0){json_decref(list);return NULL;}}
 return json_pack("{s:s,s:I,s:o}","t","tracks","v",version,"tracks",list);
}
static int mesh_kind(json_t *j){
 const char *t=json_string_value(json_object_get(j,"t"));if(!t)return 0;
 return !strcmp(t,"offer")?1:!strcmp(t,"answer")?2:!strcmp(t,"ice")?3:!strcmp(t,"tracks")?4:!strcmp(t,"want")?5:!strcmp(t,"need-offer")?6:0;
}
static int mesh_send(const vf_mesh_io *io,json_t *j){
 if(!j)return 0;int kind=mesh_kind(j),ok=io->send(io->opaque,j);console_logf("[p2p] signal tx type=%d ok=%d",kind,ok);json_decref(j);return ok;
}
static int mesh_add(call *c,const vf_mesh_line lines[4],int offer,int tr[4],const char *uid){
 for(int i=0;i<4;i++){
  /* Four sendrecv sections; only explicitly enabled microphone/camera send. */
  rtcTrackInit t={0};t.direction=RTC_DIRECTION_SENDRECV;
  /* Camera publishing requires compatible H264; VP8 remains receive-only. */
  t.codec=(i==0||i==3)?RTC_CODEC_OPUS:lines[i].codec==2?RTC_CODEC_H264:RTC_CODEC_VP8;t.payloadType=lines[i].pt;
  if(t.codec==RTC_CODEC_H264)t.profile="level-asymmetry-allowed=1;packetization-mode=1;profile-level-id=42e01f";
  uint32_t seed[3];if(!rng(seed,sizeof seed))return 0;
  t.ssrc=seed[0]?seed[0]:1;t.mid=lines[i].mid;t.name="vita";t.msid="vita";static const char *const ids[]={"microphone","camera","screen_share","screen_share_audio"};t.trackId=ids[i];
  tr[i]=rtcAddTrackEx(c->pc[0],&t);if(tr[i]<0)return 0;
  if(i==0){
   c->track=tr[i];c->ssrc=t.ssrc;
   rtcPacketizerInit p={0};p.ssrc=t.ssrc;p.cname="vita";p.payloadType=t.payloadType;p.clockRate=48000;p.sequenceNumber=(uint16_t)seed[1];p.timestamp=seed[2];
   rtcSetUserPointer(c->track,c);
   if(rtcSetOpusPacketizer(c->track,&p)<0||rtcChainRtcpSrReporter(c->track)<0||rtcChainRtcpReceivingSession(c->track)<0||rtcSetMessageCallback(c->track,on_rtp)<0)return 0;
   speaker *sp=&c->sp[0];memset(sp,0,sizeof *sp);sp->id=c->track;sp->pt=t.payloadType;sp->red_pt=-1;snprintf(sp->uid,24,"%s",uid);c->nsp=1;
  }else if(i==1||i==2){
   /* Failure of a video handler must not disable the microphone. */
   int ok=1;
   if(i==1&&t.codec==RTC_CODEC_H264){
    rtcPacketizerInit p={0};p.ssrc=t.ssrc;p.cname="vita";p.payloadType=t.payloadType;p.clockRate=90000;p.nalSeparator=RTC_NAL_SEPARATOR_START_SEQUENCE;p.maxFragmentSize=1100;
    if(rtcSetH264Packetizer(tr[i],&p)>=0&&rtcChainRtcpSrReporter(tr[i])>=0&&rtcChainRtcpNackResponder(tr[i],64)>=0)c->video_track=tr[i];else ok=0;
   }
   if(rtcChainRtcpReceivingSession(tr[i])<0||rtcSetMessageCallback(tr[i],vf_video_packet)<0)ok=0;
   console_logf("[p2p] video track=%d codec=%d ready=%d",i,lines[i].codec,ok);
   if(!ok){if(c->video_track==tr[i])c->video_track=-1;rtcSetMessageCallback(tr[i],NULL);}
  }else if(i==3&&TRACK_MAX>=2){
   rtcSetUserPointer(tr[i],c);
   if(rtcChainRtcpReceivingSession(tr[i])>=0&&rtcSetMessageCallback(tr[i],on_rtp)>=0){
    speaker *sp=&c->sp[1];memset(sp,0,sizeof *sp);sp->id=tr[i];sp->pt=t.payloadType;sp->red_pt=-1;sp->source=4;snprintf(sp->uid,24,"%s",uid);c->nsp=2;
   }
  }
 }
 (void)offer;return 1;
}
static void mesh_description(int pc,const char *sdp,const char *type,void *ptr){
 call *c=ptr;if(!c||LOAD(&c->stop)||pc!=c->pc[0])return;
 vf_mesh_line lines[4];int layout=vf_mesh_layout(sdp,lines);console_logf("[p2p] local SDP layout=%d bytes=%u",layout,(unsigned)strlen(sdp));
 if(!layout){SAVE(&c->overflow,1);return;}
 size_t n=strlen(sdp);if(n>=VF_MESH_SDP_MAX||!n||(strcmp(type,"offer")&&strcmp(type,"answer"))){SAVE(&c->overflow,1);return;}
 event e={.field=!strcmp(type,"offer")?1:2};e.sdp=malloc(n+1);if(!e.sdp){SAVE(&c->overflow,1);return;}memcpy(e.sdp,sdp,n+1);if(!push(c,&e))clear_event(&e);
}
static json_int_t mesh_local_generation,mesh_local_tracks_version,mesh_local_want_version;
static int vf_native_mesh_run_once(const vf_mesh_io *io,const char *self,const char *peer,const char *uid,json_t *ice,json_t **pending,json_t **saved_tracks,json_t **saved_want){
 if(!io||!vf_mesh_conn_ok(self)||!vf_mesh_conn_ok(peer)||!vf_id(uid)||quarantined)return quarantined?-9:-1;
 call *c=calloc(1,sizeof *c);if(!c)return -1;
 int tr[4]={-1,-1,-1,-1},result=-6,offer=vf_mesh_offerer(self,peer),remote=0,requested=0;
 json_int_t gen=0,tracks_version=0,remote_want_version=0,remote_ice_gen[EVENT_MAX]={0};
 int replay_tracks=!!*saved_tracks,replay_want=!!*saved_want;unsigned announce_retries=0;unsigned long long announce_at=0;
 char *local_offer=NULL;int resend=0;unsigned long long retry_at=0;unsigned ice_sent=0,ice_received=0;int pair_reported=0;
 char remote_sid[160],local_sid[160],local_cam[160],remote_video[2][160],remote_share_audio[160],last_view[128]="";
 snprintf(remote_sid,sizeof remote_sid,"TR_%s_microphone",peer);snprintf(local_sid,sizeof local_sid,"TR_%s_microphone",self);
 snprintf(local_cam,sizeof local_cam,"TR_%s_camera",self);snprintf(remote_video[0],sizeof remote_video[0],"TR_%s_camera",peer);snprintf(remote_video[1],sizeof remote_video[1],"TR_%s_screen_share",peer);snprintf(remote_share_audio,sizeof remote_share_audio,"TR_%s_screen_share_audio",peer);
 int remote_on[2]={0},remote_audio=0,cam_want=0,cam_running=0,last_cam=0,interest_dirty=1;
 unsigned long long feedback_at=0;unsigned last_bps=0;int last_tr=-1;
 vf_mesh_line negotiated[4]={0};
 c->mesh=1;SAVE(&c->mesh_want,0);c->pc[0]=c->pc[1]=c->track=c->tx=c->rx=c->video_track=-1;c->mux=sceKernelCreateMutex("vf_mesh",0,0,NULL);if(c->mux<0){free(c);return -1;}
 SAVE(&media_ready,0);SAVE(&muted,1);SAVE(&deafened,1);SAVE(&ptt,0);SAVE(&received,0);SAVE(&signal_rtt,-1);peer_reset();vf_video_begin();vf_video_mesh_mode(1);rtcInitLogger(RTC_LOG_NONE,NULL);
 size_t i,k;json_t *server,*url;json_array_foreach(ice,i,server)json_array_foreach(json_object_get(server,"urls"),k,url){
  const char *u=json_string_value(url);if(!u||strncmp(u,"stun:",5)||strlen(u)>=sizeof c->ice[0]||c->ice_n>=8)continue;
  snprintf(c->ice[c->ice_n],sizeof c->ice[0],"%s",u);c->ice_ptr[c->ice_n]=c->ice[c->ice_n];c->ice_n++;
 }
 console_logf("[p2p] role offerer=%d stun_count=%u",offer,(unsigned)c->ice_n);
 if(vf_rtc_runtime_selftest()<0)goto cleanup;
 c->rtc_started=1;int init=rtc_preloaded?0:vf_rtc_preload_checked();if(init<0)goto cleanup;c->rtc_init_ok=1;rtc_preloaded=1;
 rtcConfiguration cfg={0};cfg.iceServers=c->ice_ptr;cfg.iceServersCount=c->ice_n;cfg.certificateType=RTC_CERTIFICATE_ECDSA;cfg.disableAutoNegotiation=true;cfg.forceMediaTransport=true;cfg.mtu=1200;cfg.bindAddress="0.0.0.0";
 c->pc[0]=rtcCreatePeerConnection(&cfg);if(c->pc[0]<0)goto cleanup;rtcSetUserPointer(c->pc[0],c);
 if(rtcSetLocalDescriptionCallback(c->pc[0],mesh_description)<0||rtcSetLocalCandidateCallback(c->pc[0],on_candidate)<0||rtcSetStateChangeCallback(c->pc[0],on_state)<0||rtcSetIceStateChangeCallback(c->pc[0],on_ice_state)<0||rtcSetGatheringStateChangeCallback(c->pc[0],on_gather_state)<0)goto cleanup;
 unsigned long long deadline=now()+45000,last=now(),disconnected_at=0;int last_mute=1;
 if(offer){
  vf_mesh_line lines[4]={{"0",111,0},{"1",102,2},{"2",102,2},{"3",111,0}};memcpy(negotiated,lines,sizeof negotiated);
  uint64_t seed=0;if(!rng(&seed,sizeof seed))goto cleanup;gen=mesh_local_generation=vf_mesh_next_generation(mesh_local_generation,seed);if(!mesh_add(c,lines,1,tr,uid)||rtcSetLocalDescription(c->pc[0],"offer")<0)goto cleanup;
 }else if(!*pending&&!mesh_send(io,json_pack("{s:s,s:i}","t","need-offer","g",0)))goto cleanup;
 if(!mesh_send(io,mesh_track_info(self,1,0,++mesh_local_tracks_version)))goto cleanup;
 while(io->alive(io->opaque)&&!LOAD(&c->overflow)){
  if(!c->media&&now()>deadline){result=-3;break;}
  int st=LOAD(&c->st[0]);if(st==RTC_FAILED||st==RTC_CLOSED){result=-4;break;}
   if(c->media&&st==RTC_DISCONNECTED){if(!disconnected_at){disconnected_at=now();console_logf("[rtc] temporary disconnect");}if(now()-disconnected_at>=8000){result=-4;break;}}
   else if(disconnected_at&&st==RTC_CONNECTED){disconnected_at=0;console_logf("[rtc] connection recovered");}
  json_t *j;unsigned steps=0;
  while(steps++<VF_MESH_QUEUE){
   if(*pending){j=*pending;*pending=NULL;}
   else if(replay_tracks){replay_tracks=0;j=json_incref(*saved_tracks);}
   else if(replay_want){replay_want=0;j=json_incref(*saved_want);}
   else j=io->recv(io->opaque);
   if(!j)break;
   int ok=1;const char *t=json_string_value(json_object_get(j,"t"));json_int_t g=json_integer_value(json_object_get(j,"g"));
   if(!vf_mesh_signal_ok(j)){json_decref(j);continue;}
   console_logf("[p2p] signal rx type=%d",mesh_kind(j));
   if(!strcmp(t,"offer")&&vf_mesh_new_generation(offer,remote,gen,g)){
    /* The web peer has replaced its transport. Preserve its offer and
     * queued signals while fully releasing the old Vita RTC session. */
    console_logf("[p2p] newer offer generation media=%d",c->media);
    *pending=j;result=-11;break;
   }
   if(!strcmp(t,"offer")&&!offer&&!remote&&g>0){
    vf_mesh_line lines[4];const char *sdp=json_string_value(json_object_get(j,"sdp"));
    /* Only the exact four sections, with Opus and compatible video placeholder
       codecs, are supported by the first lab. */
    ok=vf_mesh_layout(sdp,lines);
    console_logf("[p2p] remote offer layout=%d",ok);
    if(ok){gen=g;memcpy(negotiated,lines,sizeof negotiated);ok=mesh_add(c,lines,0,tr,uid)&&rtcSetRemoteDescription(c->pc[0],sdp,"offer")>=0&&rtcSetLocalDescription(c->pc[0],"answer")>=0;remote=ok;console_logf("[p2p] remote SDP applied=%d",ok);}
   }else if(!strcmp(t,"answer")&&offer&&!remote&&g==gen){
    vf_mesh_line lines[4];const char *sdp=json_string_value(json_object_get(j,"sdp"));
    int layout=vf_mesh_layout(sdp,lines);console_logf("[p2p] remote answer layout=%d",layout);ok=layout&&lines[0].pt==111&&rtcSetRemoteDescription(c->pc[0],sdp,"answer")>=0;remote=ok;if(ok)memcpy(negotiated,lines,sizeof negotiated);console_logf("[p2p] remote SDP applied=%d",ok);
   }else if(!strcmp(t,"ice")&&g>0){
    json_t *ice=json_object_get(j,"c");
    if(!json_is_null(ice)){
     const char *cand=json_string_value(json_object_get(ice,"candidate")),*mid=json_string_value(json_object_get(ice,"sdpMid"));
     if(cand&&*cand&&mid){
      if(remote&&g==gen){int rc=rtcAddRemoteCandidate(c->pc[0],cand,mid);ice_received++;console_logf("[p2p] candidate apply rc=%d",rc);}
      else if(!remote&&c->remote_count<EVENT_MAX){event *e=&c->remote_q[c->remote_count++];remote_ice_gen[c->remote_count-1]=g;snprintf(e->cand,sizeof e->cand,"%s",cand);snprintf(e->mid,sizeof e->mid,"%s",mid);}
      else if(remote&&g!=gen)console_logf("[p2p] ICE generation mismatch newer=%d",g>gen);
     }
    }
   }else if(!strcmp(t,"need-offer")&&offer&&!remote&&!json_is_true(json_object_get(j,"restart"))){
    if(local_offer&&resend<3){retry_at=now();}
   }else if(!strcmp(t,"tracks")){
    json_int_t v=json_integer_value(json_object_get(j,"v"));if(v>tracks_version){
     tracks_version=v;json_t *snapshot=json_incref(j);if(*saved_tracks)json_decref(*saved_tracks);*saved_tracks=snapshot;int wanted=0,on[2]={0},audio=0;size_t q;json_t *track;
     json_array_foreach(json_object_get(j,"tracks"),q,track){
      const char *sid=json_string_value(json_object_get(track,"sid")),*src=json_string_value(json_object_get(track,"src"));
      if(!sid||!src)continue;
      if(!strcmp(sid,remote_sid)&&!strcmp(src,"microphone"))wanted=1;
      if(json_is_true(json_object_get(track,"m")))continue;
      if(!strcmp(sid,remote_video[0])&&!strcmp(src,"camera"))on[0]=1;
      if(!strcmp(sid,remote_video[1])&&!strcmp(src,"screen_share"))on[1]=1;
      if(!strcmp(sid,remote_share_audio)&&!strcmp(src,"screen_share_audio"))audio=1;
     }
     requested=wanted;remote_on[0]=on[0];remote_on[1]=on[1];remote_audio=audio;interest_dirty=1;
     vf_video_item items[2]={0};unsigned count=0;
     for(int i=0;i<2;i++)if(on[i]&&strlen(remote_video[i])<sizeof items[0].sid){snprintf(items[count].sid,sizeof items[count].sid,"%s",remote_video[i]);snprintf(items[count].uid,sizeof items[count].uid,"%s",uid);items[count++].source=i?3:1;}
     vf_video_roster(items,count);console_logf("[p2p] remote video camera=%d share=%d audio=%d",on[0],on[1],audio);
    }
   }else if(!strcmp(t,"want")){
    json_int_t v=json_integer_value(json_object_get(j,"v"));if(v>remote_want_version){remote_want_version=v;json_t *snapshot=json_incref(j);if(*saved_want)json_decref(*saved_want);*saved_want=snapshot;int wants=0,camera=0;size_t q;json_t *x;json_array_foreach(json_object_get(j,"sids"),q,x){const char *sid=json_string_value(x);if(sid&&!strcmp(sid,local_sid))wants=1;if(sid&&!strcmp(sid,local_cam))camera=1;}SAVE(&c->mesh_want,wants);cam_want=camera;console_logf("[p2p] remote microphone subscription=%d",wants);}
   }
   json_decref(j);if(!ok){mesh_fail(c,7,-1);break;}
  }
  if(*pending)break;
  if(remote&&c->remote_count){for(int k=0;k<c->remote_count;k++){event *e=&c->remote_q[k];if(remote_ice_gen[k]==gen){int rc=rtcAddRemoteCandidate(c->pc[0],e->cand,e->mid);ice_received++;console_logf("[p2p] candidate apply rc=%d",rc);}}c->remote_count=0;}
  event e;steps=0;
  while(steps++<EVENT_MAX&&pop(c,&e)){
   if(e.field==1&&!local_offer){size_t bytes=strlen(e.sdp)+1;local_offer=malloc(bytes);if(local_offer)memcpy(local_offer,e.sdp,bytes);}
   json_t *out=e.field==3?json_pack("{s:s,s:I,s:{s:s,s:s}}","t","ice","g",gen,"c","candidate",e.cand,"sdpMid",e.mid):json_pack("{s:s,s:I,s:s}","t",e.field==1?"offer":"answer","g",gen,"sdp",e.sdp);
   int ok=mesh_send(io,out);if(ok&&e.field==3)ice_sent++;clear_event(&e);if(!ok){mesh_fail(c,8,-1);break;}
  }
  /* A need-offer can arrive before the initial local SDP callback. Retry
   * the same generation at bounded intervals; do not create glare. */
  if(!remote&&resend<3&&now()>=retry_at){
   if(offer&&local_offer){
    if(!retry_at)retry_at=now()+2500;
    else {resend++;retry_at=now()+2500;if(!mesh_send(io,json_pack("{s:s,s:I,s:s}","t","offer","g",gen,"sdp",local_offer))){SAVE(&c->overflow,1);break;}console_logf("[p2p] SDP retry role=%d attempt=%d",offer,resend);}
   }else if(!offer){
    if(!retry_at)retry_at=now()+2500;
    else{resend++;retry_at=now()+2500;if(!mesh_send(io,json_pack("{s:s,s:i}","t","need-offer","g",0))){SAVE(&c->overflow,1);break;}console_logf("[p2p] SDP retry role=%d attempt=%d",offer,resend);}
   }
  }
  if(remote&&!pair_reported){
   char local[512]={0},other[512]={0};
   int rc=rtcGetSelectedCandidatePair(c->pc[0],local,sizeof local,other,sizeof other);
   if(rc>=0&&local[0]&&other[0]){pair_reported=1;console_logf("[p2p] selected ICE pair present=1");}
   vf_clear(local,sizeof local);vf_clear(other,sizeof other);
  }
  if(remote&&!c->workers_started&&st==RTC_CONNECTED&&c->track>=0&&rtcIsOpen(c->track)){
   if(!spawn(c,&c->rx,"vf_mesh_rx",rx_worker)){mesh_fail(c,5,-1);result=-7;break;}
   if(!spawn(c,&c->tx,"vf_mesh_tx",tx_worker)){mesh_fail(c,6,-1);result=-7;break;}c->workers_started=1;
   console_logf("[p2p] audio workers started");
  }
  if(c->workers_started&&!c->media&&LOAD(&c->rx_port)&&LOAD(&c->mesh_tx_ready)&&!LOAD(&c->overflow)&&io->alive(io->opaque)){c->media=1;SAVE(&media_ready,1);SAVE(&deafened,0);io->ready(io->opaque);interest_dirty=1;announce_at=now();console_logf("[p2p] DTLS/SRTP audio ready");}
  char selected[128]="";vf_video_selected(selected);
  if(strcmp(selected,last_view)){snprintf(last_view,sizeof last_view,"%s",selected);interest_dirty=1;last_tr=-1;last_bps=0;feedback_at=0;}
  int vi=-1;for(int i=0;i<2;i++)if(remote_on[i]&&*selected&&!strcmp(selected,remote_video[i]))vi=i;
  if(interest_dirty){
   json_t *list=json_array();if(!list)break;
   if(requested)json_array_append_new(list,json_string(remote_sid));
   if(vi>=0)json_array_append_new(list,json_string(remote_video[vi]));
   if(vi==1&&remote_audio)json_array_append_new(list,json_string(remote_share_audio));
   if(!mesh_send(io,json_pack("{s:s,s:I,s:o}","t","want","v",++mesh_local_want_version,"sids",list))){mesh_fail(c,9,-1);break;}
   interest_dirty=0;
   if(lock(c)){snprintf(c->stream_uid,sizeof c->stream_uid,"%s",vi==1&&remote_audio?uid:"");unlock(c);}
  }
  if(c->media&&vi>=0&&tr[vi+1]>=0&&rtcIsOpen(tr[vi+1])){
   int vt=tr[vi+1];vf_video_pts pts={0};
   if(negotiated[vi+1].codec==2)vf_pt_add(pts.h264,(unsigned)negotiated[vi+1].pt);else vf_pt_add(pts.vp8,(unsigned)negotiated[vi+1].pt);
   vf_video_track(selected,vt,&pts);
   unsigned q=vf_video_quality(),fps=vf_video_fps(),bps=q<=144?150000:q<=240?350000:q<=360?(fps<=15?650000:900000):q<=480?(fps<=15?800000:1200000):fps<=15?1000000:1300000;
   if(last_tr!=vt||last_bps!=bps||now()-feedback_at>=2000){
    int br=rtcRequestBitrate(vt,bps),pli=0;if(last_tr!=vt||vf_video_needs_keyframe())pli=rtcRequestKeyframe(vt);console_logf("[p2p] video feedback height=%u fps=%u bps=%u remb=%d pli=%d",q,fps,bps,br,pli);last_tr=vt;last_bps=bps;feedback_at=now();
   }
  }else if(last_tr>=0){vf_video_track(NULL,-1,NULL);last_tr=-1;}
  int camera=c->media&&c->video_track>=0&&rtcIsOpen(c->video_track)&&vf_video_camera_wanted()&&negotiated[1].codec==2;
  if(cam_running&&(!camera||!cam_want)){vf_video_camera_stop();cam_running=0;}
  /* Camera is advertised before remote subscription, but starts only on want. */
  if(camera&&cam_want&&!cam_running){vf_video_camera_start(c->video_track);cam_running=1;}
  int m=LOAD(&muted)||LOAD(&deafened);int announce=c->media&&announce_at&&now()>=announce_at&&announce_retries<3;
  if(announce){announce_retries++;announce_at=(!requested||!LOAD(&c->mesh_want))?now()+2000:0;interest_dirty=1;console_logf("[p2p] media advertisement refresh=%u",announce_retries);}
  if(m!=last_mute||camera!=last_cam||announce){last_mute=m;last_cam=camera;if(!mesh_send(io,mesh_track_info(self,m,camera,++mesh_local_tracks_version))){mesh_fail(c,10,-1);break;}}
  if(now()-last>=5000){last=now();console_logf("[p2p] negotiation remote_sdp=%d ice_tx=%u ice_rx=%u selected_pair=%d",remote,ice_sent,ice_received,pair_reported);console_logf("[p2p] state=%d tx=%u rx=%u capture=%u want=%d",st,LOAD(&c->sent),LOAD(&received),LOAD(&c->captured),LOAD(&c->mesh_want));}
  sceKernelDelayThread(10000);
 }
 if(!io->alive(io->opaque))result=c->media?0:-8;
 else if(LOAD(&c->overflow)&&result!=-7)result=-6;
cleanup:
 console_logf("[p2p] exit detail stage=%d overflow=%d workers=%d rx_ready=%d tx_ready=%d media=%d",LOAD(&c->mesh_failure),LOAD(&c->overflow),c->workers_started,LOAD(&c->rx_port),LOAD(&c->mesh_tx_ready),c->media);
 if(local_offer){vf_clear(local_offer,strlen(local_offer));free(local_offer);}
 SAVE(&media_ready,0);SAVE(&muted,1);SAVE(&deafened,1);SAVE(&c->stop,1);vf_video_end();stop_thread(c->tx);stop_thread(c->rx);
 if(c->pc[0]>=0){rtcSetLocalDescriptionCallback(c->pc[0],NULL);rtcSetLocalCandidateCallback(c->pc[0],NULL);rtcSetStateChangeCallback(c->pc[0],NULL);rtcSetIceStateChangeCallback(c->pc[0],NULL);rtcSetGatheringStateChangeCallback(c->pc[0],NULL);}
 for(int i=0;i<4;i++)if(tr[i]>=0){rtcSetMessageCallback(tr[i],NULL);rtcDeleteTrack(tr[i]);}
 if(c->pc[0]>=0)rtcDeletePeerConnection(c->pc[0]);
 int done=c->rtc_init_ok?vf_rtc_close_session_checked():(c->rtc_started?-6:0);
 console_logf("[p2p] negotiation remote_sdp=%d ice_tx=%u ice_rx=%u selected_pair=%d",remote,ice_sent,ice_received,pair_reported);
 playout_log(c);console_logf("[p2p] result=%d cleanup=%d tx=%u rx=%u",result,done,LOAD(&c->sent),LOAD(&received));
 if(done<0){quarantined=1;return -9;}
 for(unsigned i=0;i<c->nsp;i++)if(c->sp[i].dec)opus_decoder_destroy(c->sp[i].dec);
 event e;while(pop(c,&e))clear_event(&e);sceKernelDeleteMutex(c->mux);vf_clear(c,sizeof *c);free(c);return result;
}

/* Bound transport replacement; retain consent and authenticated peer checks
 * in the gateway worker. A fresh RTC object must never reuse old ICE state. */
int vf_native_mesh_run(const vf_mesh_io *io,const char *self,const char *peer,const char *uid,json_t *ice){
 json_t *pending=NULL,*saved_tracks=NULL,*saved_want=NULL;int result=-1;
 for(unsigned attempt=0;attempt<3;attempt++){
  result=vf_native_mesh_run_once(io,self,peer,uid,ice,&pending,&saved_tracks,&saved_want);
  if(result!=-11||!pending||!io->alive(io->opaque))break;
 }
 if(pending)json_decref(pending);if(saved_tracks)json_decref(saved_tracks);if(saved_want)json_decref(saved_want);
 return result==-11?-3:result;
}
