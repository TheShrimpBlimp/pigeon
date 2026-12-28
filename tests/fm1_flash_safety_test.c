/* SPDX-License-Identifier: GPL-3.0-only */
#include <stdint.h>
#include <assert.h>
#include <setjmp.h>
#include <stdio.h>
#define FELUCCA_KO_STORAGE 1
#include "../firmware/hal/fm1_flash_id.h"
#include "../firmware/hal/fm1_flash_policy.h"
static uint32_t icfg, core, cpu1, barriers;
#define FM1_FLASH_ICFG_READ() icfg
#define FM1_FLASH_ICFG_WRITE(v) (icfg=(v))
#define FM1_FLASH_CORE() core
#define FM1_FLASH_C1_CON cpu1
#define FM1_FLASH_SYNC() (barriers++)
#include "../firmware/hal/fm1_flash_access.h"
static uint32_t ticks, start, duration, polls, program_polls, stuck;
static jmp_buf reset;
static uint32_t clock_read(void) { ticks+=24u*1000u;return ticks; }
static uint32_t fl_rdsr(uint32_t cmd)
{
    assert(cmd==5);polls++;
    return stuck || (uint32_t)(ticks-start)/24u < duration;
}
#define RAMINL static inline
#define T4_CNT clock_read()
#define FL_PROGRAM_POLL() (program_polls++)
#define FL_RESET_BUSY() longjmp(reset,1)
#include "../firmware/hal/fm1_flash_wait.h"
static void operation(uint32_t us,int program,uint32_t origin)
{
    uint32_t took=0,late=program?fl_late_program:fl_late_erase;
    ticks=start=origin;duration=us;polls=program_polls=stuck=0;
    uint32_t normal=program?10000u:500000u,extended=program?50000u:2000000u;
    assert(fl_wait_issued(start,normal,extended,&took,program)==0);
    assert((uint32_t)(ticks-start)/24u>=duration); /* no return over BUSY */
    assert(took>=duration && polls && program_polls==(program?polls:0));
    assert((program?fl_late_program:fl_late_erase)==late+(took>normal));
}
int main(void)
{
    assert(fm1_flash_known(0x856014)&&fm1_flash_known(0xB36014));
    assert(!fm1_flash_known(0)&&!fm1_flash_known(0xFFFFFF)&&!fm1_flash_known(0xB36015));
    for(uint32_t id=0;id<0x1000000u;id+=8191u)
        assert(fm1_flash_known(id)==(id==0x856014u||id==0xB36014u));
    for(uint32_t f=0;f<0x1000u;f++) {
        icfg=f;uint32_t outer=irq_save(),inner=irq_save();
        assert(outer==f && !(icfg&0x300u));
        irq_restore(inner);assert(icfg==(f&~0x300u));
        irq_restore(outer);assert(icfg==f);
    }
    for(core=0;core<2;core++)for(cpu1=0;cpu1<16;cpu1++)for(icfg=0;icfg<=0x300;icfg+=0x100)
        assert(fm1_flash_access_ok()==(!core&&icfg!=0x300&&(!(cpu1&8)||(cpu1&2))));
    assert(FL_WRITE_OK(KO_GROW_LO,0x17000u));
    assert(!FL_WRITE_OK(KO_EXTRA_HI-1u,2u)); /* boot marker */
    assert(!FL_WRITE_OK(0x3000u,0x2000u)); /* boot area */
    assert(!FL_WRITE_OK(0xFFFFFFF0u,256u));
    assert(!FL_WRITE_OK(0xFF000u,4097u));
    assert(!FL_WRITE_OK(KO_GROW_LO,0xFFFFFFFFu));
    assert(FL_WRITE_OK(KO_APP_HI,KO_APP_DATA_HI-KO_APP_HI));
    assert(!FL_WRITE_OK(KO_APP_HI,KO_APP_DATA_HI-KO_APP_HI+1u));
    assert(FL_RAM_OK((void*)(uintptr_t)0x01C00000u,0x80000u));
    assert(!FL_RAM_OK((void*)(uintptr_t)0x02000000u,256));
    assert(!FL_RAM_OK((void*)(uintptr_t)0x01C7FFFFu,2));
    operation(1000,1,0);operation(20000,1,0);operation(3000,1,0xFFFFF000u);
    operation(100000,0,0);operation(700000,0,0xFFF00000u);
    ticks=start=0;stuck=1;
    if(!setjmp(reset)) {uint32_t took;fl_wait_issued(start,10000,50000,&took,1);assert(!"stuck part returned to XIP");}
    assert((uint32_t)(ticks-start)/24u>=50000u);
    puts("Flash safety PASS: known chips, IRQ nesting/ownership, complete ranges, late/wrapped waits, USB service and stuck reset");
}
