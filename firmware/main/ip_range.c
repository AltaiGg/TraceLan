#include "ip_range.h"
int validate_ip_range(uint32_t start,uint32_t end,uint32_t local,uint32_t mask,unsigned maximum){
 uint32_t inverse=~mask,network=local&mask,broadcast=network|inverse;
 if(!local||!mask||(inverse&(inverse+1))||!maximum||start>end||end-start>=maximum)return 1;
 if((start&mask)!=network||(end&mask)!=network||start==network||end==broadcast)return 2;
 if(!(start>>24)||(start>>24)>=224||(start>>24)==127||(end>>24)>=224||(end>>24)==127)return 3;
 return 0;
}
