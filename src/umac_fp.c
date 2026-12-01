/*
 * umac (Mac Plus emulator) port for feature phones.
 * Platform glue: ROM and disk loading, LCD output and keypad input.
 *
 * Copyright 2026 FP_Macintosh contributors, GPL-3.0 (see LICENSE).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "syscode.h"
#include "umac.h"
#include "rom.h"
#include "machw.h"
#include "keymap.h"

#define SCR_W 320
#define SCR_H 240

#if DISP_WIDTH < SCR_W || DISP_HEIGHT < SCR_H
#error "the Mac screen must be at least as big as the phone screen"
#endif
#if DISP_WIDTH == SCR_W * 2 && DISP_HEIGHT == SCR_H * 2
#define HAVE_FIT_VIEW 1
#else
#define HAVE_FIT_VIEW 0
#endif

#define FB_BYTES (DISP_WIDTH * DISP_HEIGHT / 8)
#define FB_ROW (DISP_WIDTH / 8)

/* Mac low memory global "Mouse": the cursor position, v then h */
#define MAC_MOUSE_V 0x830
#define MAC_MOUSE_H 0x832

int umac_kbd_busy(void);

/* ---------------- files ---------------- */

static void *load_file(const char *name, long *size, long max) {
	FILE *f = fopen(name, "rb");
	uint8_t *p;
	long len, pos = 0, next = 1 << 20;
	if (!f) {
		fprintf(stderr, "!!! can't open %s\n", name);
		return NULL;
	}
	fseek(f, 0, SEEK_END);
	len = ftell(f);
	fseek(f, 0, SEEK_SET);
	if (len <= 0 || len > max) {
		fprintf(stderr, "!!! %s: bad size %ld (max %ld)\n", name, len, max);
		fclose(f);
		return NULL;
	}
	p = malloc(len);
	if (!p) {
		fprintf(stderr, "!!! %s: not enough memory for %ld bytes\n", name, len);
		fclose(f);
		return NULL;
	}
	printf("loading %s, %ld KB\n", name, len >> 10);
	while (pos < len) {
		long n = len - pos, r;
		if (n > 64 << 10) n = 64 << 10;
		r = fread(p + pos, 1, n, f);
		if (r <= 0) break;
		pos += r;
		if (pos >= next) {
			printf("  %ld KB\n", pos >> 10);
			next += 1 << 20;
		}
	}
	fclose(f);
	if (pos != len) {
		fprintf(stderr, "!!! %s: read %ld of %ld bytes\n", name, pos, len);
		free(p);
		return NULL;
	}
	*size = len;
	return p;
}

static uint32_t get_be32(const uint8_t *p) {
	return p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3];
}

/* Disk Copy 4.2 images (common for old Mac floppies) have an 84-byte
 * header before the raw data, umac wants the raw data only. */
static void strip_dc42(uint8_t **data, long *size) {
	uint8_t *p = *data;
	uint32_t n;
	if (*size < 84 || p[0x52] != 1 || p[0x53] != 0) return;
	n = get_be32(p + 0x40);
	if (n == 0 || 84 + (long)n > *size) return;
	if (p[84] != 'L' || p[85] != 'K') return;
	printf("Disk Copy 4.2 image, %u KB of data\n", (unsigned)(n >> 10));
	memmove(p, p + 84, n);
	*size = n;
}

/* ---------------- display ---------------- */

static void *framebuf_mem;
static uint16_t *framebuf;
static uint8_t fb_prev[FB_BYTES];
static int view_fit = HAVE_FIT_VIEW;
static int view_x0 = -1, view_y0 = -1, view_prev_fit = -1;

void lcd_appinit(void) {
	struct sys_display *disp = &sys_data.display;
	if (disp->w1 < disp->h1)
		printf("umac: portrait screen, use --rotate 1 or 3\n");
	disp->w2 = SCR_W;
	disp->h2 = SCR_H;
}

static void framebuf_init(void) {
	uint8_t *p = malloc(SCR_W * SCR_H * 2 + 31);
	if (!p) {
		fprintf(stderr, "!!! framebuf malloc failed\n");
		exit(1);
	}
	framebuf_mem = p;
	p += -(intptr_t)p & 31;
	memset(p, 0xff, SCR_W * SCR_H * 2);
	framebuf = (uint16_t*)p;
	sys_framebuffer(framebuf);
	sys_start();
}

#if HAVE_FIT_VIEW
/* black pixels in each 2-pixel group of a byte, MSB group first,
 * 3 bits per group so that two rows can be added */
