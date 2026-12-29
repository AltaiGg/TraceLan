#include "access_history.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <arpa/inet.h>
int main(void)
{
    char out[1000];
    uint32_t ip=inet_addr("192.168.98.42"), mask=inet_addr("255.255.252.0"), gw=inet_addr("192.168.99.1");
    assert(!access_history_json(8,out,sizeof out) && !strcmp(out,"{\"rows\":[]}"));
    double bad[]={-1,0,NAN,INFINITY,1.25,9};
    for(unsigned i=0;i<sizeof bad/sizeof *bad;i++)assert(access_history_json(bad[i],out,sizeof out)==1);
    access_history_sample(ip,mask,gw,1,12);
    access_history_sample(ip,mask,gw,1,13);
    assert(!access_history_json(8,out,sizeof out));
    assert(!strcmp(out,"{\"rows\":[{\"ip\":\"192.168.98.42\",\"mask\":\"255.255.252.0\",\"gw\":\"192.168.99.1\",\"uptime\":12}]}"));
    access_history_sample(0,0,0,1,14);
    access_history_sample(ip,mask,gw,1,15);
    access_history_sample(ip,mask,gw,2,16);
    assert(!access_history_json(2,out,sizeof out));
    assert(strstr(out,":16},") && strstr(out,":15}]}") && !strstr(out,":12}"));
    for(unsigned i=0;i<10;i++)access_history_sample(UINT32_MAX,UINT32_MAX,UINT32_MAX,i,UINT32_MAX-i);
    assert(!access_history_json(8,out,sizeof out));
    assert(strstr(out,"4294967286},") && strstr(out,"4294967293}]}") && !strstr(out,"4294967294"));
    size_t length=strlen(out);
    for(size_t i=0;i<=length;i++)assert(access_history_json(8,out,i)==5);
    access_history_reset();
    assert(!access_history_json(8,out,sizeof out) && !strcmp(out,"{\"rows\":[]}"));
    puts("PASS: BLE session history deduplication, link generations, bounded JSON, eviction and reset");
}
