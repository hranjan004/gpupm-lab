#include "recovery.h"
#include <string.h>
#include <stdlib.h>
#include <math.h>
void rec_health_init(rec_health *h, uint64_t now, bool selftest) { memset(h,0,sizeof(*h)); h->start=now; h->selftest=selftest; }
void rec_beat(rec_health *h, unsigned task, uint64_t now) { if(task<REC_TASKS) {h->last[task]=now; h->seen|=1u<<task;} }
rec_decision rec_evaluate(const rec_health *h, uint64_t now) {
 if(!h->selftest || now<h->start) return REC_FAIL;
 for(unsigned i=0;i<REC_TASKS;i++) if((h->seen&(1u<<i)) && (now<h->last[i] || now-h->last[i]>REC_STALE_MS)) return REC_FAIL;
 if(h->seen==((1u<<REC_TASKS)-1) && now-h->start>=REC_CONFIRM_MS) return REC_CONFIRM;
 return now-h->start>=REC_DEADLINE_MS ? REC_FAIL : REC_WAIT;
}
void rec_update_init(rec_update *u, rec_backend io, void *ctx) { memset(u,0,sizeof(*u));u->io=io;u->ctx=ctx; }
void rec_abort(rec_update *u) { if(u->active) u->io.abort(u->ctx); u->active=false; }
int rec_begin(rec_update *u,size_t size,size_t capacity,const uint8_t sha[32],uint64_t now,bool ready) {
 if(u->active || u->selected || !ready || !sha || !size || size>capacity) return -1;
 if(u->io.begin(u->ctx,size,sha)) return -2;
 u->size=size;u->received=0;u->last=now;u->active=true;return 0;
}
int rec_write(rec_update *u,size_t offset,const uint8_t *data,size_t n,uint64_t now) {
 if(!u->active) return -1;
 if(now<u->last || now-u->last>=REC_TRANSFER_TIMEOUT_MS || !data || !n || n>REC_CHUNK || offset!=u->received || n>u->size-u->received) {rec_abort(u);return -2;}
 if(u->io.write(u->ctx,data,n)) {rec_abort(u);return -3;}
 u->received+=n;u->last=now;return 0;
}
int rec_finish(rec_update *u) {
 if(!u->active) return -1;
 if(u->received!=u->size) {rec_abort(u);return -2;}
 u->active=false;
 if(u->io.finish(u->ctx)) return -3;
 if(u->io.select(u->ctx)) return -4;
 u->selected=true;return 0;
}
bool rec_expire(rec_update *u,uint64_t now) {if(u->active && (now<u->last || now-u->last>=REC_TRANSFER_TIMEOUT_MS)) {rec_abort(u);return true;}return false;}
bool rec_weather_parse(const char *s,float *t,float *h) {
 if(!s||!t||!h||strlen(s)>80)return false;
 char *p;float a=strtof(s,&p);if(p==s||!isfinite(a)||a < -100 || a > 70)return false;
 if(strncmp(p,"°C,",4))return false;
 p+=4;
 char *end;float b=strtof(p,&end);if(end==p||!isfinite(b)||b<0||b>100||*end!='%')return false;
 end++;while(*end=='\r'||*end=='\n')end++;if(*end)return false;
 *t=a;*h=b;return true;
}
uint8_t rec_crc8(const uint8_t *data,size_t n) {uint8_t crc=255;for(size_t i=0;i<n;i++){crc^=data[i];for(int b=0;b<8;b++)crc=(crc&128)?(uint8_t)((crc<<1)^0x31):(uint8_t)(crc<<1);}return crc;}
