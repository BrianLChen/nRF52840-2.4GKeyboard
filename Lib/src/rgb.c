#include "rgb.h"

#if KBD_RGB_ENABLE

#include <errno.h>
#include <string.h>

#include <kbd_define.h>
#include <rgb_layout.h>

#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/led_strip.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/random/random.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/util.h>

#if defined(CONFIG_SETTINGS)
#include <zephyr/settings/settings.h>
#endif

#if defined(CONFIG_SOC_NRF52840)
#include <hal/nrf_gpio.h>
#include <hal/nrf_spim.h>
#endif

/* Keep initialization, IO and SPI failures visible while checking the LEDs. */
LOG_MODULE_REGISTER(rgb, LOG_LEVEL_INF);

static const struct gpio_dt_spec rgb_power =
	GPIO_DT_SPEC_GET_OR(DT_PATH(zephyr_user), rgb_power_gpios, {0});
static const struct device *const rgb_strip = DEVICE_DT_GET(DT_ALIAS(kbd_rgb));

static const struct led_rgb palette[] = {
	{ .r = 255, .g = 255, .b = 255 }, /* White */
	{ .r = 255, .g = 0,   .b = 0   }, /* Red */
	{ .r = 0,   .g = 0,   .b = 255 }, /* Blue */
	{ .r = 0,   .g = 255, .b = 0   }, /* Green */
	{ .r = 128, .g = 224, .b = 255 }, /* Ice blue: provisional shade */
};
/* A sixth color choice, available in the reactive effects. */
enum { RGB_COLOR_RANDOM = ARRAY_SIZE(palette) };
static struct led_rgb frame[DT_PROP(DT_ALIAS(kbd_rgb), chain_length)];

BUILD_ASSERT(ARRAY_SIZE(frame) > 0);
BUILD_ASSERT(ARRAY_SIZE(frame) == ARRAY_SIZE(rgb_led_to_key));
BUILD_ASSERT(KBD_RGB_SPEED_COUNT > 0 && KBD_RGB_SPEED_DEFAULT < KBD_RGB_SPEED_COUNT);
BUILD_ASSERT(KBD_RGB_SPEED_COUNT <= UINT8_MAX && KBD_RGB_FADE_TIME_STEP_MS > 0);
BUILD_ASSERT(KBD_RGB_SPEED_COUNT * KBD_RGB_FADE_TIME_STEP_MS <= UINT16_MAX);
BUILD_ASSERT(KBD_RGB_RIPPLE_MAX > 0 && KBD_RGB_RIPPLE_TIME_MULTIPLIER > 0);
BUILD_ASSERT(KBD_RGB_SPEED_COUNT * KBD_RGB_FADE_TIME_STEP_MS *
	     KBD_RGB_RIPPLE_TIME_MULTIPLIER <= UINT16_MAX);
BUILD_ASSERT(KBD_RGB_RIPPLE_WIDTH_U > 0 &&
	     KBD_RGB_RIPPLE_WIDTH_U < KBD_RGB_RIPPLE_RANGE_U);
BUILD_ASSERT(KBD_RGB_RIPPLE_RANGE_U * RGB_LAYOUT_UNIT <= UINT8_MAX);
BUILD_ASSERT(KBD_RGB_BRIGHTNESS_MAX > 0 && KBD_RGB_BRIGHTNESS_MAX <= UINT8_MAX);
BUILD_ASSERT(KBD_RGB_BRIGHTNESS_STEP > 0 && KBD_RGB_BRIGHTNESS_STEP <= UINT8_MAX);

/* Serialize GPIO changes with rendering so shutdown cannot race a frame. */
K_MUTEX_DEFINE(rgb_mutex);
K_SEM_DEFINE(rgb_ready_sem, 0, 1);
K_SEM_DEFINE(rgb_work_sem, 0, 1);
K_MSGQ_DEFINE(rgb_commands, sizeof(enum rgb_command), KBD_RGB_COMMAND_QUEUE_SIZE, 4);

