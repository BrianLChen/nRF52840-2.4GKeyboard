#ifndef KEYMAP_H
#define KEYMAP_H

#include <stdbool.h>
#include <stdint.h>

#include <kbd_define.h>

#define KBD_KEY_NONE 0xffff
#define KBD_KEY_FN 0xfffe
#define KBD_KEY_PAIRING 0xfffd
#define KBD_KEY_DEVICE_SWITCH 0xfffc
#define KBD_KEY_MACRO_0 0xff00
#define KBD_KEY_MACRO_1 0xff01
#define KBD_KEY_MACRO_2 0xff02
#define KBD_KEY_MACRO_3 0xff03
#define KBD_KEY_MACRO_CANCEL 0xff04
#define KBD_KEY_RGB_TOGGLE 0xfe00
#define KBD_KEY_RGB_COLOR_NEXT 0xfe01
#define KBD_KEY_RGB_BRIGHTNESS_UP 0xfe02
#define KBD_KEY_RGB_BRIGHTNESS_DOWN 0xfe03
#define KBD_KEY_RGB_MODE_NEXT 0xfe04
#define KBD_KEY_RGB_SPEED_UP 0xfe05
#define KBD_KEY_RGB_SPEED_DOWN 0xfe06
#define KBD_KEYMAP_LAYER_COUNT 2

enum kbd_knob_direction {
	KBD_KNOB_CW,
	KBD_KNOB_CCW,
	KBD_KNOB_DIRECTION_COUNT,
};

/* Internal actions, never encoded as host HID usages. May be combined. */
enum kbd_keymap_action {
	KBD_ACTION_NONE = 0,
	KBD_ACTION_PAIRING = 1U << 0,
	KBD_ACTION_DEVICE_SWITCH = 1U << 1,
	KBD_ACTION_MACRO_0 = 1U << 2,
	KBD_ACTION_MACRO_1 = 1U << 3,
	KBD_ACTION_MACRO_2 = 1U << 4,
	KBD_ACTION_MACRO_3 = 1U << 5,
	KBD_ACTION_MACRO_CANCEL = 1U << 6,
};

/* Separate from BLE/macro actions; color, effect and speed controls are distinct. */
enum kbd_keymap_rgb_action {
	KBD_RGB_ACTION_TOGGLE = 1U << 0,
	KBD_RGB_ACTION_COLOR_NEXT = 1U << 1,
	KBD_RGB_ACTION_BRIGHTNESS_UP = 1U << 2,
	KBD_RGB_ACTION_BRIGHTNESS_DOWN = 1U << 3,
	KBD_RGB_ACTION_MODE_NEXT = 1U << 4,
	KBD_RGB_ACTION_SPEED_UP = 1U << 5,
	KBD_RGB_ACTION_SPEED_DOWN = 1U << 6,
};

enum kbd_key_code {
	MODIFIER_LEFT_CTRL = 0 + 8,
	MODIFIER_LEFT_SHIFT = 1 + 8,
	MODIFIER_LEFT_ALT = 2 + 8,
	MODIFIER_LEFT_UI = 3 + 8,
	MODIFIER_RIGHT_CTRL = 4 + 8,
	MODIFIER_RIGHT_SHIFT = 5 + 8,
	MODIFIER_RIGHT_ALT = 6 + 8,
	MODIFIER_RIGHT_UI = 7 + 8,

