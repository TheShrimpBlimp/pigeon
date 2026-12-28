/* SPDX-License-Identifier: GPL-3.0-only */
/* PIGEON's own USB descriptors: audio out, sampling in and MIDI, MIDI last (macOS 13-15), and the port name
 * updaters look for. The layout follows Felucca 78ad72c by David Hilowitz. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define USB_SAMPLE_POOL
#define RING_PUBLISH() __asm__ volatile("" ::: "memory")
#define HALF_FRAMES 128
#define FELUCCA_OTA 0
#define FELUCCA_CDC 0
#define FELUCCA_UAC 1
#define FELUCCA_USB_SAMPLE 1
#define FELUCCA_SAMPLER_ONLY 1
static void fm1_delay_ms(uint32_t ms){(void)ms;}
#include "../firmware/src/usb.c"
static int bad;
static void check(const char *what,int ok){printf("%-72s %s\n",what,ok?"ok":"FAIL");bad+=!ok;}
int main(void){
 const uint8_t *c,*d;uint16_t n,l;uint8_t coll[8]={0},ncoll=0,sub[8]={0},ep_if[2][8];int cur=-1,order=1,next=0,alts[8]={0};
 memset(ep_if,255,sizeof ep_if);
 get_desc(0x0200,&c,&n);uint32_t at=0;
 while(at<n && c[at]>=2 && at+c[at]<=n){d=c+at;
  if(d[1]==4){if(d[2]!=cur){order&=d[2]==next && d[3]==0;next++;cur=d[2];}alts[cur]++;sub[cur]=d[6];}
  if(d[1]==5)ep_if[d[2]>>7][d[2]&7]=(uint8_t)cur;
  if(d[1]==0x24 && d[2]==1 && cur==0){ncoll=d[7];memcpy(coll,d+8,ncoll);}
  at+=c[at];}
 check("lengths add up and interfaces are numbered in order",at==n && (c[2]|c[3]<<8)==n && order && next==4 && c[4]==4);
 check("control, audio out, sampling in, MIDI: MIDI is last",sub[0]==1 && sub[1]==2 && sub[2]==2 && sub[3]==3);
 check("the audio collection lists the interfaces in the same order",ncoll==3 && coll[0]==1 && coll[1]==2 && coll[2]==3);
 check("both audio interfaces have an idle and a streaming setting",alts[1]==2 && alts[2]==2 && alts[3]==1);
 check("endpoints sit on their interfaces",ep_if[1][4]==1 && ep_if[0][4]==2 && ep_if[0][1]==3 && ep_if[1][1]==3);
 check("interface requests reach the matching stream",UAC_AS_IF==1 && USB_SAMPLE_AS_IF==2);
 get_desc(0x0100,&d,&l);
 check("bcdDevice changed, so hosts drop the old cached layout",d[12]==0xE0 && d[13]==3);
 get_desc(0x0302,&d,&l);char name[32];uint32_t k=0;for(uint32_t i=2;i<l;i+=2)name[k++]=(char)d[i];name[k]=0;
 check("the port is called PIGEON FM-1",l==d[0] && !strcmp(name,"PIGEON FM-1"));
 puts(bad?"PIGEON USB DESCRIPTORS FAILED":"PIGEON USB DESCRIPTORS PASSED");return bad!=0;
}
