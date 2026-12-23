#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "crab.h"
static uint8_t F[8192]; static long fuse=-1, erases;
static int rd(uint32_t o,void*b,size_t n){memcpy(b,F+o,n);return 0;}
static int wr(uint32_t o,const void*b,size_t n){for(size_t i=0;i<n;i++){if(fuse==0)return -1;if(fuse>0)fuse--;F[o+i]&=((const uint8_t*)b)[i];}return 0;}
static int er(uint32_t o){for(int i=0;i<4096;i++){if(fuse==0)return -1;if(fuse>0)fuse--;F[o+i]=0xFF;}erases++;return 0;}
int main(void){struct crab_flash f={rd,wr,er};struct crab_save s={0},t;int sl,s2;
 for(int i=0;i<8192;i++)F[i]=rand(); assert(!crab_load(&f,&s,&sl)&&sl==-1&&s.xp==0);
 for(int i=1;i<=1000;i++){s.xp=i;assert(crab_store(&f,&s,&sl));assert(crab_load(&f,&t,&s2)&&t.xp==(uint32_t)i&&s2==sl);}
 printf("1000 saves ok, %ld erases\n",erases);
 int lost=0;for(int k=0;k<4000;k++){crab_load(&f,&s,&sl);uint32_t old=s.xp;s.xp=old+1;fuse=rand()%(k%3?256:4352);bool ok=crab_store(&f,&s,&sl);fuse=-1;assert(crab_load(&f,&t,&s2));assert(t.xp==old||t.xp==old+1);if(!ok)lost++;}
 printf("4000 power cuts, %d mid-save, never lost earlier progress\n",lost);
 memset(&s,0,sizeof s);int64_t d=20000LL*86400+100;
 assert(crab_level(0)==1&&crab_level(59)==1&&crab_level(60)==2&&crab_level(24299)==9&&crab_level(24300)==10&&crab_level(~0u)==99);
 assert(!crab_task_done(&s,5,d)&&s.xp==10&&crab_today(&s,d)==1&&crab_streak(&s,d)==1);
 assert(crab_task_done(&s,99999,d)&&s.xp==80&&crab_today(&s,d)==2);
 crab_task_done(&s,60,d+86400);assert(s.streak==2&&crab_today(&s,d+86400)==1);
 assert(crab_streak(&s,d+4*86400)==2&&crab_today(&s,d+2*86400)==0&&crab_streak(&s,d+5*86400)==0);struct crab_save k=s;crab_task_done(&k,60,d+4*86400);assert(k.streak==3);
 crab_task_done(&s,60,d+6*86400);assert(s.streak==1&&s.best==2);crab_task_done(&s,60,-1);assert(s.today==1&&s.tasks==5);
 assert(crab_best_outfit(1)==O_NONE&&crab_best_outfit(5)==O_COWBOY&&crab_best_outfit(50)==O_CROWN);puts("levels, streaks, outfits ok");
 memset(&s,0,sizeof s);int u,o;int64_t n=20000LL*86400+9*3600; /* 9 AM, 40 h to the weekly reset */
 assert(crab_fuel_min(&s,10)==-1&&!crab_budget(&s,20,40*3600,n,&u,&o));
 for(int i=0;i<3600;i++)crab_second(&s,10+i/360,10+(i+1)/360,20,true,n+i);
 assert(s.work_pct==10&&crab_fuel_min(&s,20)==480&&crab_fuel_min(&s,95)==30&&s.xp==30);
 assert(crab_budget(&s,29,40*3600,n,&u,&o)&&u==9&&o==26);  /* three calendar days share 80 */
 crab_second(&s,20,0,29,false,n);assert(s.xp==30);crab_second(&s,0,90,29,false,n);assert(s.work_pct==10);
 crab_second(&s,5,5,1,false,n);assert(s.bud_w0==1);assert(!crab_budget(&s,-1,40*3600,n,&u,&o)&&!crab_budget(&s,5,-1,n,&u,&o));
 for(int i=0;i<200000;i++)crab_second(&s,5,i%60?5:6,1,true,n);assert(s.work_s<=14400&&crab_fuel_min(&s,6)>=90&&crab_fuel_min(&s,6)<=95);
 puts("fuel, daily budget ok");}
