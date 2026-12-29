#include "ssdp_parser.h"
#include <string.h>
#include <strings.h>
static void copy_value(char *out,size_t capacity,const char *value,size_t length,bool *truncated){
 while(length&&(value[length-1]==' '||value[length-1]=='\t'))length--;
 while(length&&(*value==' '||*value=='\t')){value++;length--;}
 if(length>=capacity){length=capacity-1;*truncated=true;}
 for(size_t i=0;i<length;i++){out[i]=value[i]=='\t'?' ':value[i];}
 out[length]=0;
}
int ssdp_parse(const char *packet,size_t length,struct ssdp_record *record){
 memset(record,0,sizeof(*record));if(length<16||memchr(packet,0,length))return -1;
 size_t pos=0,line_end=0;while(line_end<length&&packet[line_end]!='\n')line_end++;
 if(line_end==length)return -1;
 size_t first=line_end;if(first&&packet[first-1]=='\r')first--;
 if(first<12||(memcmp(packet,"HTTP/1.1 200",12)&&memcmp(packet,"HTTP/1.0 200",12))||(first>12&&packet[12]!=' '))return -1;
 pos=line_end+1;bool finished=false;
 while(pos<length){
 line_end=pos;while(line_end<length&&packet[line_end]!='\n')line_end++;if(line_end==length)return -1;
 size_t end=line_end;if(end>pos&&packet[end-1]=='\r')end--;if(end==pos){finished=true;break;}
 for(size_t i=pos;i<end;i++)if((unsigned char)packet[i]<32&&packet[i]!='\t')return -1;
 const char *colon=memchr(packet+pos,':',end-pos);if(!colon)return -1;
 size_t key=colon-(packet+pos),value_length=packet+end-colon-1;const char *value=colon+1;
 if(key==6&&!strncasecmp(packet+pos,"server",6))copy_value(record->server,sizeof(record->server),value,value_length,&record->truncated);
 else if(key==8&&!strncasecmp(packet+pos,"location",8))copy_value(record->location,sizeof(record->location),value,value_length,&record->truncated);
 else if(key==3&&!strncasecmp(packet+pos,"usn",3))copy_value(record->usn,sizeof(record->usn),value,value_length,&record->truncated);
 else if(key==2&&!strncasecmp(packet+pos,"st",2))copy_value(record->service,sizeof(record->service),value,value_length,&record->truncated);
 pos=line_end+1;
 }
 if(!finished||!record->usn[0]||!record->service[0]||!record->location[0])return -1;
 if(strncmp(record->location,"http://",7)&&strncmp(record->location,"https://",8))return -1;
 return 0;
}