static atomic_t initialized;
static bool enabled;
static uint8_t brightness = KBD_RGB_BRIGHTNESS_MAX;
static uint8_t color_index;
static uint8_t mode = RGB_MODE_SOLID;
static uint8_t speed = KBD_RGB_SPEED_DEFAULT;
/* The scan path only publishes hits; rendering owns fade lifetimes. */
static atomic_t pending_hits[KBD_KEY_COUNT];
static uint16_t fade_remaining_ms[KBD_KEY_COUNT];
static struct led_rgb hit_colors[KBD_KEY_COUNT];
static int64_t effects_updated_ms;
static struct rgb_ripple {
	bool active;
	uint8_t origin_key;
	uint16_t age_ms;
	struct led_rgb color;
	uint8_t distance[ARRAY_SIZE(frame)];
} ripples[KBD_RGB_RIPPLE_MAX];
static bool suspended;
static bool powered;
static bool frame_ready;
/* Last successful output was black; avoid repeatedly refreshing an off strip. */
static bool output_blank;
static bool prepared_blank;
#define RGB_REFRESH_PERIOD_MS KBD_RGB_THREAD_PERIOD_MS

static void rgb_service_locked(bool refresh_due);
static void rgb_process_commands_locked(void);

static size_t rgb_color_count(uint8_t effect)
{
	return ARRAY_SIZE(palette) +
		(effect == RGB_MODE_KEY_FADE || effect == RGB_MODE_RIPPLE ? 1U : 0U);
}

static struct led_rgb rgb_random_color(void)
{
	/* Uniform hue, full saturation/value: keep random colors vivid rather than
	 * randomly changing their peak brightness. Only called on a new key hit.
	 */
	uint32_t hue = sys_rand32_get() % (6U * UINT8_MAX);
	uint8_t offset = hue % UINT8_MAX;

	switch (hue / UINT8_MAX) {
	case 0: return (struct led_rgb) { .r = 255, .g = offset };
	case 1: return (struct led_rgb) { .r = 255 - offset, .g = 255 };
	case 2: return (struct led_rgb) { .g = 255, .b = offset };
	case 3: return (struct led_rgb) { .g = 255 - offset, .b = 255 };
	case 4: return (struct led_rgb) { .r = offset, .b = 255 };
	default: return (struct led_rgb) { .r = 255, .b = 255 - offset };
	}
}

static uint32_t rgb_fade_duration_ms(void)
{
	return (KBD_RGB_SPEED_COUNT - speed) * KBD_RGB_FADE_TIME_STEP_MS;
}

static uint32_t rgb_ripple_duration_ms(void)
{
	return rgb_fade_duration_ms() * KBD_RGB_RIPPLE_TIME_MULTIPLIER;
}

static uint8_t rgb_position_distance(struct rgb_position a, struct rgb_position b)
{
	int32_t dx = (int32_t)a.x - b.x;
	int32_t dy = (int32_t)a.y - b.y;
	uint32_t remainder = dx * dx + dy * dy;
	uint32_t root = 0;
	uint32_t bit = 1U << 30;

	/* Integer square root, rounded to the nearest 1/8 key unit. */
	while (bit > remainder) bit >>= 2;
	while (bit != 0U) {
		if (remainder >= root + bit) {
			remainder -= root + bit;
			root = (root >> 1) + bit;
		} else {
			root >>= 1;
		}
		bit >>= 2;
	}
	return root + (remainder > root ? 1U : 0U);
}

static bool rgb_start_ripple_locked(uint16_t key)
{
	if (key >= ARRAY_SIZE(rgb_key_positions)) {
		return false; /* The knob and reserved scan bits have no LED. */
	}
	struct rgb_ripple *wave = &ripples[0];

	for (size_t i = 0; i < ARRAY_SIZE(ripples); i++) {
		if (!ripples[i].active) {
			wave = &ripples[i];
			break;
		}
		if (ripples[i].age_ms > wave->age_ms) wave = &ripples[i];
	}
	wave->active = true;
	wave->origin_key = key;
	wave->age_ms = 0;
	if (color_index == RGB_COLOR_RANDOM) wave->color = rgb_random_color();
	for (size_t led = 0; led < ARRAY_SIZE(frame); led++) {
		wave->distance[led] = rgb_position_distance(rgb_key_positions[key],
							   rgb_led_position(led));
	}
	return true;
}

