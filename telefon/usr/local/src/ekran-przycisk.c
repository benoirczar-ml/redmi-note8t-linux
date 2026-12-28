// ekran-przycisk : krotkie nacisniecie przycisku zasilania gasi i wlacza ekran telefonu.
// Konsola Linuksa sama zapala ekran przy kazdym klawiszu, dlatego liczy sie stan z chwili nacisniecia.
// Wylaczaniem po przytrzymaniu 5 s zajmuje sie systemd-logind (przycisk.conf).
#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define KROTKO_MS 1500
#define KONSOLA_US 600000	/* tyle konsola potrzebuje na zapalenie ekranu */

static int przycisk(void)
{
	char p[64], n[64];

	for (int i = 0; i < 32; i++) {
		snprintf(p, sizeof(p), "/sys/class/input/event%d/device/name", i);
		FILE *f = fopen(p, "r");

		if (!f) continue;
		int ok = fgets(n, sizeof(n), f) && strstr(n, "pwrkey");

		fclose(f);
		snprintf(p, sizeof(p), "/dev/input/event%d", i);
		if (ok) return open(p, O_RDONLY | O_CLOEXEC);
	}
	return -1;
}

static int swieci(int bylo)
{
	DIR *d = opendir("/sys/class/drm");
	char p[300], s[16];

	for (struct dirent *e; d && (e = readdir(d));) {
		if (!strstr(e->d_name, "-DSI-")) continue;
		snprintf(p, sizeof(p), "/sys/class/drm/%s/dpms", e->d_name);
		FILE *f = fopen(p, "r");

		if (!f) continue;
		if (fgets(s, sizeof(s), f)) bylo = !strncmp(s, "On", 2);
		fclose(f);
	}
	if (d) closedir(d);
	return bylo;
}

int main(void)
{
	struct input_event e;
	long long t = 0;
	int fd = przycisk(), stan = 1, przed = 1;

	if (fd < 0) { fprintf(stderr, "nie widze przycisku zasilania\n"); return 1; }
	while (read(fd, &e, sizeof(e)) == sizeof(e)) {
		if (e.type != EV_KEY || e.code != KEY_POWER || e.value == 2) continue;
		long long ms = e.input_event_sec * 1000LL + e.input_event_usec / 1000;

		if (e.value) { t = ms; przed = swieci(stan); continue; }
		if (!t || ms - t > KROTKO_MS) continue;
		t = 0;
		stan = !przed;
		usleep(KONSOLA_US);
		FILE *f = fopen("/sys/class/graphics/fb0/blank", "w");

		if (!f) continue;
		fputs(stan ? "0" : "4", f);
		fclose(f);
		printf("ekran %s\n", stan ? "wlaczony" : "zgaszony");
		fflush(stdout);
	}
	return 1;
}
