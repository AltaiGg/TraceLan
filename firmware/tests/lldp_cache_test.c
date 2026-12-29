#include "lldp_cache.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
static unsigned count(struct lldp_cache *c){unsigned n=0;for(unsigned i=0;i<LLDP_CACHE_SIZE;i++)n+=c->entries[i].used;return n;}
int main(void){
 struct lldp_cache c={0};struct lldp_neighbor n={.ttl=120,.chassis_length=2,.port_length=2,.chassis_id={7,1},.port_id={7,1}};strcpy(n.name,"switch");uint8_t mac[]={2,0,0,0,0,1};
 lldp_cache_update(&c,mac,&n,0);assert(count(&c)==1);lldp_cache_expire(&c,119999);assert(count(&c)==1);lldp_cache_expire(&c,120000);assert(count(&c)==0);
 lldp_cache_update(&c,mac,&n,200000);strcpy(n.name,"updated");lldp_cache_update(&c,mac,&n,210000);assert(count(&c)==1&&!strcmp(c.entries[0].neighbor.name,"updated"));
 n.ttl=0;lldp_cache_update(&c,mac,&n,220000);assert(count(&c)==0);lldp_cache_update(&c,mac,&n,220000);assert(count(&c)==0);
 n.chassis_length=2;n.chassis_id[0]=7;n.chassis_id[1]=1;n.port_length=2;n.port_id[0]=7;n.port_id[1]=1;n.ttl=120;
 lldp_cache_update(&c,mac,&n,230000);n.port_id[1]=2;lldp_cache_update(&c,mac,&n,230001);assert(count(&c)==2);
 n.ttl=0;lldp_cache_update(&c,mac,&n,230002);assert(count(&c)==1);
 n.ttl=120;n.port_id[1]=1;n.protocol=2;lldp_cache_update(&c,mac,&n,230003);assert(count(&c)==2);
 memset(&c,0,sizeof(c));
 n.ttl=65535;for(unsigned i=0;i<9;i++){mac[5]=i;n.port_id[1]=i;lldp_cache_update(&c,mac,&n,300000+i);}
 assert(count(&c)==8&&c.evicted==1);for(unsigned i=0;i<8;i++)assert(c.entries[i].source[5]!=0);
 lldp_cache_expire(&c,300008+65535000ULL);assert(count(&c)==0);
 lldp_cache_update(&c,mac,&n,5000000000ULL);assert(count(&c)==1);lldp_cache_expire(&c,5000000000ULL+65535000ULL);assert(count(&c)==0);
 n.ttl=2;
 lldp_cache_update(&c,mac,&n,100000);
 lldp_cache_update(&c,mac,&n,101500);
 lldp_cache_expire(&c,102000);
 assert(count(&c)==1); /* Refreshed announcement survives the former deadline. */
 lldp_cache_expire(&c,103499);
 assert(count(&c)==1);
 lldp_cache_expire(&c,103500);
 assert(count(&c)==0);
 puts("PASS: LLDP cache expiry boundary, refresh, withdrawal, unknown withdrawal, eight-source cap/oldest eviction, max TTL and 64-bit uptime");
}