static void rgb_effects_tick_locked(void)
{
	int64_t now_ms = k_uptime_get();
	int64_t elapsed = now_ms - effects_updated_ms;

	for (size_t key = 0; key < KBD_KEY_COUNT; key++) {
		fade_remaining_ms[key] = elapsed >= fade_remaining_ms[key] ? 0 :
			fade_remaining_ms[key] - elapsed;
	}
	uint32_t duration = rgb_ripple_duration_ms();

	for (size_t i = 0; i < ARRAY_SIZE(ripples); i++) {
		if (!ripples[i].active) continue;
		if (elapsed >= (int64_t)duration - ripples[i].age_ms) {
			ripples[i].active = false;
		} else {
			ripples[i].age_ms += elapsed;
		}
	}
	effects_updated_ms = now_ms;
}

static void rgb_clear_effects_locked(void)
{
	memset(fade_remaining_ms, 0, sizeof(fade_remaining_ms));
	memset(ripples, 0, sizeof(ripples));
	effects_updated_ms = k_uptime_get();
}

static void rgb_apply_hits_locked(void)
{
	bool active = enabled && brightness > 0U && !suspended &&
		(mode == RGB_MODE_KEY_FADE || mode == RGB_MODE_RIPPLE);

	if (!active) {
		rgb_clear_effects_locked();
	}
	for (size_t key = 0; key < KBD_KEY_COUNT; key++) {
		if (atomic_set(&pending_hits[key], 0) && active) {
			if (mode == RGB_MODE_RIPPLE) {
				if (rgb_start_ripple_locked(key)) frame_ready = false;
				continue;
			}
			fade_remaining_ms[key] = rgb_fade_duration_ms();
			if (color_index == RGB_COLOR_RANDOM) {
				hit_colors[key] = rgb_random_color();
			}
			frame_ready = false;
		}
	}
}

#if defined(CONFIG_SETTINGS)
#define RGB_SETTINGS_KEY "rgb/state"
#define RGB_SETTINGS_BYTES 6
#define RGB_SETTINGS_VERSION 2

BUILD_ASSERT(KBD_RGB_SAVE_DELAY_MS > 0);

/* Record: version, enabled, effect mode, palette index, brightness, speed.
 * The RGB mutex protects both state and saves. No C struct layout is persisted.
 */
static uint8_t saved_record[RGB_SETTINGS_BYTES];
static uint8_t pending_record[RGB_SETTINGS_BYTES];
static bool settings_dirty;
static bool saved_state_known;
static int64_t save_at_ms;

static void rgb_encode_settings(uint8_t record[RGB_SETTINGS_BYTES])
{
	record[0] = RGB_SETTINGS_VERSION;
	record[1] = enabled ? 1U : 0U;
	record[2] = mode;
	record[3] = color_index;
	record[4] = brightness;
	record[5] = speed;
}

