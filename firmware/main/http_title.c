#include <stddef.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
/* Extract a bounded title; markup may be split across TCP reads, so parse after collection. */
void http_extract_title(char *body,char *title,size_t capacity){
 char *start=NULL;
 for(char *p=body;*p;p++)if(!strncasecmp(p,"<title",6)&&(p[6]=='>'||isspace((unsigned char)p[6]))){start=strchr(p,'>');break;}
 if(!capacity)return;
 title[0]=0;
 if(!start)return;
 start++;unsigned n=0;
 while(*start&&strncasecmp(start,"</title",7)&&n<capacity-1){unsigned char c=*start++;title[n++]=isspace(c)?' ':c;}
 title[n]=0;
 /* Avoid leaving a truncated UTF-8 sequence at the title boundary. */
 if(n==capacity-1){while(n&&((unsigned char)title[n-1]&0xc0)==0x80)n--;if(n&&(unsigned char)title[n-1]>=0xc0)n--;title[n]=0;}
}
