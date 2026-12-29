#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "ip_validation.h"
#define IP(a,b,c,d) (((uint32_t)(a)<<24)|((uint32_t)(b)<<16)|((uint32_t)(c)<<8)|(d))
int main(void){
 uint32_t mask=IP(255,255,252,0),ip=IP(192,168,98,42),gw=IP(192,168,99,1),dns=IP(223,5,5,5);
 assert(validate_static_ip(ip,mask,gw,dns)==0);
 assert(validate_static_ip(ip,mask,0,0)==0);
 assert(validate_static_ip(IP(192,168,96,0),mask,gw,dns)==2);
 assert(validate_static_ip(IP(192,168,99,255),mask,gw,dns)==2);
 assert(validate_static_ip(ip,mask,IP(192,168,100,1),dns)==3);
 assert(validate_static_ip(ip,mask,ip,dns)==3);
 assert(validate_static_ip(ip,IP(255,0,255,0),gw,dns)==1);
 assert(validate_static_ip(ip,IP(255,255,255,255),0,dns)==1);
 assert(validate_static_ip(IP(224,1,2,3),mask,0,dns)==2);
 assert(validate_static_ip(IP(127,0,0,1),mask,0,dns)==2);
 assert(validate_static_ip(ip,mask,gw,IP(224,1,2,3))==4);
 puts("PASS: /22 static config, missing gateway/DNS, network/broadcast, gateway subnet/self, non-contiguous masks, multicast/loopback");
}
