#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include "ssh_terminal.h"
#include "libssh2.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "lwip/sockets.h"
#include "lwip/inet.h"
#define RX_SIZE 4096
#define TX_SIZE 512
static SemaphoreHandle_t lock;
static esp_netif_t *eth;
static bool active,stop;
static int state,error;
static uint32_t target,begin,end,session_id;
static unsigned port,tx_length;
static uint8_t rx[RX_SIZE],tx[TX_SIZE];
static void clear_private(void *p,size_t length){volatile uint8_t *v=p;while(length--)*v++=0;}
static void append(uint8_t c){xSemaphoreTake(lock,portMAX_DELAY);rx[end%RX_SIZE]=c;end++;if(end-begin>RX_SIZE)begin=end-RX_SIZE;xSemaphoreGive(lock);}
static bool stopping(void){xSemaphoreTake(lock,portMAX_DELAY);bool value=stop;xSemaphoreGive(lock);return value;}
static char fingerprint[65];
static char username[65], password[129];
static bool approved, credentials_ready;
static void hex_hash(const unsigned char *hash){static const char hex[]="0123456789abcdef";for(unsigned i=0;i<32;i++){fingerprint[i*2]=hex[hash[i]>>4];fingerprint[i*2+1]=hex[hash[i]&15];}fingerprint[64]=0;}
static bool deadline(int64_t start){return stopping()||esp_timer_get_time()-start>15000000LL;}
static void pause_io(void){vTaskDelay(pdMS_TO_TICKS(20));}
static void worker(void *arg){
 int fd=-1,err=0,rc=0;LIBSSH2_SESSION *ssh=NULL;LIBSSH2_CHANNEL *channel=NULL;
 esp_netif_ip_info_t initial={0};esp_netif_get_ip_info(eth,&initial);
 fd=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);if(fd<0){err=errno;goto finish;}
 if(fcntl(fd,F_SETFL,O_NONBLOCK)<0){err=errno;goto finish;}
 struct sockaddr_in address={.sin_family=AF_INET,.sin_port=htons(port),.sin_addr={.s_addr=target}};
 if(connect(fd,(struct sockaddr*)&address,sizeof(address))<0){
 if(errno!=EINPROGRESS){err=errno;goto finish;}
 bool ready=false;for(int i=0;i<30&&!stopping();i++){fd_set wf;FD_ZERO(&wf);FD_SET(fd,&wf);struct timeval tv={.tv_sec=0,.tv_usec=100000};int selected=select(fd+1,NULL,&wf,NULL,&tv);if(selected<0){err=errno;goto finish;}if(selected>0){socklen_t n=sizeof(err);if(getsockopt(fd,SOL_SOCKET,SO_ERROR,&err,&n)<0)err=errno;if(err)goto finish;ready=true;break;}}
 if(!ready){err=ETIMEDOUT;goto finish;}}
 ssh=libssh2_session_init();if(!ssh){err=ENOMEM;goto finish;}libssh2_session_set_blocking(ssh,0);
 int64_t phase=esp_timer_get_time();
 while((rc=libssh2_session_handshake(ssh,fd))==LIBSSH2_ERROR_EAGAIN&&!deadline(phase))pause_io();
 if(rc){err=rc;goto finish;}
 const unsigned char *hash=(const unsigned char*)libssh2_hostkey_hash(ssh,LIBSSH2_HOSTKEY_HASH_SHA256);
 if(!hash){err=-1001;goto finish;}
 xSemaphoreTake(lock,portMAX_DELAY);hex_hash(hash);state=6;xSemaphoreGive(lock);
 phase=esp_timer_get_time();
 for(;;){xSemaphoreTake(lock,portMAX_DELAY);bool ok=approved&&credentials_ready;xSemaphoreGive(lock);if(ok)break;if(stopping()||esp_timer_get_time()-phase>120000000LL){err=ETIMEDOUT;goto finish;}pause_io();}
 xSemaphoreTake(lock,portMAX_DELAY);state=7;xSemaphoreGive(lock);
 phase=esp_timer_get_time();
 while((rc=libssh2_userauth_password(ssh,username,password))==LIBSSH2_ERROR_EAGAIN&&!deadline(phase))pause_io();
 clear_private(password,sizeof(password));clear_private(username,sizeof(username));
 if(rc){err=rc;goto finish;}
 phase=esp_timer_get_time();
 while(!(channel=libssh2_channel_open_session(ssh))&&libssh2_session_last_errno(ssh)==LIBSSH2_ERROR_EAGAIN&&!deadline(phase))pause_io();
 if(!channel){err=libssh2_session_last_errno(ssh);goto finish;}
 phase=esp_timer_get_time();while((rc=libssh2_channel_request_pty(channel,"vt100"))==LIBSSH2_ERROR_EAGAIN&&!deadline(phase))pause_io();if(rc){err=rc;goto finish;}
 phase=esp_timer_get_time();while((rc=libssh2_channel_shell(channel))==LIBSSH2_ERROR_EAGAIN&&!deadline(phase))pause_io();if(rc){err=rc;goto finish;}
 xSemaphoreTake(lock,portMAX_DELAY);state=2;xSemaphoreGive(lock);
 int64_t activity=esp_timer_get_time();
 while(!stopping()){
 esp_netif_ip_info_t now={0};esp_netif_get_ip_info(eth,&now);if(!esp_netif_is_netif_up(eth)||now.ip.addr!=initial.ip.addr){err=ENETDOWN;break;}if(esp_timer_get_time()-activity>600000000LL){err=ETIMEDOUT;break;}
 xSemaphoreTake(lock,portMAX_DELAY);
 if(tx_length){ssize_t n=libssh2_channel_write(channel,(char*)tx,tx_length);if(n>0){memmove(tx,tx+n,tx_length-n);clear_private(tx+tx_length-n,n);tx_length-=n;activity=esp_timer_get_time();}else if(n<0&&n!=LIBSSH2_ERROR_EAGAIN)err=n;}
 xSemaphoreGive(lock);if(err)break;
 uint8_t buffer[256];ssize_t n=libssh2_channel_read(channel,(char*)buffer,sizeof(buffer));
 if(n>0){for(int i=0;i<n;i++)append(buffer[i]);activity=esp_timer_get_time();}
 clear_private(buffer,sizeof(buffer));
 if(n<0&&n!=LIBSSH2_ERROR_EAGAIN){err=n;break;}if(libssh2_channel_eof(channel))break;pause_io();
 }
