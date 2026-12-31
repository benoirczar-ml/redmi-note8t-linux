// SPDX-License-Identifier: GPL-2.0
/*
 * willow-keyboard: on-screen keyboard for the text console (tty1).
 * Draws on the lower part of /dev/fb0, shortens the console by the same
 * amount, reads the touchscreen and types into the console with TIOCSTI.
 * Hides itself while a graphical program owns the screen.
 */
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <linux/kd.h>
#include <linux/vt.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#define CELL_H 132
#define ROWS 6
#define SMALL_FONT "/var/lib/willow/small-font"
#define FOOT 48			/* rounded corners of the glass */
#define KB_H (ROWS * CELL_H + FOOT)
#define COL_BG 0x101216
#define COL_KEY 0x2b2f38
#define COL_FN 0x1d2027
#define COL_ON 0x3a6ea5
#define COL_TXT 0xf0f0f0

enum { K_CHAR, K_SEQ, K_SHIFT, K_CTRL, K_ALT, K_SYM, K_FONT };
struct key { int type; const char *lab, *a, *b; int w; };	/* a: plain, b: shifted */

static const struct key top[] = {
	{ K_SEQ, "Esc", "\033", 0, 2 }, { K_SEQ, "Tab", "\t", 0, 3 },
	{ K_CTRL, "Ctrl", 0, 0, 3 }, { K_ALT, "Alt", 0, 0, 2 }, { K_FONT, "Aa", 0, 0, 2 },
	{ K_SEQ, "\033", "\033[D", 0, 2 }, { K_SEQ, "\031", "\033[B", 0, 2 },
	{ K_SEQ, "\030", "\033[A", 0, 2 }, { K_SEQ, "\032", "\033[C", 0, 2 }, {0} };
#define C(p, s) { K_CHAR, 0, p, s, 2 }
static const struct key num[] = { C("1","!"), C("2","@"), C("3","#"), C("4","$"), C("5","%"),
	C("6","^"), C("7","&"), C("8","*"), C("9","("), C("0",")"), {0} };
static const struct key l1[] = { C("q","Q"), C("w","W"), C("e","E"), C("r","R"), C("t","T"),
	C("y","Y"), C("u","U"), C("i","I"), C("o","O"), C("p","P"), {0} };
static const struct key l2[] = { C("a","A"), C("s","S"), C("d","D"), C("f","F"), C("g","G"),
	C("h","H"), C("j","J"), C("k","K"), C("l","L"), {0} };
static const struct key l3[] = { { K_SHIFT, "Shift", 0, 0, 3 }, C("z","Z"), C("x","X"), C("c","C"),
	C("v","V"), C("b","B"), C("n","N"), C("m","M"), { K_SEQ, "Bksp", "\177", 0, 3 }, {0} };
static const struct key l4[] = { { K_SYM, "#+=", 0, 0, 3 }, C("-","_"), C("/","?"),
	{ K_SEQ, "space", " ", 0, 6 }, C(".",">"), C(",","<"), { K_SEQ, "Enter", "\r", 0, 3 }, {0} };
static const struct key s1[] = { C("!","!"), C("@","@"), C("#","#"), C("$","$"), C("%","%"),
	C("^","^"), C("&","&"), C("*","*"), C("(","("), C(")",")"), {0} };
static const struct key s2[] = { C("[","{"), C("]","}"), C("{","{"), C("}","}"), C("<","<"),
	C(">",">"), C("=","+"), C("+","+"), C("_","_"), {0} };
static const struct key s3[] = { { K_SHIFT, "Shift", 0, 0, 3 }, C("|","|"), C("\\","|"), C("~","~"),
	C("`","~"), C("'","\""), C("\"","\""), C(";",":"), { K_SEQ, "Bksp", "\177", 0, 3 }, {0} };
static const struct key s4[] = { { K_SYM, "abc", 0, 0, 3 }, C(":",":"), C("?","?"),
	{ K_SEQ, "space", " ", 0, 6 }, C(".",">"), C(",","<"), { K_SEQ, "Enter", "\r", 0, 3 }, {0} };
static const struct key *const letters[ROWS] = { top, num, l1, l2, l3, l4 };
static const struct key *const symbols[ROWS] = { top, num, s1, s2, s3, s4 };

