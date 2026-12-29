#include "mtu_send.h"
#include "esp_netif_net_stack.h"
#include "lwip/raw.h"
#include "lwip/tcpip.h"
#include "lwip/pbuf.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include <string.h>
struct send_context {esp_netif_t *eth;const uint8_t *packet;size_t length;SemaphoreHandle_t done;err_t result;};
static void send_on_tcpip(void *arg){
 struct send_context *context=arg;struct netif *netif=esp_netif_get_netif_impl(context->eth);
 struct raw_pcb *pcb=NULL;struct pbuf *buffer=NULL;context->result=ERR_IF;
 if(!netif||!netif_is_up(netif)||context->length>netif->mtu)goto finish;
 pcb=raw_new_ip_type(IPADDR_TYPE_V4,IP_PROTO_ICMP);if(!pcb){context->result=ERR_MEM;goto finish;}
 ip_addr_t local,destination;IP_SET_TYPE_VAL(local,IPADDR_TYPE_V4);IP_SET_TYPE_VAL(destination,IPADDR_TYPE_V4);
 memcpy(&ip_2_ip4(&local)->addr,context->packet+12,4);memcpy(&ip_2_ip4(&destination)->addr,context->packet+16,4);
 if(ip_2_ip4(&local)->addr!=netif_ip4_addr(netif)->addr)goto finish;
 raw_bind_netif(pcb,netif);context->result=raw_bind(pcb,&local);if(context->result!=ERR_OK)goto finish;
 raw_set_flags(pcb,RAW_FLAGS_HDRINCL);
 buffer=pbuf_alloc(PBUF_RAW,context->length,PBUF_RAM);if(!buffer){context->result=ERR_MEM;goto finish;}
 context->result=pbuf_take(buffer,context->packet,context->length);if(context->result==ERR_OK)context->result=raw_sendto(pcb,buffer,&destination);
finish:
 if(buffer)pbuf_free(buffer);
 if(pcb)raw_remove(pcb);
 xSemaphoreGive(context->done);
}
int mtu_send_packet(esp_netif_t *eth,const uint8_t *packet,size_t length){
 if(!eth||!packet||length<36||length>1500||packet[0]!=0x45||packet[9]!=IP_PROTO_ICMP||packet[6]!=0x40||packet[7]!=0)return ERR_ARG;
 struct send_context context={.eth=eth,.packet=packet,.length=length,.result=ERR_IF,.done=xSemaphoreCreateBinary()};
 if(!context.done)return ERR_MEM;
 err_t rc=tcpip_callback(send_on_tcpip,&context);if(rc==ERR_OK){xSemaphoreTake(context.done,portMAX_DELAY);rc=context.result;}
 vSemaphoreDelete(context.done);return rc;
}
