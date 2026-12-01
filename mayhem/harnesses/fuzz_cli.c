/*
 * fuzz_cli — the optional text command line (CONFIG_COMMANDLINE builds): characters received on the
 * UART go to serial_handle_rx_char() in opendps/command_handler.c, which line-edits them into an
 * 80-byte buffer and, on ';', hands the line to cli_run() (opendps/cli.c) to split into argv and
 * dispatch on/off/stat/v/help (v -> atoi -> pwrctl_set_vout()).
 *
 * Per-input reset: command_handler.c keeps its line buffer and index in function-local statics, so
 * the harness first sends 79 backspaces (the buffer holds at most 79 characters and each backspace
 * deletes one without running anything), which returns the index to 0 through the handler's own
 * line editing. pwrctl is re-initialised (default calibration, output off, 0 mV / 0 mA set point).
 * After the input a ';' is sent, as a user ending the line would.
 *
 * File-input AFL target (main() below reads the input file), not libFuzzer: cli_run() calls
 * strstr(rover, " ") with rover == NULL for every line that has no space (cli.c, "on;", "stat;", any
 * one-word line). On the Cortex-M target address 0 is readable flash, so it goes unnoticed there; on
 * the host it is a NULL dereference that nearly every generated input hits, which makes libFuzzer's
 * startup probe ("fuzz for 5 iterations") fail. As a file-input target each crash is just a finding
 * and the fuzzer keeps exploring from the seeds (which contain spaces). Each input runs in its own
 * process, so the per-input reset below is belt and braces.
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include "past.h"
#include "pwrctl.h"
#include "serialhandler.h"

void opendps_update_power_status(bool enabled) { (void) enabled; }  /* opendps.c UI hook */

static void run_one_input(const uint8_t *data, size_t size)
{
    past_t no_past;
    memset(&no_past, 0, sizeof(no_past));   /* not valid: no stored calibration */
    pwrctl_init(&no_past);
    (void) pwrctl_set_vout(0);
    (void) pwrctl_set_iout(0);
    for (int i = 0; i < 79; i++)
        serial_handle_rx_char('\b');
    for (size_t i = 0; i < size; i++)
        serial_handle_rx_char((char) data[i]);
    serial_handle_rx_char(';');
    return;
}

int main(int argc, char **argv)
{
    FILE *f = argc > 1 ? fopen(argv[1], "rb") : stdin;
    if (!f) {
        perror(argv[1]);
        return 1;
    }
    size_t cap = 4096, len = 0, n;
    uint8_t *buf = malloc(cap);
    while ((n = fread(buf + len, 1, cap - len, f)) > 0) {
        len += n;
        if (len == cap)
            buf = realloc(buf, cap *= 2);
    }
    if (f != stdin)
        fclose(f);
    run_one_input(buf, len);
    free(buf);
    return 0;
}
