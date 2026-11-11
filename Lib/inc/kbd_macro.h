#ifndef KBD_MACRO_H
#define KBD_MACRO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <kbd_define.h>

#define KBD_MACRO_SLOT_COUNT 4U
#define KBD_MACRO_KEYS_PER_FRAME 8U
#define KBD_MACRO_MAX_FRAMES 128U

/* Each frame replaces the complete macro-owned key set, not the physical set.
 * at_ms is an absolute offset from macro start, independent of TX completion.
 * Scan scheduling can delay observation; it must never shift later deadlines.
 * Use one frame for simultaneous keys, strictly increasing offsets, and an
 * empty final frame. Codes use keymap.h bitmap positions, NOT HID usages.
 */
struct kbd_macro_frame {
	uint32_t at_ms;
	uint8_t key_count;
	uint16_t keys[KBD_MACRO_KEYS_PER_FRAME];
};

struct kbd_macro_program {
	const struct kbd_macro_frame *frames;
	size_t frame_count;
};

const struct kbd_macro_program *kbd_macro_program_get(uint8_t id);

/* All runtime APIs are scan-thread only. No timers, threads or allocation.
 * Disabling forgets the old session; its queued reports must be invalidated
 * by the report/transport owner. Cancel stops generating macro frames; already
 * queued states precede a physical-only release in the current session.
 */
void kbd_macro_set_enabled(bool enabled);
bool kbd_macro_start(uint8_t id, uint64_t now_ms);
void kbd_macro_cancel(void);
bool kbd_macro_active(void);

/* Advance ONE due frame. The scan owner must capture its merged snapshot before
 * calling again. Loop until false to preserve every overdue press/release.
 * No send/accept/drain event participates in scheduling these frames.
 */
bool kbd_macro_next_frame(uint64_t now_ms);
/* Merge the current macro state into a physical-only NKRO report at capture
 * time, never into an old queued report when transmitting it.
 * ordinary_key_limit=0 means NKRO; BLE uses 6. If the union exceeds that
 * limit, cancel the macro and leave the physical report untouched.
 */
void kbd_macro_apply(uint8_t report[KBD_HID_KEYBOARD_REPORT_BYTES],
		     uint8_t ordinary_key_limit);
/* Call when BOTH the snapshot queue and transport have drained. This only
 * retires a finished/cancelled macro and allows restart/sleep; it cannot
 * advance a frame or change any frame deadline.
 */
void kbd_macro_report_drained(void);

#endif
