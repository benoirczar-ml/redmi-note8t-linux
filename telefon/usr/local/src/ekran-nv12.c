// ekran-nv12 PLIK_XWD SZER WYS FPS : czyta obraz z Xvfb (-fbdir), zamienia na NV12 (BT.709) i pisze na stdout.
// Przelicza tylko pary wierszy, ktore sie zmienily. Mniejszy pulpit trafia na srodek czarnej ramki.
// aarch64-linux-gnu-gcc -O3 -static -o ekran-nv12 ekran-nv12.c
#include <arm_neon.h>
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static void jasnosc(const uint8_t *s, uint8_t *y, int w)
{
	const uint8x8_t kr = vdup_n_u8(47), kg = vdup_n_u8(157), kb = vdup_n_u8(16), o = vdup_n_u8(16);

	for (int x = 0; x < w; x += 8) {
		uint8x8x4_t p = vld4_u8(s + 4 * x);
		uint16x8_t v = vmull_u8(p.val[2], kr);

		v = vmlal_u8(v, p.val[1], kg);
		v = vmlal_u8(v, p.val[0], kb);
		vst1_u8(y + x, vadd_u8(vrshrn_n_u16(v, 8), o));
	}
}

static void barwa(const uint8_t *a, const uint8_t *b, uint8_t *c, int w)
{
	for (int x = 0; x < w; x += 16) {
		uint8x16x4_t p = vld4q_u8(a + 4 * x), q = vld4q_u8(b + 4 * x);
		int16x8_t k[3];
		uint8x8x2_t uv;

		for (int i = 0; i < 3; i++)
			k[i] = vreinterpretq_s16_u16(vrshrq_n_u16(vaddq_u16(vpaddlq_u8(p.val[i]), vpaddlq_u8(q.val[i])), 2));
		int16x8_t u = vmlsq_n_s16(vmlsq_n_s16(vmulq_n_s16(k[0], 112), k[2], 26), k[1], 86);
		int16x8_t v = vmlsq_n_s16(vmlsq_n_s16(vmulq_n_s16(k[2], 112), k[1], 102), k[0], 10);

		uv.val[0] = vreinterpret_u8_s8(vadd_s8(vrshrn_n_s16(u, 8), vdup_n_s8(-128)));
		uv.val[1] = vreinterpret_u8_s8(vadd_s8(vrshrn_n_s16(v, 8), vdup_n_s8(-128)));
		vst2_u8(c + x, uv);
	}
}

int main(int ac, char **av)
{
	if (ac < 5) return 2;
	int W = atoi(av[2]), H = atoi(av[3]), fps = atoi(av[4]), fd = open(av[1], O_RDONLY);
	struct stat st;

	if (fd < 0 || fstat(fd, &st)) { perror(av[1]); return 1; }
	const uint8_t *m = mmap(0, st.st_size, PROT_READ, MAP_SHARED, fd, 0);

	if (m == MAP_FAILED) { perror("mmap"); return 1; }
	const uint32_t *h = (const uint32_t *)m;
	int w = ntohl(h[4]), wys = ntohl(h[5]), bpl = ntohl(h[12]);
	const uint8_t *o = m + ntohl(h[0]) + ntohl(h[19]) * 12;
	int ox = (W - w) / 2 & ~1, oy = (H - wys) / 2 & ~1;

	if (ntohl(h[11]) != 32 || w % 16 || wys % 2 || ox < 0 || oy < 0) { fprintf(stderr, "zly rozmiar pulpitu %dx%d\n", w, wys); return 1; }
	uint8_t *f = malloc(W * H * 3 / 2), *st2 = malloc(bpl * wys);

	memset(f, 16, W * H);
	memset(f + W * H, 128, W * H / 2);
	fcntl(1, 1031, 1 << 20);
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	for (int pierwsza = 1, stoi = 0;; pierwsza = 0) {
		int zmiana = pierwsza;

		for (int y = 0; y < wys; y += 2) {
			const uint8_t *s = o + y * bpl;

			if (!pierwsza && !memcmp(s, st2 + y * bpl, 2 * bpl)) continue;
			memcpy(st2 + y * bpl, s, 2 * bpl);
			s = st2 + y * bpl;
			zmiana = 1;
			jasnosc(s, f + (oy + y) * W + ox, w);
			jasnosc(s + bpl, f + (oy + y + 1) * W + ox, w);
			barwa(s, s + bpl, f + W * H + (oy + y) / 2 * W + ox, w);
		}
		/* nieruchomy obraz: tylko 5 klatek na sekunde */
		stoi = zmiana || stoi >= fps / 5 - 1 ? 0 : stoi + 1;
		for (int k = 0, n = stoi ? 0 : W * H * 3 / 2; k < n;) {
			ssize_t r = write(1, f + k, n - k);

			if (r < 0 && errno == EINTR) continue;
			if (r <= 0) return 0;
			k += r;
		}
		t.tv_nsec += 1000000000 / fps;
		if (t.tv_nsec >= 1000000000) { t.tv_nsec -= 1000000000; t.tv_sec++; }
		clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &t, 0);
	}
}