static uint16_t pairs_cnt[256];
/* 0..4 black pixels out of 2x2 */
static const uint16_t gray[8] = { 0xffff, 0xc618, 0x8410, 0x4208, 0x0000 };

static void fit_init(void) {
	int b, i;
	for (b = 0; b < 256; b++) {
		unsigned c = 0;
		for (i = 0; i < 4; i++) {
			unsigned g = b >> (6 - i * 2) & 3;
			c |= ((g & 1) + (g >> 1)) << (9 - i * 3);
		}
		pairs_cnt[b] = c;
	}
}

/* 2:1 with 2x2 averaging, the Mac text stays readable in 5 grays */
static void draw_fit(const uint8_t *fb) {
	uint16_t *d = framebuf;
	int y, i;
	for (y = 0; y < SCR_H; y++, fb += FB_ROW * 2) {
		const uint8_t *r0 = fb, *r1 = fb + FB_ROW;
		for (i = 0; i < FB_ROW; i++, d += 4) {
			unsigned c = pairs_cnt[r0[i]] + pairs_cnt[r1[i]];
			d[0] = gray[c >> 9 & 7];
			d[1] = gray[c >> 6 & 7];
			d[2] = gray[c >> 3 & 7];
			d[3] = gray[c & 7];
		}
	}
}
#endif

/* 1:1, a window of the phone screen size around the cursor */
static void zoom_origin(int *px0, int *py0) {
	int v = (int16_t)RAM_RD16(MAC_MOUSE_V);
	int h = (int16_t)RAM_RD16(MAC_MOUSE_H);
	int x0 = h - SCR_W / 2, y0 = v - SCR_H / 2;
	if (x0 > DISP_WIDTH - SCR_W) x0 = DISP_WIDTH - SCR_W;
	if (y0 > DISP_HEIGHT - SCR_H) y0 = DISP_HEIGHT - SCR_H;
	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	*px0 = x0; *py0 = y0;
}

static void draw_zoom(const uint8_t *fb, int x0, int y0) {
	uint16_t *d = framebuf;
	int x, y;
	fb += y0 * FB_ROW;
	for (y = 0; y < SCR_H; y++, fb += FB_ROW) {
		for (x = 0; x < SCR_W; x++) {
			unsigned px = x0 + x;
			*d++ = fb[px >> 3] >> (7 - (px & 7)) & 1 ? 0x0000 : 0xffff;
		}
	}
}

/* ---------------- input ---------------- */

#define X(num, name) KEYPAD_##name = num,
enum { KEYPAD_ENUM(X) };
#undef X

/* app actions */
enum {
	A_KEY = 0x100,		/* | Mac key code */
	A_CMD_KEY = 0x200,	/* | Mac key code, sent with Command */
	A_MOUSE_DIRS = 0x400,	/* | direction bits */
	A_BTN = 0x800, A_LOCK, A_DCLICK, A_MODE, A_VIEW, A_EXIT
};

#define POWER_FLAG 0x40

/* keypad rotation (from --rotate S,K), applied only to directions */
static unsigned key_rot;

void keytrn_init(void) {
	uint8_t keymap[64];
	uint8_t rotate = sys_data.rotate;
	int i;
	/* sys_getkeymap() also turns the digit keys, digits must stay
	 * digits here: get the unrotated map */
	key_rot = rotate >> 4 & 3;
	sys_data.rotate = rotate & 0x0f;
	sys_getkeymap(keymap);
	sys_data.rotate = rotate;
	/* pass through the phone key codes, the mapping depends on the mode */
	for (i = 0; i < 64; i++) {
		unsigned a = keymap[i];
		if (a >= 64) a = 0;
		sys_data.keytrn[0][i] = a;
		sys_data.keytrn[1][i] = a ? a | POWER_FLAG : 0;
	}
}

/* direction bits: 1 = up, 2 = down, 4 = left, 8 = right */
static unsigned turn_dirs(unsigned m) {
	static const uint8_t turn[4][4] = {
		{ 1, 2, 4, 8 }, { 8, 4, 1, 2 }, { 2, 1, 8, 4 }, { 4, 8, 2, 1 }
	};
	unsigned r = 0, i;
	for (i = 0; i < 4; i++)
		if (m >> i & 1) r |= turn[key_rot][i];
	return r;
}

static unsigned dir_of_key(unsigned k) {
	switch (k) {
	case KEYPAD_UP: return 1;
	case KEYPAD_DOWN: return 2;
	case KEYPAD_LEFT: return 4;
	case KEYPAD_RIGHT: return 8;
	}
	return 0;
}