static uint8_t *fb;
static struct fb_var_screeninfo var;
static struct fb_fix_screeninfo fix;
static uint8_t font[512 * 32 * 4];
static int glyphs, font_w, fw, fh, tty, kb_top, shift, ctrl, alt, sym;
static int down_r = -1, down_c = -1;
static volatile sig_atomic_t quit;

static void on_sig(int s) { (void)s; quit = 1; }
static const struct key *row(int r) { return (sym ? symbols : letters)[r]; }

static void rect(int x, int y, int w, int h, uint32_t c)
{
	for (int j = y; j < y + h; j++) {
		uint32_t *p = (uint32_t *)(fb + (j + var.yoffset) * fix.line_length) + x;
		for (int i = 0; i < w; i++)
			p[i] = c;
	}
}

static void text(int x, int y, const char *s, int sc)
{
	int bw = (fw + 7) / 8;

	for (; *s; s++, x += fw * sc) {
		/* the left arrow label is stored as ESC, which is glyph 27 */
		const uint8_t *g = font + (uint8_t)*s * 32 * bw;
		for (int j = 0; j < fh; j++)
			for (int i = 0; i < fw; i++)
				if (g[j * bw + i / 8] & (0x80 >> (i % 8)))
					rect(x + i * sc, y + j * sc, sc, sc, COL_TXT);
	}
}

static void geom(int r, int c, int *x, int *w)
{
	const struct key *k = row(r);
	int sum = 0, before = 0, unit, i;

	for (i = 0; k[i].w; i++) {
		if (i < c)
			before += k[i].w;
		sum += k[i].w;
	}
	unit = var.xres / 20;
	*x = (var.xres - sum * unit) / 2 + before * unit;
	*w = k[c].w * unit;
}

static void draw_key(int r, int c)
{
	const struct key *k = &row(r)[c];
	const char *s = k->lab ? k->lab : shift ? k->b : k->a;
	int x, w, y = kb_top + r * CELL_H, sc = k->lab && strlen(k->lab) > 1 ? 32 / fh : 64 / fh;
	uint32_t col = k->type == K_CHAR ? COL_KEY : COL_FN;

	if (sc < 1)
		sc = 1;
	if ((r == down_r && c == down_c) || (k->type == K_SHIFT && shift) ||
	    (k->type == K_CTRL && ctrl) || (k->type == K_ALT && alt))
		col = COL_ON;
	geom(r, c, &x, &w);
	rect(x + 4, y + 4, w - 8, CELL_H - 8, col);
	text(x + (w - (int)strlen(s) * fw * sc) / 2, y + (CELL_H - fh * sc) / 2, s, sc);
}

static void draw_all(void)
{
	rect(0, kb_top, var.xres, var.yres - kb_top, COL_BG);
	for (int r = 0; r < ROWS; r++)
		for (int c = 0; row(r)[c].w; c++)
			draw_key(r, c);
}

static void send(const char *s)
{
	for (; *s; s++)
		if (ioctl(tty, TIOCSTI, s) < 0)
			perror("TIOCSTI");
}

static void type_key(const struct key *k)
{
	char b[3] = "";
	const char *s = k->type == K_CHAR && shift ? k->b : k->a;

	if (alt)
		send("\033");
	if (ctrl && k->type == K_CHAR) {
		b[0] = s[0] & 0x1f;
		if (b[0])
			send(b);
	} else {
		send(s);
	}
	if (shift == 1 || ctrl || alt) {
		if (shift == 1)
			shift = 0;
		ctrl = alt = 0;
		draw_all();
	}
}

static int hit(int px, int py, int *r, int *c)
{
	int x, w;

	if (py < kb_top || py >= kb_top + ROWS * CELL_H)
		return 0;
	*r = (py - kb_top) / CELL_H;
	for (*c = 0; row(*r)[*c].w; (*c)++) {
		geom(*r, *c, &x, &w);
		if (px >= x && px < x + w)
			return 1;
	}
	return 0;
}

static int screen_on(void)
{
	static const char *f[] = { "/sys/class/backlight/ktd3137/bl_power",
				   "/sys/class/backlight/ktd3137/brightness" };
	char b[16];

	for (int i = 0; i < 2; i++) {
		int fd = open(f[i], O_RDONLY | O_CLOEXEC), n;
		if (fd < 0)
			continue;
		n = read(fd, b, sizeof(b) - 1);
		close(fd);
		b[n > 0 ? n : 0] = 0;
		if (i == 0 ? atoi(b) != 0 : atoi(b) == 0)
			return 0;
	}
	return 1;
}

