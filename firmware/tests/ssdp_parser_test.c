#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "ssdp_parser.h"
int main(void){
 const char reply[]="HTTP/1.1 200 OK\r\nLOCATION: http://192.168.1.2/device.xml\r\nUSN: uuid:router-1::upnp:rootdevice\r\nSt: upnp:rootdevice\r\nSERVER: Test/1.0 UPnP/1.1 Router/2.0\r\n\r\n";
 struct ssdp_record row;assert(ssdp_parse(reply,sizeof(reply)-1,&row)==0);assert(!strcmp(row.location,"http://192.168.1.2/device.xml"));assert(!strcmp(row.service,"upnp:rootdevice"));assert(!row.truncated);
 for(unsigned n=0;n<sizeof(reply)-1;n++)assert(ssdp_parse(reply,n,&row)<0);
 char bad[sizeof(reply)];memcpy(bad,reply,sizeof(reply));bad[10]='4';assert(ssdp_parse(bad,sizeof(bad)-1,&row)<0);memcpy(bad,reply,sizeof(reply));bad[30]=0;assert(ssdp_parse(bad,sizeof(bad)-1,&row)<0);
 const char unsafe[]="HTTP/1.1 200 OK\r\nLOCATION: file:///etc/test\r\nUSN: uuid:a\r\nST: upnp:rootdevice\r\n\r\n";assert(ssdp_parse(unsafe,sizeof(unsafe)-1,&row)<0);
 const char missing[]="HTTP/1.1 200 OK\r\nLOCATION: http://x/y\r\nUSN: uuid:a\r\n\r\n";assert(ssdp_parse(missing,sizeof(missing)-1,&row)<0);
 char long_url[400];memset(long_url,'a',sizeof(long_url));memcpy(long_url,"http://",7);long_url[399]=0;
 char large[700];int n=snprintf(large,sizeof(large),"HTTP/1.1 200 OK\r\nLOCATION: %s\r\nUSN: uuid:a\r\nST: upnp:rootdevice\r\n\r\n",long_url);
 assert(ssdp_parse(large,n,&row)==0&&row.truncated&&strlen(row.location)==144);
 puts("PASS: SSDP header cases, response status, required fields, URL scheme, embedded NUL, all truncations, bounded long headers");
}