static void rgb_settings_load_locked(void)
{
	uint8_t record[RGB_SETTINGS_BYTES] = {0};

	enabled = false;
	mode = RGB_MODE_SOLID;
	color_index = 0;
	brightness = KBD_RGB_BRIGHTNESS_MAX;
	speed = KBD_RGB_SPEED_DEFAULT;
	saved_state_known = false;
	int ret = settings_subsys_init();

	if (ret != 0) {
		LOG_ERR("RGB settings init failed, %d; using defaults", ret);
		goto defaults;
	}
	/* Read only RGB. A global load here would touch Bluetooth before bt_enable;
	 * registering an RGB handler would also reload it during BLE's later load.
	 */
	ssize_t len = settings_load_one(RGB_SETTINGS_KEY, record, sizeof(record));

	bool legacy = len == 5 && record[0] == 1 && record[2] == RGB_MODE_SOLID;
	bool current = len == (ssize_t)sizeof(record) &&
		record[0] == RGB_SETTINGS_VERSION && record[2] < RGB_MODE_COUNT &&
		record[5] < KBD_RGB_SPEED_COUNT;

	if ((legacy || current) && record[1] <= 1U &&
	    record[3] < rgb_color_count(record[2])) {
		enabled = record[1] != 0U;
		mode = record[2];
		color_index = record[3];
		brightness = MIN(record[4], KBD_RGB_BRIGHTNESS_MAX);
		speed = legacy ? KBD_RGB_SPEED_DEFAULT : record[5];
		saved_state_known = true;
		LOG_INF("RGB restored: enabled=%u mode=%u color=%u brightness=%u speed=%u",
			(unsigned int)enabled, mode, color_index, brightness, speed);
	} else if (len == 0 || len == -ENOENT) {
		/* An absent record is equivalent to the defaults on the next boot. */
		saved_state_known = true;
	} else {
		LOG_ERR("RGB settings invalid/unreadable (%d); using defaults", (int)len);
	}
defaults:
	/* Normalize a legacy brightness above the current cap, without writing on
	 * every boot. No record is created until the user actually changes state.
	 */
	rgb_encode_settings(saved_record);
	memcpy(pending_record, saved_record, sizeof(pending_record));
	settings_dirty = false;
}

static void rgb_settings_changed_locked(void)
{
	uint8_t record[RGB_SETTINGS_BYTES];

	rgb_encode_settings(record);
	if (memcmp(record, pending_record, sizeof(record)) == 0) {
		return;
	}
	memcpy(pending_record, record, sizeof(record));
	settings_dirty = !saved_state_known || memcmp(record, saved_record, sizeof(record)) != 0;
	save_at_ms = k_uptime_get() + KBD_RGB_SAVE_DELAY_MS;
}

static int rgb_settings_save_locked(bool force)
{
	if (!settings_dirty || (!force && k_uptime_get() < save_at_ms)) {
		return 0;
	}
	/* Init is idempotent and can retry a backend that failed during boot. */
	int ret = settings_subsys_init();

	if (ret == 0) {
		ret = settings_save_one(RGB_SETTINGS_KEY, pending_record, sizeof(pending_record));
	}
	if (ret != 0) {
		save_at_ms = k_uptime_get() + KBD_RGB_SAVE_DELAY_MS;
		LOG_ERR("Failed to save RGB settings, %d; retry pending", ret);
		return ret;
	}
	memcpy(saved_record, pending_record, sizeof(saved_record));
	saved_state_known = true;
	settings_dirty = false;
	return 0;
}
#else
/* Builds without Settings keep RGB state only in RAM. */
static void rgb_settings_load_locked(void) { }
static void rgb_settings_changed_locked(void) { }
static int rgb_settings_save_locked(bool force)
{
	ARG_UNUSED(force);
	return 0;
}
#endif