	KEYBOARD_RESERVED = 0 + 16,
	KEYBOARD_ERROR_ROLL_OVER = 1 + 16,
	KEYBOARD_POST_FAIL = 2 + 16,
	KEYBOARD_ERROR_UNDEFINED = 3 + 16,
	KEYBOARD_A = 4 + 16,
	KEYBOARD_B = 5 + 16,
	KEYBOARD_C = 6 + 16,
	KEYBOARD_D = 7 + 16,
	KEYBOARD_E = 8 + 16,
	KEYBOARD_F = 9 + 16,
	KEYBOARD_G = 10 + 16,
	KEYBOARD_H = 11 + 16,
	KEYBOARD_I = 12 + 16,
	KEYBOARD_J = 13 + 16,
	KEYBOARD_K = 14 + 16,
	KEYBOARD_L = 15 + 16,
	KEYBOARD_M = 16 + 16,
	KEYBOARD_N = 17 + 16,
	KEYBOARD_O = 18 + 16,
	KEYBOARD_P = 19 + 16,
	KEYBOARD_Q = 20 + 16,
	KEYBOARD_R = 21 + 16,
	KEYBOARD_S = 22 + 16,
	KEYBOARD_T = 23 + 16,
	KEYBOARD_U = 24 + 16,
	KEYBOARD_V = 25 + 16,
	KEYBOARD_W = 26 + 16,
	KEYBOARD_X = 27 + 16,
	KEYBOARD_Y = 28 + 16,
	KEYBOARD_Z = 29 + 16,
	KEYBOARD_1 = 30 + 16,
	KEYBOARD_2 = 31 + 16,
	KEYBOARD_3 = 32 + 16,
	KEYBOARD_4 = 33 + 16,
	KEYBOARD_5 = 34 + 16,
	KEYBOARD_6 = 35 + 16,
	KEYBOARD_7 = 36 + 16,
	KEYBOARD_8 = 37 + 16,
	KEYBOARD_9 = 38 + 16,
	KEYBOARD_0 = 39 + 16,
	KEYBOARD_ENTER = 40 + 16,
	KEYBOARD_ESCAPE = 41 + 16,
	KEYBOARD_BACKSPACE = 42 + 16,
	KEYBOARD_TAB = 43 + 16,
	KEYBOARD_SPACEBAR = 44 + 16,
	KEYBOARD_MINUS = 45 + 16,
	KEYBOARD_PLUS = 46 + 16,
	KEYBOARD_OPEN_BRACKET = 47 + 16,
	KEYBOARD_CLOSE_BRACKET = 48 + 16,
	KEYBOARD_BACKSLASH = 49 + 16,
	KEYBOARD_NONE_US = 50 + 16,
	KEYBOARD_SEMI_COLON = 51 + 16,
	KEYBOARD_QUOTE = 52 + 16,
	KEYBOARD_TILDE = 53 + 16,
	KEYBOARD_COMMA = 54 + 16,
	KEYBOARD_PERIOD = 55 + 16,
	KEYBOARD_SLASH = 56 + 16,
	KEYBOARD_CAPS_LOCK = 57 + 16,
	KEYBOARD_F1 = 58 + 16,
	KEYBOARD_F2 = 59 + 16,
	KEYBOARD_F3 = 60 + 16,
	KEYBOARD_F4 = 61 + 16,
	KEYBOARD_F5 = 62 + 16,
	KEYBOARD_F6 = 63 + 16,
	KEYBOARD_F7 = 64 + 16,
	KEYBOARD_F8 = 65 + 16,
	KEYBOARD_F9 = 66 + 16,
	KEYBOARD_F10 = 67 + 16,
	KEYBOARD_F11 = 68 + 16,
	KEYBOARD_F12 = 69 + 16,
	KEYBOARD_PRINTSCREEN = 70 + 16,
	KEYBOARD_SCROLL_LOCK = 71 + 16,
	KEYBOARD_PAUSE = 72 + 16,
	KEYBOARD_INSERT = 73 + 16,
	KEYBOARD_HOME = 74 + 16,
	KEYBOARD_PAGEUP = 75 + 16,
	KEYBOARD_DELETE = 76 + 16,
	KEYBOARD_END = 77 + 16,
	KEYBOARD_PAGEDOWN = 78 + 16,
	KEYBOARD_RIGHT = 79 + 16,
	KEYBOARD_LEFT = 80 + 16,
	KEYBOARD_DOWN = 81 + 16,
	KEYBOARD_UP = 82 + 16,

	CONSUMER_VOLUME_INCREASE = 136,
	CONSUMER_VOLUME_DECREASE = 137,
	CONSUMER_MUTE = 138,
	CONSUMER_PLAY_PAUSE = 139,
	CONSUMER_STOP = 140,
	CONSUMER_NEXT_TRACK = 141,
	CONSUMER_PREVIOUS_TRACK = 142,
	CONSUMER_AL_CALCULATOR = 143,
};

void keymap_init(void);
bool keymap_is_fn_key(uint16_t key_index);
uint16_t keymap_get_code(uint8_t layer, uint16_t key_index);
/* Consumer keycode or KBD_KEY_NONE; independent of the physical key table. */
uint16_t keymap_get_knob_code(uint8_t layer, enum kbd_knob_direction direction);
uint8_t keymap_get_active_layer(void);
/* Call once after debounce, before building reports, from the scan thread. */
uint8_t keymap_update_actions(void);
/* Drain RGB presses after keymap_update_actions(), from the same scan thread. */
uint8_t keymap_take_rgb_actions(void);
/* Drain physical rising edges, including Fn/internal keys, from the scan thread. */
void keymap_take_rgb_presses(uint8_t presses[KBD_MATRIX_SCAN_BYTES]);
/* A function press stays consumed until physical release, even if Fn changes. */
bool keymap_is_action_key(uint16_t key_index);

#endif /* KEYMAP_H */
