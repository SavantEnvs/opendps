/*
 * Host flash backend for past.c (built with -DDPS_EMULATOR, the same configuration as the emulator's
 * `-p past.bin`): two 1024-byte past blocks at flash addresses 0 and 1024, like emu/flash.c. The flash
 * lives in a heap buffer of exactly FLASH_SIZE bytes, so an access outside the past area is an ASan
 * report instead of the emulator's exit().
 */
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include "flash.h"
#include "flash_shim.h"

uint8_t *g_flash;

void lock_flash(void) {}
void unlock_flash(void) {}

void flash_erase_page(uint32_t address)
{
    memset(&g_flash[address], 0xff, 1024);
}

void flash_program_word(uint32_t address, uint32_t data)
{
    memcpy(&g_flash[address], &data, sizeof(data));
}

uint32_t flash_read_word(uint32_t address)
{
    uint32_t v;
    memcpy(&v, &g_flash[address], sizeof(v));
    return v;
}

uint32_t flash_get_status_flags(void)
{
    return FLASH_SR_EOP;
}
