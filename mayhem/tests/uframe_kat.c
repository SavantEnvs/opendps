/*
 * Known-answer tests for the uframe/protocol wire format (opendps/uframe.c, protocol.c, crc16.c):
 * frames built with protocol_create_*() must have the documented byte layout, decode back to the
 * same values, and corrupted frames must be rejected. Built with the project's normal flags.
 */
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "uframe.h"
#include "protocol.h"
#include "crc16.h"

static int g_pass, g_fail;
#define CHECK(name, cond) do { if (cond) { g_pass++; printf("PASS %s\n", name); } \
                               else { g_fail++; printf("FAIL %s\n", name); } } while (0)

static int32_t reparse(frame_t *in, frame_t *out)
{
    uint8_t raw[MAX_FRAME_LENGTH];
    memcpy(raw, in->buffer, in->length);
    return uframe_extract_payload(out, raw, in->length);
}

int main(void)
{
    frame_t f, g;

    protocol_create_ping(&f);
    uint8_t one = cmd_ping;
    uint16_t crc = crc16(&one, 1);
    CHECK("ping_length", f.length == 5);
    CHECK("ping_bytes", f.buffer[0] == 0x7e && f.buffer[1] == 0x01 && f.buffer[2] == (crc >> 8) &&
                        f.buffer[3] == (crc & 0xff) && f.buffer[4] == 0x7f);
    CHECK("ping_extract", reparse(&f, &g) == 1 && g.length == 1 && g.buffer[0] == cmd_ping);

    set_frame_header(&f);
    pack8(&f, cmd_upgrade_start);
    pack16(&f, 0x7e7d);   /* chunk size: both bytes need DLE escaping */
    pack16(&f, 0x1234);   /* crc */
    end_frame(&f);
    int32_t n = reparse(&f, &g);
    CHECK("escaped_bytes", f.buffer[1] == cmd_upgrade_start && f.buffer[2] == 0x7d && f.buffer[3] == 0x5e &&
                           f.buffer[4] == 0x7d && f.buffer[5] == 0x5d);
    uint16_t chunk = 0, ucrc = 0;
    CHECK("upgrade_start_roundtrip", n == 5 && protocol_unpack_upgrade_start(&g, &chunk, &ucrc) &&
          chunk == 0x7e7d && ucrc == 0x1234);

    protocol_create_network_status(&f, wifi_connected);
    n = reparse(&f, &g);
    network_status_t ns = 0;
    CHECK("network_status_roundtrip", n == 2 && protocol_unpack_network_status(&g, &ns) && ns == wifi_connected);

    protocol_create_response(&f, cmd_lock, 1);
    n = reparse(&f, &g);
    command_t cmd = 0; uint8_t ok = 0;
    start_frame_unpacking(&g);
    CHECK("response_roundtrip", n == 2 && protocol_unpack_response(&g, &cmd, &ok) &&
          cmd == (cmd_response | cmd_lock) && ok == 1);

    protocol_create_ocp(&f, 4321);
    n = reparse(&f, &g);
    uint16_t icut = 0;
    CHECK("ocp_roundtrip", n == 3 && protocol_unpack_ocp(&g, &icut) && icut == 4321);
    protocol_create_ocp(&f, 4321);
    f.buffer[2] ^= 0x01;  /* corrupt a payload byte */
    CHECK("crc_mismatch", reparse(&f, &g) == -E_CRC);

    uint8_t noframe[] = { 0x01, 0x02, 0x03, 0x04, 0x05 };
    CHECK("no_framing", uframe_extract_payload(&g, noframe, sizeof(noframe)) == -E_FRM);
    uint8_t shortf[] = { 0x7e, 0x01, 0x7f };
    CHECK("too_short", uframe_extract_payload(&g, shortf, sizeof(shortf)) == -E_LEN);

    printf("uframe_kat: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
