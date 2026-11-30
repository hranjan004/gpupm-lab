/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdio.h>
#include "pm_model.h"
int main(void)
{
 struct pm_model m;
 unsigned op, addr, value, i;
 int err;
 pm_init(&m);
 while(scanf("%u %x %x", &op, &addr, &value)==3) {
  err=0;
  if(op==0) err=pm_write(&m,addr,value);
  else if(op==1) pm_tick(&m);
  printf("%x %x %x %x",op,addr,value,err);
  for(i=0;i<PM_REG_BYTES;i+=4) printf(" %x",pm_read(&m,i));
  printf(" %x\n",pm_irq_pending(&m)!=0);
 }
 return 0;
}
