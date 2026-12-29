#include "probe_replay.h"
#include <assert.h>
#include <stdio.h>
int main(void){struct probe_replay state={0};uint8_t a[]={0xa5,6,255,2,0,'{','}'};
 assert(probe_replay_check(&state,a,sizeof(a))==0);assert(!probe_replay_commit(&state,a,sizeof(a)));assert(probe_replay_check(&state,a,sizeof(a))==1);
 a[1]=5;assert(probe_replay_check(&state,a,sizeof(a))==-1);a[1]=6;a[5]='[';assert(probe_replay_check(&state,a,sizeof(a))==-1);a[5]='{';
 a[2]=42;assert(probe_replay_check(&state,a,sizeof(a))==-1);a[2]=0;assert(probe_replay_check(&state,a,sizeof(a))==0);assert(!probe_replay_commit(&state,a,sizeof(a)));assert(probe_replay_check(&state,a,sizeof(a))==1);
 uint8_t payload[4096]={0},wire[4101];for(unsigned i=0;i<=4096;i++){int n=probe_frame_encode(6,(uint8_t)(i+1),0,false,payload,i,wire,sizeof(wire));assert(n>0);assert(!probe_replay_commit(&state,wire,n));assert(probe_replay_check(&state,wire,n)==1);assert(probe_replay_check(&state,wire,n-1)==-1);}
 probe_replay_reset(&state);assert(!state.valid&&!state.length);for(unsigned i=0;i<sizeof(state.data);i++)assert(!state.data[i]);assert(probe_replay_check(&state,a,sizeof(a))==0);
 puts("PASS: production replay guard: duplicate/collision, sequence wrap, all payload sizes, truncation and session-secret erasure");}
