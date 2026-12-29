#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include "port_scan.h"
#include "job_runner.h"
#include "identify_command.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "lwip/sockets.h"
#include "lwip/inet.h"
static esp_netif_t *eth;
static SemaphoreHandle_t lock;
static uint32_t target;
static uint16_t ports[64];
/* 0 untested, 1 open, 2 refused, 3 timeout, 4 error, 5 reset */
static uint8_t results[64];
static int errors[64],elapsed_ms[64];
static unsigned count,progress,task_id,link_at_start;
static bool running,cancel;
static int state;
static int64_t started,duration;
static unsigned observation_session;
static int probe(uint16_t port,int *error) {
 int fd=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);if(fd<0){*error=errno;return 4;}
 int flags=fcntl(fd,F_GETFL,0);
 if(flags<0||fcntl(fd,F_SETFL,flags|O_NONBLOCK)<0){*error=errno;close(fd);return 4;}
 struct sockaddr_in addr={.sin_family=AF_INET,.sin_port=htons(port),.sin_addr={.s_addr=target}};
 int rc=connect(fd,(struct sockaddr*)&addr,sizeof(addr));int err=0;
 if(rc<0){err=errno;if(err==EINPROGRESS){
 fd_set wf,ef;FD_ZERO(&wf);FD_ZERO(&ef);FD_SET(fd,&wf);FD_SET(fd,&ef);struct timeval timeout={.tv_sec=0,.tv_usec=300000};
 rc=select(fd+1,NULL,&wf,&ef,&timeout);
 if(rc==0){close(fd);*error=ETIMEDOUT;return 3;}
 if(rc<0)err=errno;else{socklen_t length=sizeof(err);if(getsockopt(fd,SOL_SOCKET,SO_ERROR,&err,&length)<0)err=errno;}
 }}
 close(fd);*error=err;return err==0?1:err==ECONNREFUSED?2:err==ECONNRESET?5:err==ETIMEDOUT?3:4;
}
static void worker(void *arg){
 esp_netif_ip_info_t initial={0};esp_netif_get_ip_info(eth,&initial);
 for(unsigned i=0;i<count;i++){
 xSemaphoreTake(lock,portMAX_DELAY);bool stop=cancel;xSemaphoreGive(lock);
 esp_netif_ip_info_t now={0};esp_netif_get_ip_info(eth,&now);
 if(stop||link_at_start!=job_runner_link_generation()||!esp_netif_is_netif_up(eth)||now.ip.addr!=initial.ip.addr){xSemaphoreTake(lock,portMAX_DELAY);state=stop?3:4;xSemaphoreGive(lock);break;}
 int64_t probe_started=esp_timer_get_time();
 int err=0,status=probe(ports[i],&err);
 int took=(esp_timer_get_time()-probe_started)/1000;
 xSemaphoreTake(lock,portMAX_DELAY);results[i]=status;errors[i]=err;elapsed_ms[i]=took;progress=i+1;xSemaphoreGive(lock);
 }
 xSemaphoreTake(lock,portMAX_DELAY);if(state==1)state=2;running=false;duration=(esp_timer_get_time()-started)/1000;
 printf("TCP task=%u state=%d done=%u/%u ms=%lld\n",task_id,state,progress,count,duration);xSemaphoreGive(lock);vTaskDelete(NULL);
}
void port_scan_init(esp_netif_t *n){eth=n;lock=xSemaphoreCreateMutex();configASSERT(lock);}
bool port_scan_running(void){xSemaphoreTake(lock,portMAX_DELAY);bool value=running;xSemaphoreGive(lock);return value;}
int port_scan_config(const uint8_t *ip){
 uint32_t host=((uint32_t)ip[0]<<24)|((uint32_t)ip[1]<<16)|((uint32_t)ip[2]<<8)|ip[3];
 if(!host||ip[0]==0||ip[0]>=224||ip[0]==127||host==0xffffffff)return 1;
 xSemaphoreTake(lock,portMAX_DELAY);if(running){xSemaphoreGive(lock);return 2;}target=htonl(host);count=progress=0;state=0;memset(results,0,sizeof(results));xSemaphoreGive(lock);return 0;
}
int port_scan_add(const uint16_t *values,unsigned n){
 xSemaphoreTake(lock,portMAX_DELAY);if(running||count+n>64){xSemaphoreGive(lock);return 1;}
 for(unsigned i=0;i<n;i++)if(!values[i]){xSemaphoreGive(lock);return 1;}
 for(unsigned i=0;i<n;i++){bool duplicate=false;for(unsigned j=0;j<count;j++)if(ports[j]==values[i])duplicate=true;if(!duplicate)ports[count++]=values[i];}
 xSemaphoreGive(lock);return 0;
}
int port_scan_start(void){
 const unsigned generation=job_runner_link_generation();
 esp_netif_ip_info_t ip={0};esp_netif_get_ip_info(eth,&ip);if(!ip.ip.addr||!esp_netif_is_netif_up(eth))return 1;
 xSemaphoreTake(lock,portMAX_DELAY);if(running||!count||!target){xSemaphoreGive(lock);return 2;}
 if(generation!=job_runner_link_generation()){xSemaphoreGive(lock);return 1;}
 link_at_start=generation;observation_session=identify_session();progress=0;state=1;running=true;cancel=false;task_id++;started=esp_timer_get_time();duration=0;memset(results,0,sizeof(results));
 if(xTaskCreate(worker,"tcp_scan",4096,NULL,3,NULL)!=pdPASS){running=false;state=0;xSemaphoreGive(lock);return 3;}xSemaphoreGive(lock);return 0;
}
void port_scan_cancel(void){xSemaphoreTake(lock,portMAX_DELAY);cancel=true;xSemaphoreGive(lock);}
int port_scan_json(char *out,int capacity,unsigned cursor){
 if(!out||capacity<=0)return -1;
 xSemaphoreTake(lock,portMAX_DELAY);
 const bool stale=state!=0 && link_at_start!=job_runner_link_generation();
 const unsigned visible_progress=stale?0:progress;
 if(cursor>visible_progress)cursor=visible_progress;
 unsigned end=cursor+5;
 if(end>visible_progress)end=visible_progress;
 int written=snprintf(out,capacity,"{\"task\":%u,\"state\":%d,\"done\":%u,\"total\":%u,\"next\":%u,\"ms\":%lld,%s\"rows\":[",task_id,stale?4:state,visible_progress,count,end,running?(esp_timer_get_time()-started)/1000:duration,stale?"\"network_changed\":true,":"");
 if(written<0||written>=capacity)goto too_small;
 for(unsigned i=cursor;i<end;i++){
     int remaining=capacity-written;
     int size=snprintf(out+written,remaining,"%s{\"port\":%u,\"status\":%u,\"error\":%d,\"elapsed\":%d}",i==cursor?"":",",ports[i],results[i],errors[i],elapsed_ms[i]);
     if(size<0||size>=remaining)goto too_small;
     written+=size;
 }
 if(capacity-written<3)goto too_small;
 memcpy(out+written,"]}",3);
 xSemaphoreGive(lock);
 return written+2;
too_small:
 out[0]=0;
 xSemaphoreGive(lock);
 return -1;
}

void identify_append_tcp(uint32_t address, cJSON *evidence)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    if (state && target == address && link_at_start == job_runner_link_generation() &&
        observation_session == identify_session()) {
        cJSON *open_ports = cJSON_AddArrayToObject(evidence, "open_ports");
        if (open_ports) {
            for (unsigned i = 0; i < progress; ++i) {
                if (results[i] == 1)
                    cJSON_AddItemToArray(open_ports, cJSON_CreateNumber(ports[i]));
            }
        }
    }
    xSemaphoreGive(lock);
}
