/*
 * opendps.c (the firmware's application: function/parameter/calibration/lock/screen handling, the
 * past-backed settings) compiled with its main() renamed, so the fuzz harness can run main()'s init
 * sequence once per input without the never-returning event loop or the emulator's UDP threads.
 */
#define main opendps_main
#include "opendps.c"
#undef main
void fuzz_flash_init(past_t *past);   /* serial/flash_lowmem.c */

void fuzz_opendps_reset(void)
{
    /* opendps.c file-scope state back to its initial values */
    bg_color = 0; ui_width = 0; ui_height = 0;
    tft_flashing_period = 0; tft_flash_counter = 0;
    network_status_flashing_period = 0; network_status_visible = false;
    lock_flashing_period = 0; lock_visible = false; lock_flash_counter = 0;
    network_status = 0; is_locked = false; is_temperature_locked = false; is_enabled = false;
    last_tft_inv_setting = false; last_tft_brightness = 73;
#ifdef CONFIG_THERMAL_LOCKOUT
    shutdown_temperature = CONFIG_TEMPERATURE_ALERT_LEVEL;
#endif
    memset(&g_past, 0, sizeof(g_past));

    /* main(), minus dps_emul_init()'s sockets/threads and the event loop */
    hw_init();
    tft_init();
    tft_clear();
    fuzz_flash_init(&g_past);   /* erased flash */
    (void) past_init(&g_past);
    pwrctl_init(&g_past);
    event_init();
    check_master_reset();
    read_past_settings();
    ui_init();
}