static int console_ours(void)
{
	struct vt_stat st;
	int mode, fd;

	/* every logout hangs the console up and makes our descriptor useless */
	if (ioctl(tty, VT_GETSTATE, &st) < 0) {
		fd = open("/dev/tty1", O_RDWR | O_NOCTTY | O_CLOEXEC);
		if (fd < 0)
			return 0;
		close(tty);
		tty = fd;
	}
	return !ioctl(tty, VT_GETSTATE, &st) && st.v_active == 1 &&
	       !ioctl(tty, KDGETMODE, &mode) && mode == KD_TEXT;
}

/* Reads the console font and brings it back to the 8x16 it was scaled from */
static void load_font(void)
{
	static uint8_t raw[512 * 32 * 4];
	struct console_font_op op = { .op = KD_FONT_OP_GET, .width = 32, .height = 32,
				      .charcount = 512, .data = raw };
	int bw;

	if (ioctl(tty, KDFONTOP, &op) < 0) {
		perror("KDFONTOP");
		exit(1);
	}
	bw = (op.width + 7) / 8;
	glyphs = op.charcount;
	fw = 8;
	fh = 16;
	for (int g = 0; g < glyphs; g++)
		for (int j = 0; j < fh; j++)
			for (int i = 0; i < fw; i++) {
				int x = (i * op.width + 7) / 8, y = (j * op.height + 15) / 16;
				if (raw[(g * 32 + y) * bw + x / 8] & (0x80 >> (x % 8)))
					font[g * 32 + j] |= 0x80 >> i;
			}
}

/* 8x16 is unreadable at 400 dpi: 16x32 for 67 columns, 12x24 for 90 */
static void set_font(int w)
{
	static uint8_t big[512 * 64];
	struct console_font_op op = { .op = KD_FONT_OP_SET, .width = w, .height = 2 * w,
				      .charcount = glyphs, .data = big };

	memset(big, 0, sizeof(big));
	for (int g = 0; g < glyphs; g++)
		for (int y = 0; y < 2 * w; y++)
			for (int x = 0; x < w; x++)
				if (font[g * 32 + y * 8 / w] & (0x80 >> (x * 8 / w)))
					big[(g * 32 + y) * 2 + x / 8] |= 0x80 >> (x % 8);
	if (ioctl(tty, KDFONTOP, &op) < 0)
		perror("KDFONTOP set");
	font_w = w;
}

/* The choice survives a restart */
static void toggle_font(void)
{
	set_font(font_w == 16 ? 12 : 16);
	if (font_w == 12)
		close(open(SMALL_FONT, O_WRONLY | O_CREAT | O_CLOEXEC, 0644));
	else
		unlink(SMALL_FONT);
}

static int cell_h(void)
{
	struct console_font_op op = { .op = KD_FONT_OP_GET, .width = 32, .height = 32, .charcount = 512 };

	return ioctl(tty, KDFONTOP, &op) < 0 ? 16 : op.height;
}

static void set_rows(int px)
{
	struct winsize ws;
	int want = px / cell_h();

	if (!ioctl(tty, TIOCGWINSZ, &ws) && ws.ws_row != want) {
		ws.ws_row = want;
		if (ioctl(tty, TIOCSWINSZ, &ws) < 0)
			perror("TIOCSWINSZ");
	}
}

static int open_touch(void)
{
	for (int i = 0; i < 32; i++) {
		char p[32];
		unsigned long bits[(ABS_CNT + 63) / 64] = { 0 };
		int fd;

		snprintf(p, sizeof(p), "/dev/input/event%d", i);
		fd = open(p, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
		if (fd < 0)
			continue;
		if (ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(bits)), bits) > 0 &&
		    bits[ABS_MT_POSITION_X / 64] >> (ABS_MT_POSITION_X % 64) & 1)
			return fd;
		close(fd);
	}
	return -1;
}

static long long now(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000LL + t.tv_nsec / 1000000;
}

static void release(void)
{
	int r = down_r, c = down_c;

	down_r = down_c = -1;
	if (r >= 0)
		draw_key(r, c);
}

