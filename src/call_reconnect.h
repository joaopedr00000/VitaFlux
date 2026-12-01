#pragma once
#include <stdint.h>
#define VF_RECONNECT_MAX 5u
#define VF_RTC_GRACE_MS 5000ull
static inline uint64_t vf_reconnect_delay(unsigned attempt){
 return attempt<4u ? (2000ull<<attempt) : 30000ull;
}
static inline int vf_rtc_disconnected_expired(uint64_t now,uint64_t since){
 return since && now>=since && now-since>=VF_RTC_GRACE_MS;
}