static int rgb_check_io(void)
{
#if defined(CONFIG_SOC_NRF52840)
	NRF_SPIM_Type *spim = (NRF_SPIM_Type *)DT_REG_ADDR(DT_BUS(DT_ALIAS(kbd_rgb)));
	uint32_t mosi = nrf_spim_mosi_pin_get(spim);
	uint32_t sck = nrf_spim_sck_pin_get(spim);

	/* nRF52840 has P0.00..31 and P1.00..15. Never query a disconnected pin. */
	if (mosi >= 48U || sck >= 48U) {
		LOG_ERR("RGB SPI output is disconnected: MOSI=0x%x SCK=0x%x", mosi, sck);
		return -EIO;
	}
	LOG_INF("RGB MOSI=P%u.%02u DIR=%u INPUT=%u PULL=%u DRIVE=%u",
		mosi / 32U, mosi % 32U, (unsigned int)nrf_gpio_pin_dir_get(mosi),
		(unsigned int)nrf_gpio_pin_input_get(mosi),
		(unsigned int)nrf_gpio_pin_pull_get(mosi),
		(unsigned int)nrf_gpio_pin_drive_get(mosi));
	LOG_INF("RGB SCK=P%u.%02u DIR=%u", sck / 32U, sck % 32U,
		(unsigned int)nrf_gpio_pin_dir_get(sck));
	if (nrf_gpio_pin_dir_get(mosi) != NRF_GPIO_PIN_DIR_OUTPUT ||
	    nrf_gpio_pin_dir_get(sck) != NRF_GPIO_PIN_DIR_OUTPUT) {
		LOG_ERR("RGB SPI pins are not configured as outputs");
		return -EIO;
	}
#endif
	return 0;
}

/* rgb_mutex must be held; keep requested state for retry on a GPIO error. */
static int rgb_update_power_locked(void)
{
	bool power_on = enabled && brightness > 0U && !suspended;

	if (power_on == powered) {
		return 0;
	}

	if (rgb_power.port != NULL) {
		int ret = gpio_pin_set_dt(&rgb_power, power_on ? 1 : 0);

		if (ret != 0) {
			LOG_ERR("Failed to set RGB supply to %u, %d", (unsigned int)power_on, ret);
			return ret;
		}
	}
	powered = power_on;
	if (powered) {
		/* WS2812 state is lost when its supply is cut. Always resend a frame. */
		k_sleep(K_MSEC(KBD_RGB_POWER_ON_DELAY_MS));
	}
	return 0;
}

/* Startup and suspend must establish black before normal work / System OFF. */
static int rgb_blank_locked(void)
{
	memset(frame, 0, sizeof(frame));
	frame_ready = false;
	output_blank = false;
	int ret = led_strip_update_rgb(rgb_strip, frame, ARRAY_SIZE(frame));

	if (ret != 0) {
		LOG_ERR("Failed to blank RGB strip, %d", ret);
		return ret;
	}
	output_blank = true;
	return 0;
}

int rgb_init(void)
{
	int ret = 0;

	k_mutex_lock(&rgb_mutex, K_FOREVER);
	if (atomic_get(&initialized)) {
		goto out;
	}
	if (rgb_power.port != NULL) {
		if (!gpio_is_ready_dt(&rgb_power)) {
			LOG_ERR("RGB supply GPIO is not ready");
			ret = -ENODEV;
			goto out;
		}

		/* Logical inactive honors the polarity selected in devicetree. */
		ret = gpio_pin_configure_dt(&rgb_power, GPIO_OUTPUT_INACTIVE);
		if (ret != 0) {
			LOG_ERR("Failed to configure RGB supply, %d", ret);
			goto out;
		}
	}
	powered = false;
	/* Leave an optional supply off even if the strip driver failed to initialize. */
	if (!device_is_ready(rgb_strip)) {
		LOG_ERR("RGB strip driver is not ready");
		ret = -ENODEV;
		goto out;
	}
	ret = rgb_check_io();
	if (ret != 0) {
		goto out;
	}
	rgb_settings_load_locked();
	rgb_clear_effects_locked();
	for (size_t key = 0; key < KBD_KEY_COUNT; key++) {
		atomic_set(&pending_hits[key], 0);
	}
	LOG_INF("RGB ready: %u LEDs, supply=%s", (unsigned int)ARRAY_SIZE(frame),
		rgb_power.port != NULL ? "GPIO" : "always on");
	if (rgb_power.port == NULL || powered) {
		/* A live strip can retain its previous color across a controller reset.
		 * Failure is retried by the worker; never transmit into an unpowered strip.
		 */
		(void)rgb_blank_locked();
	}
	atomic_set(&initialized, 1);
	k_sem_give(&rgb_ready_sem);
out:
	k_mutex_unlock(&rgb_mutex);
	return ret;
}

