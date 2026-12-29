#include "mtu_search.h"
#include <assert.h>
#include <stdio.h>
int main(void){struct mtu_search s;
 for(unsigned mtu=68;mtu<=1500;mtu++){
 mtu_search_init(&s);unsigned probes=0;
 while(!s.done){assert(s.current>=68&&s.current<=1500);mtu_search_result(&s,s.current<=mtu?1:2);assert(++probes<=14);}
 assert(s.passed==mtu&&!s.inconclusive&&!s.inconsistent);assert(s.capped==(mtu==1500));if(mtu<1500)assert(s.failed==mtu+1);
 }
 mtu_search_init(&s);mtu_search_result(&s,0);assert(!s.done&&s.current==68&&s.passed==0);mtu_search_result(&s,0);assert(s.done&&s.inconclusive&&s.failed==1501);
 mtu_search_init(&s);mtu_search_result(&s,1);mtu_search_result(&s,0);mtu_search_result(&s,0);assert(s.done&&s.inconclusive&&s.passed==68&&s.failed==1501);
 mtu_search_init(&s);mtu_search_result(&s,2);assert(s.done&&s.inconclusive&&s.passed==0&&s.failed==68);
 mtu_search_init(&s);mtu_search_result(&s,3);assert(s.done&&s.inconclusive&&s.passed==0);
 puts("PASS: every monotonic MTU 68..1500 converges in bounded probes, 1500 is lower-bound cap, timeout retries never shrink bounds, baseline/error inconclusive");}
