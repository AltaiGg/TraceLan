#include "mtu_search.h"
void mtu_search_init(struct mtu_search *s){*s=(struct mtu_search){.failed=1501,.current=68};}
void mtu_search_result(struct mtu_search *s,unsigned verdict){
 if(s->done)return;
 if(verdict==0){if(s->retries++==0)return;s->done=s->inconclusive=true;return;}
 s->retries=0;
 if(verdict!=1&&verdict!=2){s->done=s->inconclusive=true;return;}
 if(verdict==1){
 if(s->current>=s->failed){s->done=s->inconsistent=true;return;}
 s->passed=s->current;
 if(s->passed==1500){s->done=s->capped=true;return;}
 if(s->failed==1501){s->current=1500;return;}
 }else{
 if(s->current<=s->passed){s->done=s->inconsistent=true;return;}
 s->failed=s->current;
 if(!s->passed){s->done=s->inconclusive=true;return;}
 }
 if(s->failed-s->passed<=1){s->done=true;return;}
 s->current=s->passed+(s->failed-s->passed)/2;
}