int rgb_control(enum rgb_command command)
{
	if (!atomic_get(&initialized)) {
		return -EACCES;
	}
	if ((unsigned int)command >= RGB_COMMAND_COUNT) {
		return -EINVAL;
	}
	int ret = k_msgq_put(&rgb_commands, &command, K_NO_WAIT);

	if (ret == 0) {
		k_sem_give(&rgb_work_sem);
	}
	return ret;
}

void rgb_key_press(uint16_t key_index)
{
	if (atomic_get(&initialized) && key_index < KBD_KEY_COUNT) {
		atomic_set(&pending_hits[key_index], 1);
		k_sem_give(&rgb_work_sem);
	}
}

int rgb_set_enabled(bool value)
{
	int ret = -EACCES;

	k_mutex_lock(&rgb_mutex, K_FOREVER);
	if (atomic_get(&initialized)) {
		enabled = value;
		rgb_settings_changed_locked();
		frame_ready = false;
		ret = rgb_update_power_locked();
		k_sem_give(&rgb_work_sem);
	}
	k_mutex_unlock(&rgb_mutex);
	return ret;
}

int rgb_set_brightness(uint8_t value)
{
	int ret = -EACCES;

	k_mutex_lock(&rgb_mutex, K_FOREVER);
	if (atomic_get(&initialized)) {
		brightness = MIN(value, KBD_RGB_BRIGHTNESS_MAX);
		rgb_settings_changed_locked();
		frame_ready = false;
		ret = rgb_update_power_locked();
		k_sem_give(&rgb_work_sem);
	}
	k_mutex_unlock(&rgb_mutex);
	return ret;
}

int rgb_flush_settings(void)
{
	int ret = -EACCES;

	k_mutex_lock(&rgb_mutex, K_FOREVER);
	if (atomic_get(&initialized)) {
		rgb_process_commands_locked();
		ret = rgb_settings_save_locked(true);
	}
	k_mutex_unlock(&rgb_mutex);
	return ret;
}

int rgb_suspend(void)
{
	int ret = -EACCES;

	k_mutex_lock(&rgb_mutex, K_FOREVER);
	if (atomic_get(&initialized)) {
		rgb_process_commands_locked();
		suspended = true;
		rgb_clear_effects_locked();
		rgb_apply_hits_locked();
		frame_ready = false;
		ret = rgb_update_power_locked();
		if (ret == 0 && rgb_power.port == NULL && !output_blank) {
			/* System OFF can follow immediately, before the worker runs again. */
			ret = rgb_blank_locked();
		}
		/* Save the user's enable state, not the temporary sleep blackout. */
		int save_ret = rgb_settings_save_locked(true);

		if (ret == 0) {
			ret = save_ret;
		}
	}
	k_mutex_unlock(&rgb_mutex);
	return ret;
}

int rgb_resume(void)
{
	int ret = -EACCES;

	k_mutex_lock(&rgb_mutex, K_FOREVER);
	if (atomic_get(&initialized)) {
		suspended = false;
		frame_ready = false;
		ret = rgb_update_power_locked();
		k_sem_give(&rgb_work_sem);
	}
	k_mutex_unlock(&rgb_mutex);
	return ret;
}

