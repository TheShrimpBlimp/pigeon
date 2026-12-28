/* SPDX-License-Identifier: GPL-3.0-only
 * Register-level mock. It models packet-ready clearing, not silicon DMA. */
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "../firmware/hal/fm1_usb.h"
static unsigned mock_regs[5][32],ep,result,acks,syncs;
static uint8_t *out;
static void write_reg(unsigned r,unsigned v);
#define fm1_usb_sie_on() 1
#define fm1_usb_sie_done() 1
#define fm1_usb_sie_data() result
#define fm1_usb_sie_wr_start write_reg
#define fm1_usb_sie_rd_start(r) (result=mock_regs[ep][r])
#define fm1_usb_ep4_rxbuf(p) (out=(p))
#define fm1_usb_ep4_txbuf(p) ((void)0)
#define fm1_usb_ep4_send(p,n) ((void)0)
#define fm1_usb_ep_enable(m) ((void)0)
#define fm1_usb_ep_txbuf(e,p) ((void)0)
#define fm1_usb_ep_rxbuf(e,p) ((void)0)
#define fm1_usb_rx_sync() (++syncs)
#define USB_SAMPLE_POOL
#define RING_PUBLISH() __asm__ volatile("" ::: "memory")
#define HALF_FRAMES 128
#define FELUCCA_OTA 0
#define FELUCCA_CDC 0
#define FELUCCA_UAC 1
#define FELUCCA_USB_SAMPLE 1
static void fm1_delay_ms(uint32_t ms){(void)ms;}
#include "../firmware/src/usb.c"
#include "../firmware/src/usb_sample_flash.h"
static void write_reg(unsigned r,unsigned v){
    if(r==S_INDEX){assert(v<5);ep=v;return;}
    assert(r<32);
    if(ep==4 && r==S_RXCSR1 && (v&16)){
        if(v&1)acks++;
        v=0;
    }
    mock_regs[ep][r]=v;
}
int main(void){
    usb.up=usb.config=1;
    ep1_config();
    assert(out==usb_sample_packet && sizeof usb_sample_packet==256);
    assert(mock_regs[4][S_TXMAXP]==255 && mock_regs[4][S_TXCSR2]==64);
    assert(mock_regs[4][S_RXCSR2]==64);
    assert(mock_regs[4][S_RXMAXP]==0xFF);
    usb_sample_reset(1);assert(usb_sample_hw_begin());
    unsigned total=0;
    for(unsigned k=0;k<60000;k++){
        unsigned n=22+(k%20==19);
        for(unsigned j=0;j<n;j++){
            uint16_t v=(total+j)*40503u+32768u;
            out[2*j]=v;out[2*j+1]=v>>8;
        }
        mock_regs[4][S_RXCOUNT1]=2*n;mock_regs[4][S_RXCSR1]=1;
        if(k%7==0)usb_sample_flash_poll();else uac_service();
        uac_service();
        for(unsigned j=0;j<n;j++)assert(usb_sample_pcm[(total+j)&2047]==(int16_t)((total+j)*40503u+32768u));
        total+=n;
        assert(usb_sample.write==total && !usb_sample.fault);
        usb_sample.read=total;
    }
    assert(total==1323000 && syncs==60000 && acks==60000);
    assert(mock_regs[4][S_RXCSR2]==64);
    for(unsigned path=0;path<2;path++){
        assert(usb_sample_hw_begin());
        mock_regs[4][S_RXCOUNT1]=48;
        mock_regs[4][S_RXCSR1]=1;
        if(path)usb_sample_flash_poll();else uac_service();
        assert(usb_sample.fault==2 && !usb_sample.write);
    }
    /* The alternate setting and suspend gates must still hold. */
    usb_sample_reset(0);assert(!usb_sample_hw_begin());
    unsigned prior=syncs;
    mock_regs[4][S_RXCOUNT1]=44;mock_regs[4][S_RXCSR1]=1;
    uac_service();assert(syncs==prior);
    usb_sample_reset(1);usb.suspended=1;uac_service();assert(syncs==prior);
    usb.suspended=0;ep1_config();
    assert(mock_regs[4][S_RXMAXP]==255 && !usb_sample.alt);
    puts("EP4 oversized rejection, alternate setting, suspend and reconfigure PASS");
    puts("EP4 variable packets, both service paths, no second consume on empty poll PASS");
}
