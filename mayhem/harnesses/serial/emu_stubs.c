/* Host stand-ins for the emulator's UDP transport (emu/dpsemul.c), which the harness does not run. */
#include <stdint.h>
#include "uframe.h"

volatile uint32_t fuzz_tx_bytes;

void dps_emul_send_frame(frame_t *frame)
{
    /* the emulator sends the response over UDP; consume it so the encoding is exercised */
    for (uint32_t i = 0; i < frame->length; i++)
        fuzz_tx_bytes += frame->buffer[i];
}

void usart_wait_send_ready(uint32_t usart)
{
    (void) usart;
}

/* opendps/hw.h API that emu/hw.c does not implement (added upstream after the emulator) */
void hw_set_baudrate(uint32_t baudrate)
{
    (void) baudrate;
}

/* Only referenced by the renamed opendps main(), which the harness never calls. */
#include "past.h"
void dps_emul_init(past_t *past, int argc, char const *argv[])
{
    (void) past; (void) argc; (void) argv;
}
