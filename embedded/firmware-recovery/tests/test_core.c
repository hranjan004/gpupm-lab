#include "recovery.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef struct {unsigned begin,write,end,select,abort;int fail;uint8_t bytes[1024];size_t len;} fake;
static int begin(void*x,size_t n,const uint8_t*h){fake*f=x;(void)n;(void)h;f->begin++;f->len=0;return f->fail==1;}
static int write_(void*x,const uint8_t*d,size_t n){fake*f=x;f->write++;memcpy(f->bytes+f->len,d,n);f->len+=n;return f->fail==2;}
static int end(void*x){fake*f=x;f->end++;return f->fail==3;}
static int select_(void*x){fake*f=x;f->select++;return f->fail==4;}
static void abort_(void*x){((fake*)x)->abort++;}
static const rec_backend io={begin,write_,end,select_,abort_};
static unsigned checks;
static uint32_t seed=0x121c3;
static uint32_t random32(void){seed=seed*1664525u+1013904223u;return seed;}
#define CHECK(c) do {assert(c);checks++;} while(0)
int main(void){
 rec_health h;rec_health_init(&h,100,true);CHECK(rec_evaluate(&h,100)==REC_WAIT);
 for(unsigned i=0;i<3;i++)rec_beat(&h,i,15100);
 CHECK(rec_evaluate(&h,15100)==REC_CONFIRM); /* No weather/sensor values gate health. */
 CHECK(rec_evaluate(&h,25101)==REC_FAIL);
 rec_health_init(&h,0,false);CHECK(rec_evaluate(&h,0)==REC_FAIL);
 rec_health_init(&h,0,true);CHECK(rec_evaluate(&h,25000)==REC_FAIL);
 for(unsigned missing=0;missing<3;missing++){rec_health_init(&h,0,true);for(unsigned i=0;i<3;i++)if(i!=missing)rec_beat(&h,i,25000);CHECK(rec_evaluate(&h,25000)==REC_FAIL);}
 float t=999,r=999;CHECK(rec_weather_parse("+18°C,72%\n",&t,&r)&&t==18&&r==72);
 const char*bad[]={"", "18°F,72%","nan°C,72%","18°C,101%","18°C,nan%","-101°C,20%","18°C,20%evil","Service unavailable", "18°C,20"};
 for(unsigned i=0;i<sizeof(bad)/sizeof(*bad);i++)CHECK(!rec_weather_parse(bad[i],&t,&r));
 uint8_t crc_data[]={0xbe,0xef};CHECK(rec_crc8(crc_data,2)==0x92);
 uint8_t data[256];memset(data,0xa5,sizeof(data));uint8_t hash[32]={0};rec_update u;fake f={0};
 rec_update_init(&u,io,&f);CHECK(rec_begin(&u,512,1024,hash,0,false)!=0);CHECK(f.begin==0);
 CHECK(rec_begin(&u,0,1024,hash,0,true)!=0);CHECK(rec_begin(&u,1025,1024,hash,0,true)!=0);
 CHECK(!rec_begin(&u,512,1024,hash,0,true));CHECK(rec_begin(&u,512,1024,hash,0,true)!=0);
 CHECK(!rec_write(&u,0,data,256,1));CHECK(!rec_write(&u,256,data,256,2));CHECK(!rec_finish(&u));CHECK(f.select==1&&u.selected);CHECK(rec_begin(&u,512,1024,hash,3,true)!=0);
 /* Every possible chunk boundary: interruption cannot select the candidate. */
 for(size_t cut=0;cut<4;cut++){
  f=(fake){0};rec_update_init(&u,io,&f);CHECK(!rec_begin(&u,1024,1024,hash,0,true));
  for(size_t i=0;i<cut;i++)CHECK(!rec_write(&u,i*256,data,256,i+1));
  CHECK(rec_expire(&u,15004));CHECK(!u.active&&f.select==0&&f.abort==1);
 }
 for(int fail=1;fail<=4;fail++){
  f=(fake){.fail=fail};rec_update_init(&u,io,&f);int a=rec_begin(&u,256,1024,hash,0,true);
  if(!a){int b=rec_write(&u,0,data,256,1);if(!b)CHECK(rec_finish(&u)!=0);}
  CHECK(!u.active&&!u.selected);if(fail<4)CHECK(f.select==0);
 }
 /* Duplicate/out-of-order, oversize, zero-length, late chunks fail closed. */
 for(unsigned kind=0;kind<5;kind++){
  f=(fake){0};rec_update_init(&u,io,&f);CHECK(!rec_begin(&u,128,1024,hash,0,true));
  CHECK(rec_write(&u,kind==0?1:0,data,kind==1?256:kind==2?0:128,kind==3?15000:kind==4?UINT64_MAX:1)!=0);
  CHECK(!u.active&&f.select==0);
 }
 f=(fake){0};rec_update_init(&u,io,&f);CHECK(!rec_begin(&u,256,1024,hash,0,true));CHECK(rec_finish(&u)!=0&&f.select==0);
 /* Deterministic hostile input coverage through the actual firmware policy. */
 for(unsigned trial=0;trial<500;trial++){
  f=(fake){0};rec_update_init(&u,io,&f);size_t size=1+random32()%1024;
  CHECK(!rec_begin(&u,size,1024,hash,0,true));
  uint64_t clock=0;bool broken=false;
  while(u.received<size && u.active){
   size_t n=1+random32()%256;if(n>size-u.received)n=size-u.received;
   bool bad=(random32()%17)==0;size_t offset=u.received+(bad?1:0);
   int result=rec_write(&u,offset,data,n,++clock);
   if(bad){CHECK(result!=0);broken=true;}else CHECK(result==0);
  }
  if(broken){CHECK(!u.active&&f.select==0);}else{CHECK(!rec_finish(&u));CHECK(f.len==size&&f.select==1);for(size_t i=0;i<size;i++)CHECK(f.bytes[i]==0xa5);}
 }
 for(unsigned trial=0;trial<2000;trial++){
  char body[81];size_t n=random32()%80;for(size_t i=0;i<n;i++)body[i]=(char)(1+random32()%126);body[n]=0;
  if(rec_weather_parse(body,&t,&r)){CHECK(t>=-100&&t<=70&&r>=0&&r<=100);}
 }
 printf("PASS %u native C assertions; health, outage independence, parsing, transfer failures\n",checks);
}
