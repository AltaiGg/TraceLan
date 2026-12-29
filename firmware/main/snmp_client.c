#include <stdio.h>
#include <string.h>
#include <errno.h>
#include "snmp_client.h"
#include "snmp_codec.h"
#include "job_runner.h"
#include "identify_command.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "lwip/sockets.h"
#include "lwip/inet.h"
#include "cJSON.h"
static SemaphoreHandle_t lock;
static esp_netif_t *eth;
static uint8_t target[4];
static char community[65],oid_input[1537],oids[8][192];
static unsigned oid_count,row_count,task_id,link_at_start;
static bool busy,cancel,walk,limited;
static int state,error,agent_error;
static int64_t started,duration;
static unsigned observation_session;
static struct snmp_value rows[64];
static esp_timer_handle_t secret_timer;
static void wipe(void *data,size_t length){volatile uint8_t *p=data;while(length--)*p++=0;}
static bool stopped(void){xSemaphoreTake(lock,portMAX_DELAY);bool stop=cancel||link_at_start!=job_runner_link_generation();xSemaphoreGive(lock);return stop;}
static int query(int fd,const char *oid,bool next,struct snmp_value *value){
 uint8_t request[512],response[1472];uint32_t id=esp_random()&0x7fffffff;
 int length=snmp_request(request,sizeof(request),id,community,oid,next);if(length<0)return EINVAL;
 if(send(fd,request,length,0)!=length){wipe(request,sizeof(request));return errno;}
 wipe(request,sizeof(request));int64_t deadline=esp_timer_get_time()+1500000LL;
 while(!stopped()&&esp_timer_get_time()<deadline&&esp_timer_get_time()-started<30000000LL){
 int n=recv(fd,response,sizeof(response),0);if(n<0){if(errno==EAGAIN||errno==EWOULDBLOCK)continue;return errno;}
 int result=snmp_response(response,n,id,community,value);wipe(response,sizeof(response));
 if(result<0){return EPROTO;}
 if(result==1){return 1000+value->agent_error;}
 return result==2?2000:0;
 }
 return stopped()?ECANCELED:ETIMEDOUT;
}
static void worker(void *arg){
 int fd=-1,rc=0;struct snmp_value result;char current[192];esp_netif_ip_info_t initial={0};esp_netif_get_ip_info(eth,&initial);
 fd=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);if(fd<0){rc=errno;goto finish;}
 struct timeval tv={.tv_sec=0,.tv_usec=200000};setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof(tv));
 struct sockaddr_in address={.sin_family=AF_INET,.sin_port=htons(161)};memcpy(&address.sin_addr.s_addr,target,4);
 if(connect(fd,(struct sockaddr*)&address,sizeof(address))<0){rc=errno;goto finish;}
 unsigned index=0;strcpy(current,oids[0]);
 while(!stopped()){
 if(esp_timer_get_time()-started>=30000000LL){limited=true;break;}
 esp_netif_ip_info_t now={0};esp_netif_get_ip_info(eth,&now);if(!esp_netif_is_netif_up(eth)||now.ip.addr!=initial.ip.addr){rc=ENETDOWN;break;}
 rc=query(fd,current,walk,&result);
 if(rc==2000){if(walk&&result.type==0x82){rc=0;break;}rc=0;}
 else if(rc)break;
 if(walk){if(!snmp_oid_within(oids[0],result.oid))break;if(snmp_oid_compare(result.oid,current)!=1){rc=EPROTO;break;}}
 else if(snmp_oid_compare(result.oid,current)!=0){rc=EPROTO;break;}
 xSemaphoreTake(lock,portMAX_DELAY);rows[row_count++]=result;unsigned count=row_count;xSemaphoreGive(lock);
 if(count==64){limited=walk;break;}
 if(walk)strcpy(current,result.oid);else{if(++index>=oid_count)break;strcpy(current,oids[index]);}
 vTaskDelay(pdMS_TO_TICKS(30));
 }