static int mode_kbd = 0; /* 0 = mouse mode, 1 = keyboard mode */

static const uint8_t mac_digits[10] = {
	MKC_0, MKC_1, MKC_2, MKC_3, MKC_4, MKC_5, MKC_6, MKC_7, MKC_8, MKC_9
};

static unsigned map_key(unsigned k) {
	unsigned d;
	if (k & POWER_FLAG) {
		k &= ~POWER_FLAG;
		switch (k) {
		case KEYPAD_DIAL: return A_EXIT;
		case KEYPAD_HASH: return A_VIEW;
		case KEYPAD_CENTER: return A_KEY | MKC_Space;
		case KEYPAD_LSOFT: return A_CMD_KEY | MKC_Q;
		case KEYPAD_RSOFT: return A_CMD_KEY | MKC_W;
		}
		return 0;
	}
	switch (k) {
	case KEYPAD_STAR: return A_MODE;
	case KEYPAD_LSOFT: return A_KEY | MKC_Return;
	case KEYPAD_RSOFT: return A_CMD_KEY | MKC_Period;
	case KEYPAD_DIAL: return A_KEY | MKC_Tab;
	}
	/* the D-pad moves the pointer in both modes */
	d = dir_of_key(k);
	if (d) return A_MOUSE_DIRS | turn_dirs(d);
	if (!mode_kbd) {
		/* digits are laid out on the phone, turn them like the D-pad */
		static const uint8_t num_dirs[9] = {
			1|4, 1, 1|8, 4, 0, 8, 2|4, 2, 2|8 };
		if (k >= KEYPAD_1 && k <= KEYPAD_9) d = num_dirs[k - KEYPAD_1];
		if (d) return A_MOUSE_DIRS | turn_dirs(d);
		switch (k) {
		case KEYPAD_CENTER: return A_BTN;
		case KEYPAD_5: return A_LOCK;
		case KEYPAD_0: return A_DCLICK;
		case KEYPAD_HASH: return A_VIEW;
		}
	} else {
		if (k >= KEYPAD_0 && k <= KEYPAD_9)
			return A_KEY | mac_digits[k - KEYPAD_0];
		switch (k) {
		case KEYPAD_CENTER: return A_BTN;
		case KEYPAD_HASH: return A_KEY | MKC_BackSpace;
		}
	}
	return 0;
}

/* The Mac reads one key event per keyboard poll, so events wait here
 * until umac has passed the previous one on. */
#define KQ_SIZE 32
static uint8_t kq[KQ_SIZE];
static unsigned kq_head, kq_tail;

static void kq_put(unsigned mkc, int down) {
	unsigned next = (kq_tail + 1) % KQ_SIZE;
	if (next == kq_head) return;
	kq[kq_tail] = (mkc << 1 | 1) | (down ? 0 : 0x80);
	kq_tail = next;
}

static void kq_feed(void) {
	unsigned c;
	if (kq_head == kq_tail || umac_kbd_busy()) return;
	c = kq[kq_head];
	kq_head = (kq_head + 1) % KQ_SIZE;
	umac_kbd_event(c & 0x7f, !(c & 0x80));
}

static int app_quit;
static uint32_t flash_until;
static int ind_dirty = 1;

static int btn_lock;
/* Mode indicator in the top right corner: blue = keyboard mode,
 * yellow = mouse mode, red = button locked down, white = key pressed. */
#define IND_SIZE 6
static void draw_indicator(void) {
	uint16_t c = btn_lock ? 0xf800 : mode_kbd ? 0x001f : 0xffe0, *p;
	int x, y;
	if ((int32_t)(flash_until - sys_timer_ms()) > 0) c = 0xffff;
	p = framebuf + SCR_W - IND_SIZE - 1;
	for (y = 0; y < IND_SIZE; y++, p += SCR_W)
		for (x = 0; x < IND_SIZE; x++) p[x] = c;
}

static int mouse_cnt[4];
static unsigned mouse_speed;
static int btn_held;
/* double click: press, release, press, release, 3 ticks each */
static int dclick_step;
static uint32_t exit_timer;
/* what each phone key is doing now, to release the same thing */
static uint16_t key_action[128];

