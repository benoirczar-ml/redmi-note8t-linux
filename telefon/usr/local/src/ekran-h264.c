// ekran-h264 PLIK_XWD SZER WYS FPS KBIT : pulpit z Xvfb (-fbdir) -> sprzetowy koder Venus -> H.264 (Annex B) na stdout.
// Z PLIK_XWD = "-" koduje surowe klatki NV12 ze stdin (filmy), kazda klatka po kolei.
// O zmianach mowi serwer X (rozszerzenie DAMAGE), o ruchu kursora polozenie wskaznika; bez zmian pulpit nie jest czytany.
// Przelicza i kopiuje tylko zmienione wiersze. Nieruchomy obraz: 5 klatek/s. SIGUSR1 = klatka kluczowa.
// aarch64-linux-gnu-gcc -O3 -static -o ekran-h264 ekran-h264.c
#include <arm_neon.h>
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#define NB 4
#define IN V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE
#define OUT V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE

static volatile sig_atomic_t klucz = 1;
static int E;

static void sygnal(int s) { (void)s; klucz = 1; }
static int xio(unsigned long r, void *a) { int e; do e = ioctl(E, r, a); while (e < 0 && errno == EINTR); return e; }
static void padnij(const char *s) { perror(s); exit(1); }
static void ust(uint32_t id, int v)
{
	struct v4l2_control c = { .id = id, .value = v };

	if (xio(VIDIOC_S_CTRL, &c)) fprintf(stderr, "ekran-h264: parametr %x=%d: %s\n", id, v, strerror(errno));
}

