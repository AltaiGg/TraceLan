// Simulate both staged commits and immediate writes followed by errors.
#define ESP_ERR_NVS_NOT_FOUND 71
#define ESP_ERR_NVS_INVALID_LENGTH 72
static unsigned writes;
#define xSemaphoreCreateMutex() 1
#define xSemaphoreCreateBinary() 2
#define configASSERT assert
#define NVS_READONLY 1
#define NVS_READWRITE 2
typedef int nvs_handle_t;
static struct config staged,durable;
static bool opened;
static unsigned failure;
static int nvs_open(const char *name,int flags,int *h){
 assert(!opened&&!strcmp(name,"network"));
 if(flags==NVS_READWRITE && failure==1)return ESP_FAIL;
 opened=true;*h=flags;return ESP_OK;
}
static int nvs_set_blob(int h,const char *key,const void *data,size_t size){
 assert(opened&&h==NVS_READWRITE&&!strcmp(key,"config")&&size==sizeof staged);
 writes++;
 if(failure==2 || (failure==6 && writes==2))return ESP_FAIL;
 if(failure>=4 && writes==1){
   memcpy(&durable,data,size);
   if(failure!=5)return ESP_FAIL;
 }
 memcpy(&staged,data,size);return ESP_OK;
}
static int nvs_commit(int h){
 assert(opened&&h==NVS_READWRITE);
 if(failure==3 || (failure==5 && writes==1))return ESP_FAIL;
 durable=staged;return ESP_OK;
}
static void nvs_close(int h){
 assert(opened);opened=false;memset(&staged,0,sizeof staged);
}
static int nvs_get_blob(int h,const char *key,void *out,size_t *size){
 assert(opened&&(h==NVS_READONLY||h==NVS_READWRITE)&&!strcmp(key,"config")&&*size==sizeof durable);
 if(durable.version==99)return ESP_ERR_NVS_INVALID_LENGTH;
 if(!durable.version)return ESP_ERR_NVS_NOT_FOUND;
 memcpy(out,&durable,*size);return ESP_OK;
}
#include "network_impl.inc"
static void restart(void){
 assert(!opened&&!busy&&!pending);
 static_mode=false;state=error=rollback_state=rollback_error=0;
 memset(&candidate,0,sizeof candidate);
 memset(&live,0,sizeof live);dns_addr=step=0;
 net_config_init(&interface);
 assert(!opened);
}
static void configure(bool dhcp){
 writes=0;
 const uint8_t fields[16]={192,168,11,230,255,255,255,0,192,168,11,1,1,1,1,1};
 assert(net_config_start_checked(fields,dhcp,NULL)==0&&pending);
 void (*run)(void *)=pending;pending=NULL;run(NULL);
 assert(!busy&&!opened);
 if(failure)assert(state==6&&error==ESP_FAIL&&rollback_state==(failure==6?2:1));
 else assert(state==2&&static_mode==!dhcp);
}
int main(void){
 restart();assert(!step&&!static_mode);
 failure=4;
 configure(false);
 restart();assert(!static_mode&&!step&&!durable.ip);
 failure=0;
 durable.version=99;
 configure(true);
 assert(durable.version==1&&!durable.ip);
 configure(false);
 struct config original=durable;
 assert(ntohl(original.ip)==0xc0a80be6 && ntohl(original.mask)==0xffffff00 &&
        ntohl(original.gateway)==0xc0a80b01 && ntohl(original.dns)==0x01010101);
 for(failure=1;failure<=5;failure++){
   restart();
   assert(static_mode&&live.ip.addr==original.ip&&dns_addr==original.dns);
   configure(true);
   assert(static_mode&&live.ip.addr==original.ip&&dns_addr==original.dns);
   assert(!memcmp(&durable,&original,sizeof durable));
 }
 failure=6;
 configure(true);
 assert(static_mode&&rollback_error==ESP_FAIL&&durable.ip==0);
 assert(net_config_mode()==1); // Storage failure alone does not invalidate the live interface.
 mode_unknown=true;
 assert(net_config_mode()==-1);
 char json[256];
 assert(net_config_json(json,sizeof json)<(int)sizeof json);
 assert(strstr(json,"\"storage_error\":-1") && strstr(json,"\"interface_error\":0"));
 failure=0;
 configure(true);
 assert(net_config_json(json,sizeof json)<(int)sizeof json && !strstr(json,"storage_error"));
 assert(net_config_mode()==0&&!live.ip.addr&&!dns_addr);
 assert(durable.version==1&&!durable.ip&&!durable.mask&&!durable.gateway&&!durable.dns);
 for(unsigned i=0;i<2;i++){
   restart();assert(!step&&!static_mode&&!live.ip.addr&&!dns_addr);
 }
 struct config dhcp_record=durable;
 for(failure=1;failure<=5;failure++){
   restart();
   assert(net_config_mode()==0&&!live.ip.addr&&!dns_addr);
   configure(false);
   assert(net_config_mode()==0&&!live.ip.addr&&!dns_addr);
   assert(!memcmp(&durable,&dhcp_record,sizeof durable));
   assert(net_config_json(json,sizeof json)<(int)sizeof json);
   assert(strstr(json,"\"error\":-1") && strstr(json,"\"rollback\":1"));
 }
 failure=0;
 configure(false);restart();
 assert(static_mode&&live.netmask.addr==original.mask&&live.gw.addr==original.gateway);
 puts("PASS: static -> DHCP -> two simulated boots -> static, failures in both transition directions, including immediate write errors, commit errors and failed storage rollback");
}