finish:
 /* Socket shutdown bounds cleanup even if a peer stops responding. */
 if(fd>=0){shutdown(fd,SHUT_RDWR);close(fd);}
 if(channel)libssh2_channel_free(channel);
 if(ssh)libssh2_session_free(ssh);
 xSemaphoreTake(lock,portMAX_DELAY);clear_private(tx,sizeof(tx));clear_private(password,sizeof(password));clear_private(username,sizeof(username));tx_length=0;error=err;state=stop?3:err?4:5;active=false;xSemaphoreGive(lock);vTaskDelete(NULL);
}
void ssh_terminal_init(esp_netif_t *n){eth=n;lock=xSemaphoreCreateMutex();configASSERT(lock);configASSERT(libssh2_init(0)==0);}
bool ssh_terminal_active(void){xSemaphoreTake(lock,portMAX_DELAY);bool value=active;xSemaphoreGive(lock);return value;}
int ssh_terminal_connect(const uint8_t *ip,unsigned number){
 uint32_t host=((uint32_t)ip[0]<<24)|((uint32_t)ip[1]<<16)|((uint32_t)ip[2]<<8)|ip[3];esp_netif_ip_info_t info={0};esp_netif_get_ip_info(eth,&info);
 if(!number||number>65535||!info.ip.addr||!esp_netif_is_netif_up(eth)||ip[0]==0||ip[0]>=224||ip[0]==127)return 1;
 uint32_t mask=ntohl(info.netmask.addr),network=ntohl(info.ip.addr)&mask;if(host==network||host==(network|~mask))return 1;
 xSemaphoreTake(lock,portMAX_DELAY);if(active){xSemaphoreGive(lock);return 2;}
 target=htonl(host);port=number;active=true;stop=false;state=1;error=0;begin=end=0;approved=false;credentials_ready=false;fingerprint[0]=0;clear_private(username,sizeof(username));clear_private(password,sizeof(password));tx_length=0;session_id++;clear_private(rx,sizeof(rx));clear_private(tx,sizeof(tx));
 if(xTaskCreate(worker,"telnet",6144,NULL,3,NULL)!=pdPASS){active=false;state=4;error=ENOMEM;xSemaphoreGive(lock);return 3;}xSemaphoreGive(lock);return 0;
}
int ssh_terminal_send(const uint8_t *data,unsigned length){xSemaphoreTake(lock,portMAX_DELAY);if(state!=2||!active||tx_length+length>TX_SIZE){xSemaphoreGive(lock);return 1;}memcpy(tx+tx_length,data,length);tx_length+=length;xSemaphoreGive(lock);return 0;}
int ssh_terminal_approve(void){xSemaphoreTake(lock,portMAX_DELAY);if(state!=6){xSemaphoreGive(lock);return 1;}approved=true;xSemaphoreGive(lock);return 0;}
int ssh_terminal_credentials(unsigned field,const uint8_t *data,unsigned length,bool finish){
 if(field>1||length>128||memchr(data,0,length))return 1;
 xSemaphoreTake(lock,portMAX_DELAY);
 if(state!=6||!approved||credentials_ready){xSemaphoreGive(lock);return 1;}
 char *dest=field==0?username:password;unsigned cap=field==0?sizeof(username):sizeof(password);unsigned used=strlen(dest);
 if(used+length>=cap){xSemaphoreGive(lock);return 1;}memcpy(dest+used,data,length);dest[used+length]=0;
 if(finish&&field==1&&username[0])credentials_ready=true;
 xSemaphoreGive(lock);return 0;
}
void ssh_terminal_disconnect(void){if(!lock)return;xSemaphoreTake(lock,portMAX_DELAY);stop=true;clear_private(tx,sizeof(tx));tx_length=0;xSemaphoreGive(lock);}
int ssh_terminal_json(char *out,int capacity,uint32_t cursor){
 if(!out||capacity<=0)return -1;
 xSemaphoreTake(lock,portMAX_DELAY);
 bool lost=cursor<begin;
 if(cursor<begin)cursor=begin;
 if(cursor>end)cursor=end;
 uint32_t available=end-cursor;
 uint32_t limit=cursor+(available>120?120:available);
 int n=snprintf(out,capacity,"{\"session\":%lu,\"state\":%d,\"error\":%d,\"next\":%lu,\"end\":%lu,\"lost\":%s,\"fingerprint\":\"%s\",\"hex\":\"",(unsigned long)session_id,state,error,(unsigned long)limit,(unsigned long)end,lost?"true":"false",fingerprint);
 if(n<0||n>=capacity||capacity-n<3||(limit-cursor)>(unsigned)(capacity-n-3)/2){
     out[0]=0;
     xSemaphoreGive(lock);
     return -1;
 }
 const char digits[]="0123456789abcdef";
 for(uint32_t i=cursor;i<limit;i++){
     uint8_t byte=rx[i%RX_SIZE];
     out[n++]=digits[byte>>4];
     out[n++]=digits[byte&15];
 }
 out[n++]='"';
 out[n++]='}';
 out[n]=0;
 xSemaphoreGive(lock);
 return n;
}