finish:
 if(fd>=0){close(fd);}
 wipe(community,sizeof(community));wipe(&result,sizeof(result));
 xSemaphoreTake(lock,portMAX_DELAY);agent_error=rc>=1000&&rc<2000?rc-1000:0;error=rc;state=cancel?3:rc?4:2;duration=(esp_timer_get_time()-started)/1000;busy=false;xSemaphoreGive(lock);vTaskDelete(NULL);
}
static void expire_secret(void *arg){xSemaphoreTake(lock,portMAX_DELAY);if(!busy)wipe(community,sizeof(community));xSemaphoreGive(lock);}
void snmp_client_init(esp_netif_t *n){eth=n;lock=xSemaphoreCreateMutex();configASSERT(lock);esp_timer_create_args_t args={.callback=expire_secret,.name="snmp_secret"};ESP_ERROR_CHECK(esp_timer_create(&args,&secret_timer));}
bool snmp_client_running(void){xSemaphoreTake(lock,portMAX_DELAY);bool value=busy;xSemaphoreGive(lock);return value;}
int snmp_client_config(const uint8_t ip[4],bool use_walk){
 if(!ip[0]||ip[0]>=224||ip[0]==127)return 1;
 xSemaphoreTake(lock,portMAX_DELAY);if(busy){xSemaphoreGive(lock);return 2;}memcpy(target,ip,4);walk=use_walk;esp_timer_stop(secret_timer);esp_timer_start_once(secret_timer,60000000LL);wipe(community,sizeof(community));oid_input[0]=0;oid_count=row_count=0;state=error=agent_error=0;duration=0;limited=false;xSemaphoreGive(lock);return 0;
}
static int append(char *target,size_t cap,const uint8_t *data,unsigned length){size_t used=strlen(target);if(used+length>=cap||memchr(data,0,length))return 1;memcpy(target+used,data,length);target[used+length]=0;return 0;}
int snmp_client_community(const uint8_t *data,unsigned length){xSemaphoreTake(lock,portMAX_DELAY);int rc=busy?2:append(community,sizeof(community),data,length);xSemaphoreGive(lock);return rc;}
int snmp_client_oids(const uint8_t *data,unsigned length){xSemaphoreTake(lock,portMAX_DELAY);int rc=busy?2:append(oid_input,sizeof(oid_input),data,length);xSemaphoreGive(lock);return rc;}
int snmp_client_start(void){
 const unsigned generation=job_runner_link_generation();
 esp_netif_ip_info_t ip={0};esp_netif_get_ip_info(eth,&ip);if(!ip.ip.addr||!esp_netif_is_netif_up(eth))return 1;
 xSemaphoreTake(lock,portMAX_DELAY);if(busy||!community[0]||!oid_input[0]){xSemaphoreGive(lock);return 2;}
 oid_count=0;const char *p=oid_input;
 while(*p){while(*p=='\n'||*p=='\r'||*p==' '||*p==',')p++;if(!*p)break;const char *start=p;while(*p&&*p!='\n'&&*p!='\r'&&*p!=' '&&*p!=',')p++;unsigned n=p-start;if(oid_count>=8||n>=sizeof(oids[0])){xSemaphoreGive(lock);return 1;}memcpy(oids[oid_count],start,n);oids[oid_count][n]=0;uint8_t test[160];if(snmp_oid_encode(oids[oid_count],test,sizeof(test))<0){xSemaphoreGive(lock);return 1;}oid_count++;}
 if(!oid_count||(walk&&oid_count!=1)){xSemaphoreGive(lock);return 1;}
 if(generation!=job_runner_link_generation()){xSemaphoreGive(lock);return 1;}
 link_at_start=generation;observation_session=identify_session();esp_timer_stop(secret_timer);cancel=false;busy=true;limited=false;state=1;error=agent_error=0;row_count=0;task_id++;started=esp_timer_get_time();duration=0;
 if(xTaskCreate(worker,"snmp_client",8192,NULL,3,NULL)!=pdPASS){busy=false;state=4;error=ENOMEM;wipe(community,sizeof(community));xSemaphoreGive(lock);return 3;}
 xSemaphoreGive(lock);return 0;
}
void snmp_client_cancel(void){if(!lock)return;xSemaphoreTake(lock,portMAX_DELAY);cancel=true;if(!busy)wipe(community,sizeof(community));xSemaphoreGive(lock);}
int snmp_client_json(char *out,int capacity,unsigned cursor,unsigned part){
 xSemaphoreTake(lock,portMAX_DELAY);cJSON *j=cJSON_CreateObject();if(!j){xSemaphoreGive(lock);return snprintf(out,capacity,"{\"state\":4,\"error\":257}");}
 const bool stale=state!=0 && link_at_start!=job_runner_link_generation();
 const unsigned visible_count=stale?0:row_count;
 if(cursor>visible_count){cursor=visible_count;}
 if(stale)cJSON_AddBoolToObject(j,"network_changed",true);
 if(state){
    char address[16];
    snprintf(address,sizeof address,"%u.%u.%u.%u",target[0],target[1],target[2],target[3]);
    cJSON_AddStringToObject(j,"target",address);
 }
 cJSON_AddNumberToObject(j,"task",task_id);cJSON_AddNumberToObject(j,"state",stale?4:state);cJSON_AddNumberToObject(j,"error",stale?ENETDOWN:error);cJSON_AddNumberToObject(j,"agent_error",stale?0:agent_error);cJSON_AddNumberToObject(j,"count",visible_count);cJSON_AddBoolToObject(j,"limited",!stale&&!busy&&limited);cJSON_AddNumberToObject(j,"ms",busy?(esp_timer_get_time()-started)/1000:duration);
 if(cursor<visible_count){struct snmp_value *v=&rows[cursor];size_t length=strlen(v->value),offset=part*80;if(offset>length)offset=length;char chunk[81]={0};size_t n=length-offset;if(n>80)n=80;memcpy(chunk,v->value+offset,n);bool more=offset+n<length;cJSON_AddStringToObject(j,"oid",v->oid);cJSON_AddStringToObject(j,"value",chunk);cJSON_AddNumberToObject(j,"type",v->type);cJSON_AddBoolToObject(j,"hex",v->hex);cJSON_AddBoolToObject(j,"truncated",v->truncated);cJSON_AddNumberToObject(j,"next",more?cursor:cursor+1);cJSON_AddNumberToObject(j,"part",more?part+1:0);}
 else{cJSON_AddNumberToObject(j,"next",cursor);cJSON_AddNumberToObject(j,"part",0);}
 bool ok=cJSON_PrintPreallocated(j,out,capacity,false);cJSON_Delete(j);xSemaphoreGive(lock);if(!ok)return snprintf(out,capacity,"{\"state\":4,\"error\":258}");return strlen(out);
}

void identify_append_snmp(uint32_t address, cJSON *evidence)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    if (state && !memcmp(&address, target, sizeof target) &&
        link_at_start == job_runner_link_generation() && observation_session == identify_session()) {
        for (unsigned i = 0; i < row_count; ++i) {
            const struct snmp_value *row = &rows[i];
            if (row->type == 4 && !row->hex && !row->truncated &&
                !strcmp(row->oid, "1.3.6.1.2.1.1.1.0")) {
                cJSON_AddStringToObject(evidence, "sys_descr", row->value);
                break;
            }
        }
    }
    xSemaphoreGive(lock);
}