/* All helpers below require rgb_mutex. Scanning only enqueues commands. */
static void rgb_process_commands_locked(void)
{
	enum rgb_command command;

	while (k_msgq_get(&rgb_commands, &command, K_NO_WAIT) == 0) {
		frame_ready = false;
		switch (command) {
		case RGB_COMMAND_TOGGLE:
			enabled = !enabled;
			break;
		case RGB_COMMAND_COLOR_NEXT:
			color_index = (color_index + 1U) % rgb_color_count(mode);
			if (color_index == RGB_COLOR_RANDOM) {
				/* Random color belongs to a new press, never to an old trail. */
				rgb_clear_effects_locked();
			}
			break;
		case RGB_COMMAND_BRIGHTNESS_UP:
			brightness = MIN((unsigned int)brightness + KBD_RGB_BRIGHTNESS_STEP,
					 KBD_RGB_BRIGHTNESS_MAX);
			break;
		case RGB_COMMAND_BRIGHTNESS_DOWN:
			brightness = brightness > KBD_RGB_BRIGHTNESS_STEP ?
				brightness - KBD_RGB_BRIGHTNESS_STEP : 0U;
			break;
		case RGB_COMMAND_MODE_NEXT:
			mode = (mode + 1U) % RGB_MODE_COUNT;
			if (color_index >= rgb_color_count(mode)) {
				color_index = 0; /* Solid mode has no random color choice. */
			}
			rgb_clear_effects_locked();
			break;
		case RGB_COMMAND_SPEED_UP:
		case RGB_COMMAND_SPEED_DOWN: {
			uint32_t old_duration = rgb_fade_duration_ms();

			if (command == RGB_COMMAND_SPEED_UP && speed + 1U < KBD_RGB_SPEED_COUNT) {
				speed++;
			} else if (command == RGB_COMMAND_SPEED_DOWN && speed > 0U) {
				speed--;
			}
			uint32_t new_duration = rgb_fade_duration_ms();

			/* Preserve fade brightness and ripple radius while changing speed. */
			for (size_t key = 0; key < KBD_KEY_COUNT; key++) {
				fade_remaining_ms[key] =
					(fade_remaining_ms[key] * new_duration + old_duration / 2U) /
					old_duration;
			}
			for (size_t i = 0; i < ARRAY_SIZE(ripples); i++) {
				if (ripples[i].active) {
					ripples[i].age_ms =
						(ripples[i].age_ms * new_duration + old_duration / 2U) /
						old_duration;
				}
			}
			break;
		}
		default:
			break;
		}
	}
	rgb_settings_changed_locked();
}

static struct led_rgb rgb_ripple_pixel_locked(size_t led, uint32_t level,
					     const struct led_rgb *fixed_color)
{
	uint32_t red = 0, green = 0, blue = 0;
	uint32_t width = KBD_RGB_RIPPLE_WIDTH_U * RGB_LAYOUT_UNIT;
	uint32_t range = KBD_RGB_RIPPLE_RANGE_U * RGB_LAYOUT_UNIT;
	uint32_t duration = rgb_ripple_duration_ms();

	for (size_t i = 0; i < ARRAY_SIZE(ripples); i++) {
		const struct rgb_ripple *wave = &ripples[i];

		if (!wave->active) continue;
		uint32_t radius = (uint32_t)wave->age_ms * range / duration;
		uint32_t distance = wave->distance[led];

		if (distance > radius || radius - distance >= width) continue;
		uint32_t strength = (level * (width - (radius - distance)) + width / 2U) / width;
		const struct led_rgb *color = color_index == RGB_COLOR_RANDOM ?
			&wave->color : fixed_color;

		red += (color->r * strength + 127U) / UINT8_MAX;
		green += (color->g * strength + 127U) / UINT8_MAX;
		blue += (color->b * strength + 127U) / UINT8_MAX;
	}
	/* Overlapping rings can blend, but may never exceed the user's brightness. */
	return (struct led_rgb) { .r = MIN(red, level), .g = MIN(green, level),
		.b = MIN(blue, level) };
}

