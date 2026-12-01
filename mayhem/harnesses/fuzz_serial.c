/*
 * fuzz_serial — the opendps firmware's serial command interface, end to end.
 *
 * Every byte received on the UART (the ESP8266 proxy / dpsctl link) is passed to
 * serial_handle_rx_char() (opendps/protocol_handler.c), which reassembles uframes, unescapes and
 * CRC-checks them and dispatches the ~20 commands into opendps.c (set function/parameters,
 * calibration, lock, screen, brightness, baud, upgrade start...). The harness builds the upstream
 * emulator configuration (emu/ shims, -DDPS_EMULATOR), runs main()'s init sequence on erased flash
 * for every input, and then feeds the input to serial_handle_rx_char() byte by byte.
 * State kept across inputs: none that an input can change — opendps.c's file-scope state, the
 * frame reassembly buffer, the UI screens and the past flash are all re-initialised per input.
 */
#include <stdint.h>
#include <stddef.h>

void serial_handle_rx_char(char c);
void fuzz_opendps_reset(void);
void fuzz_protocol_handler_reset(void);

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    fuzz_protocol_handler_reset();
    fuzz_opendps_reset();
    for (size_t i = 0; i < size; i++)
        serial_handle_rx_char((char) data[i]);
    return 0;
}
