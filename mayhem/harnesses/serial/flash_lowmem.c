/*
 * Flash backend for fuzz_serial's past.c, which is compiled in its FIRMWARE configuration (without
 * DPS_EMULATOR): the firmware reads units straight out of memory-mapped flash through 32-bit
 * addresses, so the two 1024-byte past blocks are mapped at a fixed address below 4 GiB. The blocks
 * sit at the end of the mapping, followed by an inaccessible guard page, so a read past the past area
 * faults instead of passing silently. (The emulator's past.c variant returns a pointer to a dead
 * stack slot from past_read_unit(), an emulator-only artefact that would drown every input.)
 */
#define _GNU_SOURCE
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include "past.h"

#define FLASH_MAP_ADDR   0x10000000UL
#define FLASH_MAP_SIZE   0x1000UL       /* one page of flash, then one guard page */
#define PAST_AREA_SIZE   2048

static uint8_t *past_area;

void lock_flash(void) {}
void unlock_flash(void) {}

void fuzz_flash_init(past_t *past)
{
    if (!past_area) {
        void *m = mmap((void *) FLASH_MAP_ADDR, 2 * FLASH_MAP_SIZE, PROT_READ | PROT_WRITE,
                       MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
        if (m != (void *) FLASH_MAP_ADDR) {
            perror("fuzz_flash_init: mmap");
            abort();
        }
        if (mprotect((uint8_t *) m + FLASH_MAP_SIZE, FLASH_MAP_SIZE, PROT_NONE) != 0) {
            perror("fuzz_flash_init: mprotect");
            abort();
        }
        past_area = (uint8_t *) m + FLASH_MAP_SIZE - PAST_AREA_SIZE;
    }
    memset((void *) FLASH_MAP_ADDR, 0xff, FLASH_MAP_SIZE);   /* erased flash */
    past->blocks[0] = (uint32_t) (uintptr_t) past_area;
    past->blocks[1] = (uint32_t) (uintptr_t) (past_area + 1024);
}

void flash_erase_page(uint32_t address)
{
    memset((void *) (uintptr_t) address, 0xff, 1024);
}

void flash_program_word(uint32_t address, uint32_t data)
{
    memcpy((void *) (uintptr_t) address, &data, sizeof(data));
}

uint32_t flash_get_status_flags(void)
{
    return 1; /* FLASH_SR_EOP */
}
