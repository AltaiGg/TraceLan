#include "lldp_cache.h"
#include <string.h>
void lldp_cache_expire(struct lldp_cache *cache,uint64_t now){
 for(unsigned i=0;i<LLDP_CACHE_SIZE;i++)if(cache->entries[i].used&&cache->entries[i].expires_ms<=now)memset(&cache->entries[i],0,sizeof(cache->entries[i]));
}
void lldp_cache_update(struct lldp_cache *cache,const uint8_t source[6],const struct lldp_neighbor *neighbor,uint64_t now){
 if(neighbor->chassis_length<2||neighbor->chassis_length>256||neighbor->port_length<2||neighbor->port_length>256||neighbor->ttl>65535)return;
 lldp_cache_expire(cache,now);struct lldp_entry *selected=NULL,*empty=NULL,*oldest=NULL;
 for(unsigned i=0;i<LLDP_CACHE_SIZE;i++){
 struct lldp_entry *entry=&cache->entries[i];
 if(entry->used&&entry->neighbor.protocol==neighbor->protocol&&entry->neighbor.chassis_length==neighbor->chassis_length&&entry->neighbor.port_length==neighbor->port_length&&
 !memcmp(entry->neighbor.chassis_id,neighbor->chassis_id,neighbor->chassis_length)&&
 !memcmp(entry->neighbor.port_id,neighbor->port_id,neighbor->port_length)){selected=entry;break;}
 if(!entry->used&&!empty)empty=entry;
 if(entry->used&&(!oldest||entry->received_ms<oldest->received_ms))oldest=entry;
 }
 if(!neighbor->ttl){if(selected)memset(selected,0,sizeof(*selected));return;}
 if(!selected){selected=empty?empty:oldest;if(!empty)cache->evicted++;}
 *selected=(struct lldp_entry){.used=true,.received_ms=now,.expires_ms=now+(uint64_t)neighbor->ttl*1000,.neighbor=*neighbor};
 memcpy(selected->source,source,6);
}
