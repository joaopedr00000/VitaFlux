#pragma once
typedef enum { UP_IDLE,UP_CHECKING,UP_DOWNLOADING,UP_VERIFYING,UP_READY,UP_CURRENT,UP_FAILED,UP_MANUAL,UP_CANCELLED,UP_UNTRUSTED } update_state;
int update_recover_startup(void);
void update_confirm_boot(void);
void update_start(const char *ca);
update_state update_poll(int *percent);
void update_cancel(void);
void update_commit(void);
int vf_update_request_apply(void);
const char *vf_update_status(update_state s);
