#ifndef RGB_LAYOUT_H
#define RGB_LAYOUT_H

#include <stdint.h>
#include <stddef.h>

/* Physical positions use 1/8 of a key unit, without floating-point math. */
#define RGB_LAYOUT_UNIT 8U
struct rgb_position {
	uint8_t x;
	uint8_t y;
};

/* Electrical LED order from 灯光走向.png, mapped to immutable scan positions.
 * Esc starts the chain. Each following row reverses direction. The image's
 * top-right Insert position is scan 80 (currently assigned PrtSc in keymap).
 * Space (scan 32) owns three consecutive LEDs; knob/reserved bits have none.
 */
static const uint8_t rgb_led_to_key[] = {
	/* LEDs 0..14: Esc -> top-right key. */
	6, 16, 17, 26, 27, 37, 47, 48, 59, 60, 66, 67, 68, 79, 80,
	/* LEDs 15..30: PgUp -> tilde. */
	81, 78, 69, 65, 61, 58, 49, 46, 38, 36, 28, 25, 18, 15, 7, 5,
	/* LEDs 31..46: Tab -> PgDn. */
	4, 8, 14, 19, 24, 29, 35, 39, 45, 50, 57, 62, 64, 70, 77, 82,
	/* LEDs 47..59: Enter -> Caps Lock. */
	71, 63, 56, 51, 44, 40, 34, 30, 23, 20, 13, 9, 3,
	/* LEDs 60..72: left Shift -> Up. */
	2, 10, 12, 21, 22, 31, 33, 41, 43, 52, 55, 72, 76,
	/* LEDs 73..85: Right -> left Ctrl; Space is LEDs 80,81,82. */
	83, 75, 74, 73, 54, 53, 42, 32, 32, 32, 11, 1, 0,
};

/* Key centers from the keyboard configuration tool's physical layout. */
static const struct rgb_position rgb_key_positions[] = {
	[0] = {5, 48},
	[1] = {15, 48},
	[2] = {9, 40},
	[3] = {7, 32},
	[4] = {6, 24},
	[5] = {4, 16},
	[6] = {4, 4},
	[7] = {12, 16},
	[8] = {16, 24},
	[9] = {18, 32},
	[10] = {22, 40},
	[11] = {25, 48},
	[12] = {30, 40},
	[13] = {26, 32},
	[14] = {24, 24},
	[15] = {20, 16},
	[16] = {20, 4},
	[17] = {28, 4},
	[18] = {28, 16},
	[19] = {32, 24},
	[20] = {34, 32},
	[21] = {38, 40},
	[22] = {46, 40},
	[23] = {42, 32},
	[24] = {40, 24},
	[25] = {36, 16},
	[26] = {36, 4},
	[27] = {44, 4},
	[28] = {44, 16},
	[29] = {48, 24},
	[30] = {50, 32},
	[31] = {54, 40},
	[32] = {55, 48},
	[33] = {62, 40},
	[34] = {58, 32},
	[35] = {56, 24},
	[36] = {52, 16},
	[37] = {56, 4},
	[38] = {60, 16},
	[39] = {64, 24},
	[40] = {66, 32},
	[41] = {70, 40},
	[42] = {84, 48},
	[43] = {78, 40},
	[44] = {74, 32},
	[45] = {72, 24},
	[46] = {68, 16},
	[47] = {64, 4},
	[48] = {72, 4},
	[49] = {76, 16},
	[50] = {80, 24},
	[51] = {82, 32},
	[52] = {86, 40},
	[53] = {92, 48},
	[54] = {100, 48},
	[55] = {94, 40},
	[56] = {90, 32},
	[57] = {88, 24},
	[58] = {84, 16},
	[59] = {80, 4},
	[60] = {92, 4},
	[61] = {92, 16},
	[62] = {96, 24},
	[63] = {98, 32},
	[64] = {104, 24},
	[65] = {100, 16},
	[66] = {100, 4},
	[67] = {108, 4},
	[68] = {116, 4},
	[69] = {112, 16},
	[70] = {114, 24},
	[71] = {111, 32},
	[72] = {109, 40},
	[73] = {108, 48},
	[74] = {118, 48},
	[75] = {126, 48},
	[76] = {126, 40},
	[77] = {126, 24},
	[78] = {126, 16},
	[79] = {126, 4},
	[80] = {134, 4},
	[81] = {134, 16},
	[82] = {134, 24},
	[83] = {134, 48},
};

static inline struct rgb_position rgb_led_position(size_t led)
{
	struct rgb_position position = rgb_key_positions[rgb_led_to_key[led]];

	/* Approximate the three Space LEDs as center +/- 2u, in chain order.
	 * Reactive fade still treats them as one key; ripples use these positions.
	 */
	if (led >= 80U && led <= 82U) {
		position.x = (int)position.x + (81 - (int)led) * 2 * (int)RGB_LAYOUT_UNIT;
	}
	return position;
}

#endif /* RGB_LAYOUT_H */
