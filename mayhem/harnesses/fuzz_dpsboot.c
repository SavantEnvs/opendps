/*
 * fuzz_dpsboot — the DPS bootloader's firmware-upgrade protocol (dpsboot/dpsboot.c), run unmodified:
 * main() boots on erased flash (no app, so it falls into handle_upgrade()), and every byte the
 * bootloader pulls from its UART RX ring buffer comes from the input file. Frames go through
 * uframe_extract_payload_inplace() into handle_frame(): cmd_upgrade_start (chunk size + firmware CRC),
 * cmd_upgrade_data (page erase + flash writes + final CRC over the written image), cmd_set_baud.
 *
 * File-input AFL target: the bootloader's main loop never returns, so when the input is used up and
 * the RX buffer is empty the harness exit(0)s, as the device would sit waiting for more bytes.
 *
 * Host stand-ins (no libopencm3): the linker-script regions are mapped at their addresses below 4 GiB
 * (the code passes them around as uint32_t), with app | past | bootcom laid out back to back, with the sizes and
 * order of stm32f100_boot.ld (app 57 KiB directly followed by the 2 KiB past), and an inaccessible guard page after them. A successfully uploaded image
 * whose reset vector points into 0x0800xxxx is "started" by calling into a page of `ret`
 * instructions, i.e. an app that returns at once, so the bootloader carries on (start_app()'s ARM
 * "mov sp" is compiled out). Flash program/erase write straight to those addresses.
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

/* libopencm3 <usart.h> API the bootloader uses (emu/usart.h only has USART1) */
void usart_send_blocking(uint32_t usart, uint16_t data);
void usart_wait_send_ready(uint32_t usart);

#define main dpsboot_main
#define __asm(...)          /* start_app(): ARM "mov sp, <app sp>" */
#include "dpsboot.c"
#undef __asm
#undef main

/* Region addresses; must match the --defsym values in mayhem/build.sh */
#define REGION_BASE   0x10100000UL
#define REGION_SIZE   0x00010000UL   /* app 57 KiB | past 2 KiB | pad | bootcom (16 bytes) */
#define VECTOR_BASE   0x07ff0000UL   /* covers app reset vectors 0x0800xxxx (+ the area before them) */
#define VECTOR_SIZE   0x00020000UL

static uint8_t *g_in;
static size_t g_in_len, g_in_pos;

/* ---- hardware stand-ins ---- */
void hw_init(ringbuf_t *usart_rx_buf) { (void) usart_rx_buf; }
bool hw_check_forced_upgrade(void) { return false; }
void hw_set_baudrate_boot(uint32_t baud) { (void) baud; }
bool opendps_is_valid_baud(uint32_t baud)
{   /* dpsboot/hw.c's supported set (hw.c itself is libopencm3-only) */
    switch (baud) {
    case 9600: case 19200: case 38400: case 57600: case 115200: return true;
    default: return false;
    }
}
void usart_send_blocking(uint32_t usart, uint16_t data) { (void) usart; (void) data; }
void usart_wait_send_ready(uint32_t usart) { (void) usart; }
void lock_flash(void) {}
void unlock_flash(void) {}
void flash_erase_page(uint32_t address) { memset((void *) (uintptr_t) address, 0xff, 1024); }
void flash_program_word(uint32_t address, uint32_t data) { memcpy((void *) (uintptr_t) address, &data, 4); }
uint32_t flash_get_status_flags(void) { return FLASH_SR_EOP; }

/* The UART RX interrupt: called once per main-loop turn (and once more inside handle_frame(), before
 * the frame is acted on), it moves the next input byte into the bootloader's RX ring buffer. The
 * session is over on the second consecutive call that finds the input consumed and the buffer
 * drained: the first such call can be handle_frame()'s, whose frame must still be processed. */
void iwdg_reset(void)
{
    static int idle;
    if (g_in_pos < g_in_len) {
        if (ringbuf_put(&rx_buf, g_in[g_in_pos]))
            g_in_pos++;
        idle = 0;
    } else if (rx_buf.read != rx_buf.write) {
        idle = 0;
    } else if (++idle >= 2) {
        exit(0);
    }
}

static void map_fixed(unsigned long addr, unsigned long size, int prot, int fill)
{
    void *m = mmap((void *) addr, size, prot | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (m != (void *) addr) {
        perror("mmap");
        abort();
    }
    memset(m, fill, size);
    if (mprotect(m, size, prot) != 0) {
        perror("mprotect");
        abort();
    }
}

int main(int argc, char **argv)
{
    FILE *f = argc > 1 ? fopen(argv[1], "rb") : stdin;
    if (!f) {
        perror(argv[1]);
        return 1;
    }
    size_t cap = 1 << 16;
    g_in = malloc(cap);
    size_t n;
    while ((n = fread(g_in + g_in_len, 1, cap - g_in_len, f)) > 0) {
        g_in_len += n;
        if (g_in_len == cap)
            g_in = realloc(g_in, cap *= 2);
    }
    if (f != stdin)
        fclose(f);

    map_fixed(REGION_BASE, REGION_SIZE, PROT_READ | PROT_WRITE, 0xff);      /* erased flash */
    map_fixed(REGION_BASE + REGION_SIZE, 0x1000, PROT_NONE, 0);             /* guard */
    memset((void *) &_bootcom_start, 0, 16);                                 /* RAM, no request */
    map_fixed(VECTOR_BASE, VECTOR_SIZE, PROT_READ | PROT_EXEC, 0xc3);       /* "app": ret */

    return dpsboot_main();
}
