#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include "ip_range.h"
#define IP(a,b,c,d) (((uint32_t)(a)<<24)|((uint32_t)(b)<<16)|((uint32_t)(c)<<8)|(d))
int main(void){
 uint32_t local=IP(192,168,98,42),mask=IP(255,255,252,0);
 assert(validate_ip_range(IP(192,168,96,1),IP(192,168,99,254),local,mask,1024)==0);
 assert(validate_ip_range(IP(192,168,98,0),IP(192,168,98,255),local,mask,1024)==0);
 assert(validate_ip_range(IP(192,168,96,0),IP(192,168,99,254),local,mask,1024)!=0);
 assert(validate_ip_range(IP(192,168,96,1),IP(192,168,99,255),local,mask,1024)!=0);
 assert(validate_ip_range(IP(192,168,99,254),IP(192,168,98,1),local,mask,1024)!=0);
 assert(validate_ip_range(IP(192,168,98,1),IP(192,168,100,1),local,mask,1024)!=0);
 assert(validate_ip_range(IP(192,168,98,1),IP(192,168,98,254),local,mask,100)!=0);
 assert(validate_ip_range(IP(192,168,98,1),IP(192,168,98,1),local,mask,1024)==0);
 assert(validate_ip_range(IP(223,255,255,250),IP(224,0,0,5),IP(192,168,1,1),IP(128,0,0,0),1024)!=0);
 puts("PASS: /22 full range, .0/.255 interior addresses, network/broadcast exclusion, reversed/outside/over-limit/single address");
}
