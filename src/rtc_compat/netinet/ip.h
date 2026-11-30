#pragma once
#include <stdint.h>
#include <netinet/in.h>
#include <netinet/in_systm.h>
/* IPv4 wire header; raw INET sockets remain disabled in usrsctp. */
struct ip {
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
 uint8_t ip_v:4, ip_hl:4;
#else
 uint8_t ip_hl:4, ip_v:4;
#endif
 uint8_t ip_tos;
 uint16_t ip_len,ip_id,ip_off;
 uint8_t ip_ttl,ip_p;
 uint16_t ip_sum;
 struct in_addr ip_src,ip_dst;
};
#define IPVERSION 4
#define IP_RF 0x8000
#define IP_DF 0x4000
#define IP_MF 0x2000
#define IP_OFFMASK 0x1fff
#define IP_MAXPACKET 65535
#define IPTOS_ECN_NOTECT 0
#define IPTOS_ECN_ECT1 1
#define IPTOS_ECN_ECT0 2
#define IPTOS_ECN_CE 3
#define IPTOS_ECN_MASK 3
#define IPTOS_DSCP_EF 0xb8
#define IPTOS_PREC_NETCONTROL 0xe0
#define IPTOS_PREC_INTERNETCONTROL 0xc0
#define IPTOS_PREC_CRITIC_ECP 0xa0
#define IPTOS_PREC_FLASHOVERRIDE 0x80
#define IPTOS_PREC_FLASH 0x60
#define IPTOS_PREC_IMMEDIATE 0x40
#define IPTOS_PREC_PRIORITY 0x20
#define IPTOS_PREC_ROUTINE 0
#define IPOPT_EOL 0
#define IPOPT_NOP 1
#define IPOPT_RR 7
#define IPOPT_TS 68
#define IPOPT_SECURITY 130
#define IPOPT_LSRR 131
#define IPOPT_SATID 136
#define IPOPT_SSRR 137
#define MAXTTL 255
#define IPDEFTTL 64
#define IPFRAGTTL 60
#define IPTTLDEC 1
