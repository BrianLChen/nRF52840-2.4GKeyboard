#ifndef RGB_H
#define RGB_H

#include <stdbool.h>
#include <stdint.h>

#include <kbd_define.h>

enum rgb_command {
	RGB_COMMAND_TOGGLE,
	RGB_COMMAND_COLOR_NEXT,
	RGB_COMMAND_BRIGHTNESS_UP,
	RGB_COMMAND_BRIGHTNESS_DOWN,
	RGB_COMMAND_MODE_NEXT,
	RGB_COMMAND_SPEED_UP,
	RGB_COMMAND_SPEED_DOWN,
	RGB_COMMAND_COUNT,
};

/* Persistent IDs: retain existing values and append new effects. */
enum rgb_mode {
	RGB_MODE_SOLID,
	RGB_MODE_KEY_FADE,
	RGB_MODE_RIPPLE,
	RGB_MODE_COUNT,
};

#if KBD_RGB_ENABLE

/* Initialize the driver; optional supply GPIO starts off.
 * Restore saved enable/mode/color/brightness/speed when Settings is available.
 * Without saved settings: disabled, solid white, brightness KBD_RGB_BRIGHTNESS_MAX.
 * An always-powered strip receives a startup blank before key control starts.
 */
int rgb_init(void);

/* Nonblocking key control; returns -ENOMSG if the command queue is full. */
int rgb_control(enum rgb_command command);

/* Nonblocking physical press notification; call once per debounced rising edge. */
void rgb_key_press(uint16_t key_index);

/*
 * Call from thread context after rgb_init(). Supply changes apply synchronously;
 * the RGB thread caches a computed frame, sends it at the refresh deadline,
 * waits for DMA completion, then computes the next. Brightness requests above
 * KBD_RGB_BRIGHTNESS_MAX are clamped to that limit.
 * When configured, the supply GPIO is on only when enabled, brightness > 0,
 * and not suspended.
 * Failed GPIO changes retain the requested state and are retried by the thread.
 * Without a supply GPIO, disabling / zero brightness sends a cached black frame
 * on the next refresh; successful blank output stops further off-state writes.
 */
int rgb_set_enabled(bool enabled);
int rgb_set_brightness(uint8_t brightness);

/* Flush pending key commands and save user settings synchronously before reset.
 * Normal changes are coalesced and saved by the RGB thread after
 * KBD_RGB_SAVE_DELAY_MS. The scan path only queues RGB commands.
 */
int rgb_flush_settings(void);

/* Suspend preserves settings and disables the supply, or synchronously blanks an
 * always-powered strip, and flushes settings before the caller enters System OFF.
 */
int rgb_suspend(void);
int rgb_resume(void);

#else
/* Feature disabled: no device, worker, rendering or RGB Flash access.
 * Lifecycle calls succeed so boot, mode switching and sleep keep working.
 */
static inline int rgb_init(void) { return 0; }
static inline int rgb_control(enum rgb_command command) { (void)command; return 0; }
static inline void rgb_key_press(uint16_t key_index) { (void)key_index; }
static inline int rgb_set_enabled(bool enabled) { (void)enabled; return 0; }
static inline int rgb_set_brightness(uint8_t brightness) { (void)brightness; return 0; }
static inline int rgb_flush_settings(void) { return 0; }
static inline int rgb_suspend(void) { return 0; }
static inline int rgb_resume(void) { return 0; }
#endif /* KBD_RGB_ENABLE */

#endif /* RGB_H */
