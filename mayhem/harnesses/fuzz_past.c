/*
 * fuzz_past — the "past" parameter store (opendps/past.c) on an untrusted flash image.
 *
 * The input is the flash image (2 x 1024-byte blocks; short inputs are padded with erased 0xff bytes),
 * exactly what the emulator loads with `-p past.bin` and what the firmware finds in flash after an
 * interrupted write or a foreign image. past_init() validates the block headers and walks the units;
 * then every unit id the image mentions is read, and the bytes after the image drive a short sequence
 * of writes/erases/gc so the unit walk, compaction and copy paths run on the parsed image.
 * State: the flash buffer and past_t are recreated for every input.
 */
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include "past.h"
#include "flash_shim.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    g_flash = malloc(SHIM_FLASH_SIZE);
    if (!g_flash)
        return 0;
    size_t img = size < SHIM_FLASH_SIZE ? size : SHIM_FLASH_SIZE;
    memset(g_flash, 0xff, SHIM_FLASH_SIZE);
    memcpy(g_flash, data, img);
    const uint8_t *ops = data + img;
    size_t nops = size - img;

    past_t past;
    memset(&past, 0, sizeof(past));
    past.blocks[0] = 0;
    past.blocks[1] = 1024;
    if (past_init(&past)) {
        const void *p;
        uint32_t len;
        for (past_id_t id = 1; id < 0x30; id++)
            (void) past_read_unit(&past, id, &p, &len);
        /* op stream: [op][id][len][len bytes of data] */
        size_t i = 0;
        while (i + 3 <= nops) {
            uint8_t op = ops[i], id = ops[i + 1], l = ops[i + 2];
            i += 3;
            switch (op % 4) {
            case 0: {
                if (l > nops - i)
                    l = (uint8_t) (nops - i);
                uint8_t *buf = malloc(l ? l : 1);
                memcpy(buf, ops + i, l);
                i += l;
                (void) past_write_unit(&past, id, buf, l);
                free(buf);
                break;
            }
            case 1: (void) past_erase_unit(&past, id); break;
            case 2: (void) past_read_unit(&past, id, &p, &len); break;
            default: (void) past_gc_check(&past); break;
            }
        }
    }
    free(g_flash);
    g_flash = NULL;
    return 0;
}
