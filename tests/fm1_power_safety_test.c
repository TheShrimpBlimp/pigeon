/* SPDX-License-Identifier: GPL-3.0-only */
#include <stdint.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define FM1_POWER_HOST_TEST 1
#define FM1_POWER_NOINIT
static uint8_t registers[256];
static uint32_t fm1_p33_timeouts, transfers, fail_at, writes;
static void transfer(void) {if(++transfers==fail_at)fm1_p33_timeouts++;}
static uint8_t fm1_p33_read(uint32_t r) {transfer();return registers[r];}
static void fm1_p33_write(uint32_t r,uint8_t v) {transfer();registers[r]=v;writes++;}
static void fm1_p33_or(uint32_t r,uint8_t v) {fm1_p33_write(r,registers[r]|v);}
static void fm1_p33_and(uint32_t r,uint8_t v) {fm1_p33_write(r,registers[r]&v);}
static void fm1_power_settle(void) {}
#include "../firmware/hal/fm1_power.h"
#include "../firmware/hal/fm1_power_guard.h"
static void fresh(void)
{
    memset(registers,0,sizeof registers);registers[6]=3;registers[9]=11;
    fm1_p33_timeouts=transfers=writes=fail_at=0;
    memset((void*)&fm1_power_guard,0,sizeof fm1_power_guard);
}
int main(void)
{
    fresh();fm1_power_boot(1);assert(fm1_power_status==FM1_POWER_READY);
    assert((registers[0]&12)==8&&(registers[6]&7)==7&&(registers[9]&15)==15);
    uint32_t total=transfers;
    fm1_power_boot_complete();assert(!fm1_power_guard.state);
    for(uint32_t fail=1;fail<=total;fail++) {
        fresh();fail_at=fail;fm1_power_boot(1);
        assert(fm1_power_status==FM1_POWER_FAILED&&!fm1_power_ready);
        uint32_t before=writes;fm1_power_boot_complete();fm1_power_boot(0);
        assert(fm1_power_status==FM1_POWER_SKIPPED&&writes==before);
        fm1_power_boot_complete();fm1_power_boot(0);assert(writes==before);
        fail_at=0;fm1_power_boot(1);assert(fm1_power_status==FM1_POWER_READY);
    }
    fresh();fm1_power_guard.state=FM1_POWER_PENDING;fm1_power_guard.inverse=~FM1_POWER_PENDING;
    fm1_power_boot(0);assert(fm1_power_status==FM1_POWER_SKIPPED&&!writes);
    fresh();fm1_power_guard.state=FM1_POWER_PENDING;fm1_power_guard.inverse=0;
    fm1_power_boot(0);assert(fm1_power_status==FM1_POWER_READY); /* random SRAM is not a breadcrumb */
    puts("Power safety PASS: stock settings, failure at every transfer, warm-reset skip, cold retry and invalid breadcrumb");
}