static void do_action(unsigned a, int down) {
	if (a == 0) return;
	if (a & A_MOUSE_DIRS) {
		unsigned i;
		for (i = 0; i < 4; i++)
			if (a >> i & 1) mouse_cnt[i] += down ? 1 : -1;
		if (!(mouse_cnt[0] | mouse_cnt[1] | mouse_cnt[2] | mouse_cnt[3]))
			mouse_speed = 0;
		return;
	}
	if (a & A_CMD_KEY) {
		if (down) {
			kq_put(MKC_Command, 1);
			kq_put(a & 0xff, 1);
			kq_put(a & 0xff, 0);
			kq_put(MKC_Command, 0);
		}
		return;
	}
	if (a & A_KEY) {
		kq_put(a & 0xff, down);
		return;
	}
	switch (a) {
	case A_BTN:
		btn_held = down;
		/* a click while locked lets the button go, like releasing it */
		if (down && btn_lock) btn_lock = 0, ind_dirty = 1;
		break;
	case A_LOCK:
		/* the Mac menus stay open only while the button is down:
		 * 5 presses it and keeps it down, 5 again lets it go */
		if (down) {
			btn_lock ^= 1;
			ind_dirty = 1;
			printf("umac: button %s\n", btn_lock ? "locked" : "released");
		}
		break;
	case A_DCLICK:
		if (down && !dclick_step) dclick_step = 1;
		break;
	case A_MODE:
		if (down) {
			mode_kbd ^= 1;
			ind_dirty = 1;
			printf("umac: %s mode\n", mode_kbd ? "keyboard" : "mouse");
		}
		break;
	case A_VIEW:
		if (down && HAVE_FIT_VIEW) {
			view_fit ^= 1;
			printf("umac: %s view\n", view_fit ? "full screen" : "zoom");
		}
		break;
	case A_EXIT:
		exit_timer = down ? sys_timer_ms() | 1 : 0;
		break;
	}
}

/* every 16 ms */
static void mouse_step(void) {
	int dx = 0, dy = 0, v, btn;
	if (mouse_cnt[0] | mouse_cnt[1] | mouse_cnt[2] | mouse_cnt[3]) {
		if (mouse_speed < 24) mouse_speed++;
		/* phone pixels, in the full screen view a Mac pixel is half of it */
		v = 1 + mouse_speed / 3;
		if (view_fit) v *= 2;
		if (mouse_cnt[0] > 0) dy -= v;
		if (mouse_cnt[1] > 0) dy += v;
		if (mouse_cnt[2] > 0) dx -= v;
		if (mouse_cnt[3] > 0) dx += v;
	}
	btn = btn_held | btn_lock;
	if (dclick_step) {
		/* steps 1-3 and 7-9 pressed, 4-6 and 10-12 released */
		btn = ((dclick_step - 1) / 3 & 1) == 0;
		if (++dclick_step > 12) dclick_step = 0;
	}
	/* umac: positive dy is up */
	umac_mouse(dx, -dy, btn);
}

static void input_poll(void) {
	for (;;) {
		int key, event = sys_event(&key);
		if (event == EVENT_END) break;
		if (event == EVENT_QUIT) { app_quit = 1; break; }
		if (key <= 0 || key >= 128) continue;
		if (event == EVENT_KEYDOWN) {
			unsigned a = map_key(key);
			key_action[key] = a;
			printf("key 0x%02x -> 0x%03x\n", key, a);
			flash_until = sys_timer_ms() + 150;
			ind_dirty = 1;
			do_action(a, 1);
		} else if (event == EVENT_KEYUP) {
			do_action(key_action[key], 0);
			key_action[key] = 0;
			/* the power modifier may be released first */
			key ^= POWER_FLAG;
			if (key_action[key]) {
				do_action(key_action[key], 0);
				key_action[key] = 0;
			}
		}
	}
	if (exit_timer && sys_timer_ms() - exit_timer > 1000)
		app_quit = 1;
}

/* ---------------- main ---------------- */

/* The compiler vectorizes the emulator code with NEON, make sure
 * VFP/NEON is enabled (this file itself is built with -mfpu=none). */
static void enable_neon(void) {
	uint32_t v;
	__asm__ __volatile__("mrc p15, 0, %0, c1, c0, 2" : "=r"(v));
	v |= 0xf << 20; /* cp10, cp11: full access */
	v &= ~(3u << 30); /* allow Advanced SIMD and D16-D31 */
	__asm__ __volatile__("mcr p15, 0, %0, c1, c0, 2\n\tisb" :: "r"(v));
	__asm__ __volatile__(".fpu neon\n\tvmsr fpexc, %0" :: "r"(1u << 30));
}

