#include "probe_json.h"
#include "probe_frame.h"
#include <string.h>
static int utf8(const unsigned char *p,size_t n){
 for(size_t i=0;i<n;){unsigned c=p[i++],need=0,value=0,minimum=0;if(c<128){if(!c)return 0;continue;}
 if(c>=0xc2&&c<=0xdf){need=1;value=c&31;minimum=128;}else if(c>=0xe0&&c<=0xef){need=2;value=c&15;minimum=2048;}else if(c>=0xf0&&c<=0xf4){need=3;value=c&7;minimum=65536;}else return 0;
 if(i+need>n)return 0;
 while(need--){c=p[i++];if((c&0xc0)!=0x80)return 0;value=(value<<6)|(c&63);}
 if(value<minimum||value>0x10ffff||(value>=0xd800&&value<=0xdfff))return 0;
 }return 1;
}
static int validate(const cJSON *node,unsigned depth,unsigned *budget){
 if(depth>32||!*budget)return 0;
 (*budget)--;
 for(const cJSON *child=node->child;child;child=child->next){
 if(cJSON_IsObject(node)){if(!child->string)return 0;for(const cJSON *previous=node->child;previous!=child;previous=previous->next)if(!strcmp(previous->string,child->string))return 0;}
 if(!validate(child,depth+1,budget))return 0;
 }return 1;
}
static int nesting(const unsigned char *data,size_t length){
 unsigned depth=0;int quoted=0;
 for(size_t i=0;i<length;i++){
 unsigned c=data[i];if(quoted){if(c=='\\'){if(i+5<length&&data[i+1]=='u'&&!memcmp(data+i+2,"0000",4))return 0;if(++i>=length)return 0;}else if(c=='"')quoted=0;}
 else if(c=='"')quoted=1;
 else if(c=='{'||c=='['){if(++depth>32)return 0;}
 else if(c=='}'||c==']'){if(!depth)return 0;depth--;}
 }return !depth&&!quoted;
}
cJSON *probe_json_object(const unsigned char *data,size_t length){
 if(!data||!length||length>PROBE_PAYLOAD_MAX||!utf8(data,length)||!nesting(data,length))return NULL;
 const char *end=NULL;cJSON *root=cJSON_ParseWithLengthOpts((const char*)data,length,&end,0);
 if(!root)return NULL;
 while(end<(const char*)data+length&&(*end==' '||*end=='\t'||*end=='\r'||*end=='\n'))end++;
 unsigned budget=1024;
 if(end!=(const char*)data+length||!cJSON_IsObject(root)||!validate(root,0,&budget)){cJSON_Delete(root);return NULL;}
 return root;
}
