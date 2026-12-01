/*
 * fuzz_uframe_protocol — the opendps serial wire format.
 *
 * Bytes received over the UART/UDP link are a uframe: SOF, DLE-escaped payload, CRC16 (big endian),
 * EOF. The firmware (protocol_handler.c) and the bootloader (dpsboot.c) hand the raw frame buffer to
 * uframe_extract_payload(), then decode the payload with protocol_unpack_*(). This harness does the
 * same: the input is one raw frame, copied into a writable heap buffer of exactly its size
 * (uframe unescapes in place), so any read/write past the received bytes is caught by ASan.
 * The size is NOT capped at MAX_FRAME_LENGTH: dpsboot receives FRAME_OVERHEAD(MAX_CHUNK_SIZE) bytes.
 */
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include "uframe.h"
#include "protocol.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    uint8_t *buf = malloc(size ? size : 1);
    if (!buf)
        return 0;
    memcpy(buf, data, size);

    frame_t frame;
    int32_t len = uframe_extract_payload(&frame, buf, (uint32_t) size);
    if (len > 0) {
        frame_t f;
        command_t cmd = 0; uint8_t u8; uint16_t a, b, c, d, e; network_status_t ns;
        f = frame; start_frame_unpacking(&f); (void) protocol_unpack_response(&f, &cmd, &u8);
        f = frame; start_frame_unpacking(&f); (void) protocol_unpack_query_response(&f, &a, &b, &c, &d, &e, &u8);
        f = frame; start_frame_unpacking(&f); (void) protocol_unpack_network_status(&f, &ns);
        f = frame; start_frame_unpacking(&f); (void) protocol_unpack_lock(&f, &u8);
        f = frame; start_frame_unpacking(&f); (void) protocol_unpack_ocp(&f, &a);
        f = frame; start_frame_unpacking(&f); (void) protocol_unpack_upgrade_start(&f, &a, &b);
        /* Generic field walk, as the command handlers do with unpack8/16/32. */
        f = frame; start_frame_unpacking(&f);
        uint32_t u32;
        while (f.length > 0) {
            uint8_t sel;
            unpack8(&f, &sel);
            switch (sel & 3) {
            case 0: unpack8(&f, &u8); break;
            case 1: unpack16(&f, &a); break;
            case 2: unpack32(&f, &u32); break;
            default: break;
            }
        }
    }
    free(buf);
    return 0;
}