static void redraw(void) {
	const uint8_t *fb = ram_get_base() + umac_get_fb_offset();
	int x0 = 0, y0 = 0, changed;
	if (!view_fit) zoom_origin(&x0, &y0);
	changed = view_fit != view_prev_fit ||
			(!view_fit && (x0 != view_x0 || y0 != view_y0)) ||
			memcmp(fb_prev, fb, FB_BYTES);
	if (!changed && !ind_dirty) return;
	sys_wait_refresh();
	if (changed) {
		memcpy(fb_prev, fb, FB_BYTES);
		view_prev_fit = view_fit;
		view_x0 = x0; view_y0 = y0;
#if HAVE_FIT_VIEW
		if (view_fit) draw_fit(fb);
		else
#endif
		draw_zoom(fb, x0, y0);
	}
	ind_dirty = 0;
	draw_indicator();
	sys_start_refresh();
}

int main(int argc, char **argv) {
	const char *rom_name = "rom.bin", *disk_name = "disk.img";
	uint8_t *ram, *rom, *disk;
	long rom_size, disk_size;
	disc_descr_t discs[DISC_NUM_DRIVES];
	uint32_t now, t_input, t_lcd, t_stat, us_vsync, us_1hz;
	unsigned loops = 0;

	enable_neon();
	if (argc > 1 && !strcmp(argv[1], "--kbd")) {
		mode_kbd = 1;
		argc--; argv++;
	}
	if (argc > 1) rom_name = argv[1];
	if (argc > 2) disk_name = argv[2];
	printf("umac: Mac Plus, %d KB RAM, screen %dx%d\n",
			UMAC_MEMSIZE, DISP_WIDTH, DISP_HEIGHT);

	rom = load_file(rom_name, &rom_size, 1 << 20);
	if (!rom) return 1;
	if (rom_size < ROM_SIZE || get_be32(rom) != 0x4d1f8172) {
		fprintf(stderr, "!!! %s is not a Mac Plus v3 ROM (checksum 4d1f8172)\n",
				rom_name);
		return 1;
	}
	if (rom_patch(rom)) {
		fprintf(stderr, "!!! failed to patch the ROM\n");
		return 1;
	}

	ram = malloc(RAM_SIZE);
	if (!ram) {
		fprintf(stderr, "!!! not enough memory for the Mac RAM\n");
		return 1;
	}
	memset(ram, 0, RAM_SIZE);

	disk = load_file(disk_name, &disk_size, 48 << 20);
	if (!disk) return 1;
	strip_dc42(&disk, &disk_size);
	if (disk[0] != 'L' || disk[1] != 'K')
		printf("umac: %s has no boot blocks ('LK'), it may not boot\n",
				disk_name);
	/* changes stay in the phone's memory and are lost on exit */
	memset(discs, 0, sizeof(discs));
	discs[0].base = disk;
	discs[0].size = disk_size;

#if HAVE_FIT_VIEW
	fit_init();
#endif
	framebuf_init();
	umac_init(ram, rom, discs);

	now = sys_timer_ms();
	t_input = t_lcd = t_stat = now;
	us_vsync = us_1hz = now * 1000;
	while (!app_quit) {
		if (umac_loop()) {
			fprintf(stderr, "!!! umac stopped\n");
			break;
		}
		loops++;
		kq_feed();
		now = sys_timer_ms();
		/* the Mac clock follows the real time, even if the
		 * emulation is slower than a real Mac */
		if ((int32_t)(now * 1000 - us_vsync) >= 16667) {
			umac_vsync_event();
			us_vsync += 16667;
			if ((int32_t)(now * 1000 - us_vsync) > 100000)
				us_vsync = now * 1000;
		}
		if ((int32_t)(now * 1000 - us_1hz) >= 1000000) {
			umac_1hz_event();
			us_1hz += 1000000;
		}
		if (now - t_input >= 16) {
			t_input = now;
			input_poll();
			mouse_step();
		}
		if (flash_until && (int32_t)(flash_until - now) <= 0)
			flash_until = 0, ind_dirty = 1;
		if (now - t_lcd >= 40) {
			t_lcd = now;
			redraw();
		}
		if (now - t_stat >= 10000) {
			/* each umac_loop() is 5 ms of a real Mac Plus */
			printf("umac: speed %u%% of a Mac Plus\n",
					loops * 5 * 100 / (now - t_stat));
			t_stat = now;
			loops = 0;
		}
	}
	sys_wait_refresh();
	free(framebuf_mem);
	return 0;
}
