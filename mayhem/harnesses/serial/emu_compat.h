/*
 * Force-included (-include) into every emulator TU of fuzz_serial. The upstream emulator shims in emu/
 * predate libopencm3's function-like DAC register macros (DAC_DHR12R1(DAC1)) and its
 * usart_wait_send_ready(); map them onto the emulator's plain variables / a no-op here, so the
 * upstream sources compile unmodified.
 */
#ifndef MAYHEM_EMU_COMPAT_H
#define MAYHEM_EMU_COMPAT_H
#include <stdint.h>
#define DAC1 0
#define DAC_DHR12R1(dac) DAC_DHR12R1
#define DAC_DHR12R2(dac) DAC_DHR12R2
void usart_wait_send_ready(uint32_t usart);
void usart_send_blocking(uint32_t usart, char ch);   /* emu/misc.c; libopencm3 declares it */
#endif