static void rgb_prepare_frame_locked(void)
{
	if (!powered && (rgb_power.port != NULL || output_blank)) {
		frame_ready = false;
		return;
	}

	/* Rebuild even on retry: led_strip_update_rgb() may overwrite its buffer. */
	const struct led_rgb *fixed_color =
		&palette[color_index < ARRAY_SIZE(palette) ? color_index : 0];
	uint32_t duration = rgb_fade_duration_ms();

	prepared_blank = true;
	for (size_t i = 0; i < ARRAY_SIZE(frame); i++) {
		uint32_t level = powered ? brightness : 0U;
		const struct led_rgb *color = fixed_color;

		if (mode == RGB_MODE_KEY_FADE) {
			uint8_t key = rgb_led_to_key[i];

			level = key < KBD_KEY_COUNT ?
				(level * fade_remaining_ms[key] + duration / 2U) / duration : 0U;
			if (color_index == RGB_COLOR_RANDOM && key < KBD_KEY_COUNT) {
				color = &hit_colors[key];
			}
		}
		frame[i] = mode == RGB_MODE_RIPPLE ? rgb_ripple_pixel_locked(i, level, fixed_color) :
			(struct led_rgb) {
				.r = (color->r * level + 127U) / UINT8_MAX,
				.g = (color->g * level + 127U) / UINT8_MAX,
				.b = (color->b * level + 127U) / UINT8_MAX,
			};
		if (frame[i].r || frame[i].g || frame[i].b) {
			prepared_blank = false;
		}
	}
	frame_ready = true;
}

static void rgb_send_frame_locked(void)
{
	/* The cached image is immutable until the synchronous DMA call returns. */
	output_blank = false;
	int ret = led_strip_update_rgb(rgb_strip, frame, ARRAY_SIZE(frame));

	/* The API may overwrite pixels even on failure; always rebuild afterward. */
	frame_ready = false;
	if (ret != 0) {
		LOG_ERR("Failed to update RGB strip, %d", ret);
		return;
	}
	output_blank = prepared_blank;
}

static void rgb_service_locked(bool refresh_due)
{
	rgb_effects_tick_locked();
	rgb_process_commands_locked();
	rgb_apply_hits_locked();
	if (rgb_update_power_locked() != 0 ||
	    (!powered && (rgb_power.port != NULL || output_blank))) {
		frame_ready = false;
		goto save;
	}

	/* A refresh consumes only an already computed image. State changes discard
	 * the stale image instead of transmitting it. DMA finishes before we reuse
	 * the buffer for the following calculation.
	 */
	if (refresh_due && frame_ready) {
		rgb_send_frame_locked();
	}
	if (!frame_ready) {
		rgb_prepare_frame_locked();
	}
save:
	/* Run in the low-priority RGB thread, including when lighting is disabled. */
	(void)rgb_settings_save_locked(false);
}

static void rgb_thread_entry(void *p1, void *p2, void *p3)
{
	ARG_UNUSED(p1);
	ARG_UNUSED(p2);
	ARG_UNUSED(p3);

	/* Wait until main has initialized the driver and optional supply. */
	k_sem_take(&rgb_ready_sem, K_FOREVER);
	LOG_INF("RGB thread started");
	k_mutex_lock(&rgb_mutex, K_FOREVER);
	rgb_service_locked(false);
	k_mutex_unlock(&rgb_mutex);
	int64_t next_refresh_ms = k_uptime_get() + RGB_REFRESH_PERIOD_MS;

	while (true) {
		/* Block while the image is ready. Commands may wake us early to
		 * recalculate it, but sending still waits for the refresh deadline.
		 */
		k_sem_take(&rgb_work_sem, K_TIMEOUT_ABS_MS(next_refresh_ms));
		bool refresh_due = k_uptime_get() >= next_refresh_ms;

		k_mutex_lock(&rgb_mutex, K_FOREVER);
		rgb_service_locked(refresh_due);
		k_mutex_unlock(&rgb_mutex);
		if (refresh_due) {
			/* Skip expired slots after an overrun rather than replaying them. */
			int64_t now_ms = k_uptime_get();

			next_refresh_ms += ((now_ms - next_refresh_ms) / RGB_REFRESH_PERIOD_MS + 1) *
				RGB_REFRESH_PERIOD_MS;
		}
	}
}

K_THREAD_DEFINE(rgb_thread_id,
		KBD_RGB_THREAD_STACK_SIZE,
		rgb_thread_entry,
		NULL, NULL, NULL,
		KBD_RGB_THREAD_PRIORITY,
		0,
		0);

#endif /* KBD_RGB_ENABLE */