static void jasnosc(const uint8_t *s, uint8_t *y, int w)
{
	const uint8x8_t kr = vdup_n_u8(47), kg = vdup_n_u8(157), kb = vdup_n_u8(16), o = vdup_n_u8(16);

	for (int x = 0; x < w; x += 8) {
		uint8x8x4_t p = vld4_u8(s + 4 * x);
		uint16x8_t v = vmlal_u8(vmlal_u8(vmull_u8(p.val[2], kr), p.val[1], kg), p.val[0], kb);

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

static int koder(void)
{
	char n[64], d[32];

	for (int i = 0; i < 32; i++) {
		snprintf(n, sizeof(n), "/sys/class/video4linux/video%d/name", i);
		FILE *f = fopen(n, "r");

		if (!f) continue;
		int ok = fgets(n, sizeof(n), f) && strstr(n, "venus-encoder");

		fclose(f);
		snprintf(d, sizeof(d), "/dev/video%d", i);
		if (ok) return open(d, O_RDWR | O_NONBLOCK);
	}
	errno = ENODEV;
	return -1;
}

static void bufory(uint32_t typ, uint8_t **m, uint32_t *dl)
{
	struct v4l2_requestbuffers r = { .count = NB, .type = typ, .memory = V4L2_MEMORY_MMAP };

	if (xio(VIDIOC_REQBUFS, &r) || r.count < NB) padnij("bufory");
	for (int i = 0; i < NB; i++) {
		struct v4l2_plane p = { 0 };
		struct v4l2_buffer b = { .type = typ, .memory = V4L2_MEMORY_MMAP, .index = i, .m.planes = &p, .length = 1 };

		if (xio(VIDIOC_QUERYBUF, &b)) padnij("QUERYBUF");
		*dl = p.length;
		m[i] = mmap(0, p.length, PROT_READ | PROT_WRITE, MAP_SHARED, E, p.m.mem_offset);
		if (m[i] == MAP_FAILED) padnij("mmap bufora");
	}
}

static void daj(uint32_t typ, int i, uint32_t zaj, uint32_t dl, struct timespec *t)
{
	struct v4l2_plane p = { .bytesused = zaj, .length = dl };
	struct v4l2_buffer b = { .type = typ, .memory = V4L2_MEMORY_MMAP, .index = i, .m.planes = &p, .length = 1, .field = V4L2_FIELD_NONE };

	if (t) { b.timestamp.tv_sec = t->tv_sec; b.timestamp.tv_usec = t->tv_nsec / 1000; }
	if (xio(VIDIOC_QBUF, &b)) padnij("QBUF");
}

static int wez(uint32_t typ, uint32_t *zaj)
{
	struct v4l2_plane p = { 0 };
	struct v4l2_buffer b = { .type = typ, .memory = V4L2_MEMORY_MMAP, .m.planes = &p, .length = 1 };

	if (xio(VIDIOC_DQBUF, &b)) { if (errno == EAGAIN) return -1; padnij("DQBUF"); }
	if (zaj) *zaj = p.bytesused;
	return b.index;
}

static void pisz(const uint8_t *d, uint32_t n)
{
	while (n) {
		ssize_t r = write(1, d, n);

		if (r < 0 && errno == EINTR) continue;
		if (r <= 0) exit(0);
		d += r;
		n -= r;
	}
}

static int czytaj(uint8_t *d, size_t n)
{
	while (n) {
		ssize_t r = read(0, d, n);

		if (r < 0 && errno == EINTR) continue;
		if (r <= 0) return -1;
		d += r;
		n -= r;
	}
	return 0;
}

static void film(uint8_t **we, uint8_t **wy, uint32_t dwe, uint32_t dwy, int W, int H, int S, int HA, int fps)
{
	int wolne[NB] = { 0, 1, 2, 3 }, nw = NB, wbiegu = 0, koniec = 0;
	uint32_t n, nr = 0;
	uint8_t *kl = malloc(W * H * 3 / 2);	// pamiec kodera jest niebuforowana: czytamy obok i kopiujemy naraz

	fcntl(0, 1031, 1 << 20);
	while (!koniec || wbiegu) {
		int i, b;

		if (!koniec && nw) {
			b = wolne[--nw];
			koniec = czytaj(kl, W * H * 3 / 2) < 0;
			if (!koniec) {
				for (int y = 0; y < H; y++) memcpy(we[b] + y * S, kl + y * W, W);
				for (int y = 0; y < H / 2; y++) memcpy(we[b] + S * HA + y * S, kl + (H + y) * W, W);
				struct timespec t = { nr / fps, (long)(nr % fps) * (1000000000 / fps) };

				if (klucz || nr % (fps * 2) == 0) { ust(V4L2_CID_MPEG_VIDEO_FORCE_KEY_FRAME, 1); klucz = 0; }
				daj(IN, b, S * HA * 3 / 2, dwe, &t);
				wbiegu++;
				nr++;
			}
		}
		struct pollfd p = { .fd = E, .events = POLLIN | (nw ? 0 : POLLOUT) };
		int e = poll(&p, 1, koniec ? 1000 : nw ? 0 : 1000);

		if (e > 0 && p.revents & POLLERR) { fprintf(stderr, "ekran-h264: blad kodera\n"); exit(1); }
		while ((i = wez(OUT, &n)) >= 0) { if (n) { pisz(wy[i], n); wbiegu--; } daj(OUT, i, 0, dwy, NULL); }
		while ((i = wez(IN, NULL)) >= 0) wolne[nw++] = i;
		if (koniec && !e) break;
	}
}

/* Minimalny klient X11: bez bibliotek, zeby program zostal statyczny. X = -1: brak, wtedy porownujemy kazda klatke. */
static int X = -1, zdarz;
static uint8_t dam;
static uint32_t dmg;

static int xczyt(void *d, size_t n)
{
	for (uint8_t *p = d; n;) {
		ssize_t r = recv(X, p, n, 0);

		if (r < 0 && errno == EINTR) continue;
		if (r <= 0) { close(X); X = -1; return -1; }
		p += r;
		n -= r;
	}
	return 0;
}

static int xslij(const void *d, size_t n)
{
	if (send(X, d, n, MSG_NOSIGNAL) == (ssize_t)n) return 0;
	close(X); X = -1;
	return -1;
}

/* czyta do odpowiedzi; po drodze zbiera zdarzenia o zmianach */
static int xodp(uint8_t *o)
{
	while (!xczyt(o, 32)) {
		if (o[0] == 1) {
			uint32_t n = *(uint32_t *)(o + 4) * 4;
			uint8_t sm[256];

			while (n) { uint32_t k = n < sizeof(sm) ? n : sizeof(sm); if (xczyt(sm, k)) return -1; n -= k; }
			return 0;
		}
		if (o[0] == 0) return -1;
		if ((o[0] & 0x7f) == zdarz) dmg |= 0x80000000;
	}
	return -1;
}

static uint32_t korzen;

static void xpolacz(const char *plik)
{
	struct sockaddr_un a = { .sun_family = AF_UNIX, .sun_path = "/tmp/.X11-unix/X20" };
	const uint8_t start[12] = { 'l', 0, 11 };
	uint8_t o[32], *d;

	if (!strstr(plik, "/pulpit/")) return;
	X = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
	if (connect(X, (void *)&a, sizeof(a))) { close(X); X = -1; return; }
	if (xslij(start, 12) || xczyt(o, 8)) return;
	uint32_t n = *(uint16_t *)(o + 6) * 4;

	d = calloc(1, n + 64);
	if (xczyt(d, n)) return;
	if (o[0] != 1) { close(X); X = -1; return; }
	uint32_t id = *(uint32_t *)(d + 4), poz = 32 + ((*(uint16_t *)(d + 16) + 3) & ~3) + 8 * d[21];

	korzen = *(uint32_t *)(d + poz);
	free(d);
	const uint8_t ext[16] = { 98, 0, 4, 0, 6, 0, 0, 0, 'D', 'A', 'M', 'A', 'G', 'E' };

	if (xslij(ext, 16) || xodp(o) || !o[8]) { if (X >= 0) close(X); X = -1; return; }
	dam = o[9]; zdarz = o[10];
	const uint32_t wer[3] = { dam | 3 << 16, 1, 1 };
	const uint32_t utw[4] = { dam | 1 << 8 | 4 << 16, id, korzen, 3 };	/* NonEmpty */

	if (xslij(wer, 12) || xodp(o)) return;
	dmg = id & 0x7fffffff;
	xslij(utw, 16);
}

/* 1 = pulpit mogl sie zmienic od ostatniego pytania */
static int xzmiana(void)
{
	static uint32_t bylo = ~0u;
	uint8_t o[32];

	if (X < 0) return 1;
	const uint32_t q[2] = { 38 | 2 << 16, korzen };			/* QueryPointer */

	if (xslij(q, 8) || xodp(o)) return 1;
	uint32_t teraz = *(uint32_t *)(o + 16);
	int z = teraz != bylo;

	bylo = teraz;
	if (dmg & 0x80000000) {
		dmg &= 0x7fffffff;
		const uint32_t u[4] = { dam | 3 << 8 | 4 << 16, dmg, 0, 0 };	/* Subtract, zanim przeczytamy obraz */

		xslij(u, 16);
		z = 1;
	}
	return z;
}

int main(int ac, char **av)
{
	if (ac < 6) return 2;
	int stdinem = !strcmp(av[1], "-"), W = atoi(av[2]), H = atoi(av[3]), fps = atoi(av[4]), kbit = atoi(av[5]);
	int fd = stdinem ? -1 : open(av[1], O_RDONLY);
	struct stat st;

	signal(SIGUSR1, sygnal);
	const uint8_t *m = NULL, *o = NULL;
	int w = 0, wys = 0, bpl = 0, ox = 0, oy = 0;

	if (!stdinem) {
	if (fd < 0 || fstat(fd, &st)) padnij(av[1]);
	m = mmap(0, st.st_size, PROT_READ, MAP_SHARED, fd, 0);

	if (m == MAP_FAILED) padnij("mmap pulpitu");
	const uint32_t *h = (const uint32_t *)m;
	w = ntohl(h[4]); wys = ntohl(h[5]); bpl = ntohl(h[12]);
	o = m + ntohl(h[0]) + ntohl(h[19]) * 12;
	ox = (W - w) / 2 & ~1; oy = (H - wys) / 2 & ~1;

	if (ntohl(h[11]) != 32 || w % 16 || wys % 2 || ox < 0 || oy < 0) { fprintf(stderr, "zly rozmiar pulpitu %dx%d\n", w, wys); return 1; }
	}

	E = koder();
	if (E < 0) padnij("koder Venus");
	struct v4l2_format f = { .type = OUT };

	f.fmt.pix_mp.width = W; f.fmt.pix_mp.height = H; f.fmt.pix_mp.pixelformat = V4L2_PIX_FMT_H264; f.fmt.pix_mp.num_planes = 1;
	if (xio(VIDIOC_S_FMT, &f)) padnij("format H264");
	memset(&f, 0, sizeof(f));
	f.type = IN; f.fmt.pix_mp.width = W; f.fmt.pix_mp.height = H; f.fmt.pix_mp.pixelformat = V4L2_PIX_FMT_NV12; f.fmt.pix_mp.num_planes = 1;
	if (xio(VIDIOC_S_FMT, &f)) padnij("format NV12");
	int S = f.fmt.pix_mp.plane_fmt[0].bytesperline, HA = f.fmt.pix_mp.height;
	struct v4l2_selection s = { .type = V4L2_BUF_TYPE_VIDEO_OUTPUT, .target = V4L2_SEL_TGT_CROP, .r = { 0, 0, W, H } };

	if (xio(VIDIOC_S_SELECTION, &s)) perror("ekran-h264: kadr");
	struct v4l2_streamparm sp = { .type = IN };

	sp.parm.output.timeperframe.numerator = 1; sp.parm.output.timeperframe.denominator = fps;
	xio(VIDIOC_S_PARM, &sp);
	ust(V4L2_CID_MPEG_VIDEO_BITRATE_MODE, V4L2_MPEG_VIDEO_BITRATE_MODE_VBR);
	ust(V4L2_CID_MPEG_VIDEO_BITRATE, kbit * 1000);
	ust(V4L2_CID_MPEG_VIDEO_BITRATE_PEAK, kbit * 1500);
	ust(V4L2_CID_MPEG_VIDEO_GOP_SIZE, fps * 10);
	ust(V4L2_CID_MPEG_VIDEO_B_FRAMES, 0);
	ust(V4L2_CID_MPEG_VIDEO_H264_PROFILE, V4L2_MPEG_VIDEO_H264_PROFILE_HIGH);
	ust(V4L2_CID_MPEG_VIDEO_H264_LEVEL, V4L2_MPEG_VIDEO_H264_LEVEL_4_0);
	ust(V4L2_CID_MPEG_VIDEO_H264_ENTROPY_MODE, V4L2_MPEG_VIDEO_H264_ENTROPY_MODE_CABAC);
	ust(V4L2_CID_MPEG_VIDEO_H264_MAX_QP, 40);
	ust(V4L2_CID_MPEG_VIDEO_HEADER_MODE, V4L2_MPEG_VIDEO_HEADER_MODE_JOINED_WITH_1ST_FRAME);
	ust(V4L2_CID_MPEG_VIDEO_AU_DELIMITER, 1);

	uint8_t *we[NB], *wy[NB];
	uint32_t dwe, dwy;
	int typ;

	bufory(IN, we, &dwe);
	bufory(OUT, wy, &dwy);
	for (int i = 0; i < NB; i++) {
		memset(we[i], 16, S * HA);
		memset(we[i] + S * HA, 128, S * HA / 2);
		daj(OUT, i, 0, dwy, NULL);
	}
	typ = IN; if (xio(VIDIOC_STREAMON, &typ)) padnij("STREAMON wejscie");
	typ = OUT; if (xio(VIDIOC_STREAMON, &typ)) padnij("STREAMON wyjscie");

	if (stdinem) { film(we, wy, dwe, dwy, W, H, S, HA, fps); return 0; }

	uint8_t *kopia = calloc(1, bpl * wys), *nv = malloc(w * wys * 3 / 2);
	uint32_t *wer = calloc(wys / 2, 4), bw[NB] = { 0 }, nr = 0;
	int wolne[NB] = { 0, 1, 2, 3 }, nw = NB, stoi = 0, bezzm = 0, wbiegu = 0;
	struct timespec t, tk = { 0 }, teraz;

	xpolacz(av[1]);
	fprintf(stderr, "ekran-h264: zmiany %s\n", X < 0 ? "z porownywania" : "od serwera X");
	clock_gettime(CLOCK_MONOTONIC, &t);
	for (int pierwsza = 1;; pierwsza = 0) {
		int zmiana = 0;
		int patrz = xzmiana() || nr % fps == 0;	// raz na sekunde i tak, np. gdy zmieni sie ksztalt kursora

		nr++;
		for (int y = 0; patrz && y < wys; y += 2) {
			const uint8_t *z = o + y * bpl;

			if (!pierwsza && !memcmp(z, kopia + y * bpl, 2 * bpl)) continue;
			memcpy(kopia + y * bpl, z, 2 * bpl);
			z = kopia + y * bpl;
			jasnosc(z, nv + y * w, w);
			jasnosc(z + bpl, nv + (y + 1) * w, w);
			barwa(z, z + bpl, nv + w * wys + y / 2 * w, w);
			wer[y / 2] = nr;
			zmiana = 1;
		}
		bezzm = zmiana ? 0 : bezzm + 1;
		stoi = bezzm < 3 || klucz || stoi >= fps / 5 - 1 ? 0 : stoi + 1;	// po zmianie jeszcze 2 klatki, zeby nic nie utknelo w kolejce
		clock_gettime(CLOCK_MONOTONIC, &teraz);
		if (!stoi && nw) {
			int b = wolne[--nw];

			for (int y = 0; y < wys / 2; y++) {
				if (wer[y] <= bw[b]) continue;
				memcpy(we[b] + (oy + 2 * y) * S + ox, nv + 2 * y * w, w);
				memcpy(we[b] + (oy + 2 * y + 1) * S + ox, nv + (2 * y + 1) * w, w);
				memcpy(we[b] + S * HA + (oy / 2 + y) * S + ox, nv + w * wys + y * w, w);
			}
			bw[b] = nr;
			if (klucz || teraz.tv_sec - tk.tv_sec >= 3) { ust(V4L2_CID_MPEG_VIDEO_FORCE_KEY_FRAME, 1); klucz = 0; tk = teraz; }
			daj(IN, b, S * HA * 3 / 2, dwe, &teraz);
			wbiegu++;
		}
		t.tv_nsec += 1000000000 / fps;
		if (t.tv_nsec >= 1000000000) { t.tv_nsec -= 1000000000; t.tv_sec++; }
		for (;;) {						// do nastepnej klatki odbieramy gotowe
			struct pollfd p = { .fd = E, .events = wbiegu ? POLLIN : 0 };
			uint32_t n;
			int i;

			clock_gettime(CLOCK_MONOTONIC, &teraz);
			long ms = (t.tv_sec - teraz.tv_sec) * 1000 + (t.tv_nsec - teraz.tv_nsec) / 1000000;

			if (ms < -500) { t = teraz; ms = 0; }
			if (ms < 0) ms = 0;
			int e = poll(&p, wbiegu ? 1 : 0, ms);

			while ((i = wez(OUT, &n)) >= 0) { if (n) { pisz(wy[i], n); wbiegu--; } daj(OUT, i, 0, dwy, NULL); }
			while ((i = wez(IN, NULL)) >= 0) wolne[nw++] = i;
			if (e > 0 && p.revents & POLLERR) { fprintf(stderr, "ekran-h264: blad kodera\n"); return 1; }
			if (ms <= 0 || (e <= 0 && errno != EINTR)) break;
		}
	}
}
