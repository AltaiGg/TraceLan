#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "http_title.h"
int main(void){
 char out[128];char simple[]="<html><title>Switch admin</title></html>";
 http_extract_title(simple,out,sizeof(out));assert(!strcmp(out,"Switch admin"));
 char upper[]="<TITLE class='a'>Router\n login</TITLE>";
 http_extract_title(upper,out,sizeof(out));assert(!strcmp(out,"Router  login"));
 char unicode[]="<title>网络设备管理</title>";
 http_extract_title(unicode,out,sizeof(out));assert(!strcmp(out,"网络设备管理"));
 char missing[]="<html>no title</html>";
 http_extract_title(missing,out,sizeof(out));assert(out[0]==0);
 char false_tag[]="<titleish>not a title</titleish>";
 http_extract_title(false_tag,out,sizeof(out));assert(out[0]==0);
 char broken[]="<title attr='missing close'";
 http_extract_title(broken,out,sizeof(out));assert(out[0]==0);
 char long_text[]="<title>网络设备</title>";char small[8];
 http_extract_title(long_text,small,sizeof(small));assert(strlen(small)<=7);assert(!strcmp(small,"网络"));
 puts("PASS: title extraction, case, attributes, whitespace, UTF-8 boundary, absent/malformed tags");
}
