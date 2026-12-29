#include "traffic_stats.h"
#include "lwip/netif.h"
#include <assert.h>
#include <stdbool.h>
#include <stdlib.h>
#include <pthread.h>
#include <stdio.h>
void lldp_monitor_frame(const uint8_t *frame,size_t length){(void)frame;(void)length;}
bool dhcp_probe_running(void){return false;}
void dhcp_probe_receive(const uint8_t *frame,size_t length){(void)frame;(void)length;}
static int input(struct pbuf *p,struct netif *n){(void)n;int rc=p->tot_len==7?-1:0;free(p);return rc;}
static int output(struct netif *n,struct pbuf *p){(void)n;return p->tot_len==7?-1:0;}
static struct netif interface={.input=input,.linkoutput=output};
static void *exchange(void *arg){
 (void)arg;
 for(unsigned i=0;i<1000;i++){
  struct pbuf *p=malloc(sizeof(*p));p->tot_len=100;
  assert(interface.input(p,&interface)==0);
  struct pbuf tx={.tot_len=200};assert(interface.linkoutput(&interface,&tx)==0);
 }
 return NULL;
}
int main(void){
 esp_netif_t eth={.impl=&interface};traffic_stats_init(&eth);traffic_stats_init(&eth);
 // Repeated installation must retain the original callbacks, not recurse.
 pthread_t a,b;assert(!pthread_create(&a,NULL,exchange,NULL));assert(!pthread_create(&b,NULL,exchange,NULL));
 assert(!pthread_join(a,NULL));assert(!pthread_join(b,NULL));
 struct pbuf *p=malloc(sizeof(*p));p->tot_len=7;assert(interface.input(p,&interface)==-1);
 struct pbuf tx={.tot_len=7};assert(interface.linkoutput(&interface,&tx)==-1);
 struct traffic_snapshot s;traffic_stats_read(&s);
 assert(s.rx_packets==2001&&s.rx_bytes==200007&&s.rx_errors==1);
 assert(s.tx_packets==2000&&s.tx_bytes==400000&&s.tx_errors==1);
 puts("PASS: real traffic wrappers delegate errors, capture length before RX free, count concurrent RX/TX exactly; host adapters only");
}
