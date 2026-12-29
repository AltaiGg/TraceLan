#include "ip_validation.h"
static int unicast(uint32_t ip){unsigned first=ip>>24;return ip&&first&&first!=127&&first<224;}
int validate_static_ip(uint32_t ip,uint32_t mask,uint32_t gateway,uint32_t dns){
 uint32_t inverse=~mask;if(!mask||(inverse&(inverse+1))||inverse<3)return 1;
 uint32_t network=ip&mask,broadcast=network|inverse;
 if(!unicast(ip)||ip==network||ip==broadcast)return 2;
 if(gateway&&(!unicast(gateway)||(gateway&mask)!=network||gateway==network||gateway==broadcast||gateway==ip))return 3;
 if(dns&&!unicast(dns))return 4;
 return 0;
}
