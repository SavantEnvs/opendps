/* protocol_handler.c with an entry to reset its frame-reassembly state between fuzz inputs. */
#include "protocol_handler.c"

void fuzz_protocol_handler_reset(void)
{
    memset(frame_buffer, 0, sizeof(frame_buffer));
    rx_idx = 0;
    receiving_frame = false;
}