int main(void)
{
	struct { int x, y, id, fresh; } sl[10];
	struct input_absinfo ax, ay;
	int f, t, cur = 0, shown = 0, held = -1;
	long long rep = 0, check = 0;
	struct pollfd pf;

	for (int i = 0; i < 10; i++)
		sl[i].x = sl[i].y = 0, sl[i].id = -1, sl[i].fresh = 0;
	f = open("/dev/fb0", O_RDWR | O_CLOEXEC);
	tty = open("/dev/tty1", O_RDWR | O_NOCTTY | O_CLOEXEC);
	t = open_touch();
	if (f < 0 || tty < 0 || t < 0 || ioctl(f, FBIOGET_VSCREENINFO, &var) ||
	    ioctl(f, FBIOGET_FSCREENINFO, &fix) || var.bits_per_pixel != 32) {
		fprintf(stderr, "no 32-bit framebuffer, console or touchscreen\n");
		return 1;
	}
	fb = mmap(0, fix.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, f, 0);
	if (fb == MAP_FAILED) {
		perror("mmap");
		return 1;
	}
	ioctl(t, EVIOCGABS(ABS_MT_POSITION_X), &ax);
	ioctl(t, EVIOCGABS(ABS_MT_POSITION_Y), &ay);
	kb_top = var.yres - KB_H;
	load_font();
	set_font(access(SMALL_FONT, F_OK) ? 16 : 12);
	signal(SIGTERM, on_sig);
	signal(SIGINT, on_sig);
	pf.fd = t;
	pf.events = POLLIN;

	while (!quit) {
		long long n = now();
		struct input_event ev;

		if (n >= check) {
			check = n + 700;
			if (!console_ours()) {
				shown = 0;
				down_r = down_c = held = -1;
			} else if (screen_on()) {
				/* fbcon clears the area below the console when it redraws */
				uint32_t px = *(uint32_t *)(fb + (kb_top + 1 + var.yoffset) * fix.line_length);
				set_rows(kb_top);
				if (!shown || (px & 0xffffff) != COL_BG)
					draw_all();
				shown = 1;
			}
		}
		if (held >= 0 && down_r >= 0 && n >= rep) {
			const struct key *k = &row(down_r)[down_c];
			if (k->type == K_SEQ && strcmp(k->a, "\r") && strcmp(k->a, "\033"))
				send(k->a);
			rep = n + 60;
		}
		if (poll(&pf, 1, held >= 0 ? 20 : 700) <= 0)
			continue;
		if (pf.revents & (POLLERR | POLLHUP))
			return 1;
		while (read(t, &ev, sizeof(ev)) == sizeof(ev)) {
			if (ev.type == EV_ABS && ev.code == ABS_MT_SLOT)
				cur = ev.value < 0 || ev.value > 9 ? 0 : ev.value;
			else if (ev.type == EV_ABS && ev.code == ABS_MT_POSITION_X)
				sl[cur].x = ev.value;
			else if (ev.type == EV_ABS && ev.code == ABS_MT_POSITION_Y)
				sl[cur].y = ev.value;
			else if (ev.type == EV_ABS && ev.code == ABS_MT_TRACKING_ID)
				sl[cur].id = ev.value, sl[cur].fresh = ev.value >= 0 ? 1 : 2;
			if (ev.type != EV_SYN || ev.code != SYN_REPORT)
				continue;
			for (int i = 0; i < 10; i++) {
				const struct key *k;
				int r, c, x, y, fresh = sl[i].fresh;

				sl[i].fresh = 0;
				if (fresh == 2 && held == i) {
					held = -1;
					if (shown)
						release();
				}
				if (fresh != 1 || !shown || !console_ours() || !screen_on())
					continue;
				x = (long long)sl[i].x * var.xres / (ax.maximum + 1);
				y = (long long)sl[i].y * var.yres / (ay.maximum + 1);
				if (!hit(x, y, &r, &c))
					continue;
				release();
				held = i;
				down_r = r;
				down_c = c;
				rep = now() + 450;
				k = &row(r)[c];
				if (k->type == K_SHIFT)
					shift = (shift + 1) % 3;	/* once, locked, off */
				else if (k->type == K_CTRL)
					ctrl = !ctrl;
				else if (k->type == K_ALT)
					alt = !alt;
				else if (k->type == K_SYM)
					sym = !sym;
				else if (k->type == K_FONT) {
					toggle_font();
					set_rows(kb_top);
				}
				if (k->type >= K_SHIFT) {
					down_r = down_c = held = -1;
					draw_all();
				} else {
					draw_key(r, c);
					type_key(k);
				}
			}
		}
	}
	if (console_ours())
		rect(0, kb_top, var.xres, var.yres - kb_top, 0);
	set_rows(var.yres);
	return 0;
}
