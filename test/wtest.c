// SPDX-License-Identifier: GPL-2.0-only
/* Force feedback scenarios against /dev/input/eventN. usage: wtest <dev> <scenario> */
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>
static int fd;
static int up(struct ff_effect *e) { int r = ioctl(fd, EVIOCSFF, e); if (r < 0) printf("upload failed: %s\n", strerror(errno)); return r; }
static void ev(int code, int val) { struct input_event i = { .type = EV_FF, .code = code, .value = val }; if (write(fd, &i, sizeof i) < 0) printf("write failed: %s\n", strerror(errno)); }
static struct ff_effect cst(int lvl, int len) { struct ff_effect e = { .type = FF_CONSTANT, .id = -1, .direction = 0x4000 }; e.u.constant.level = lvl; e.replay.length = len; return e; }
static struct ff_effect per(int wave, int mag, int off, int period, int len) { struct ff_effect e = { .type = FF_PERIODIC, .id = -1, .direction = 0x4000 }; e.u.periodic.waveform = wave; e.u.periodic.magnitude = mag; e.u.periodic.offset = off; e.u.periodic.period = period; e.replay.length = len; return e; }
static struct ff_effect cond(int type, int rc, int lc, int cen, int db, int len) { struct ff_effect e = { .type = type, .id = -1 }; e.u.condition[0].right_coeff = rc; e.u.condition[0].left_coeff = lc; e.u.condition[0].center = cen; e.u.condition[0].deadband = db; e.u.condition[0].right_saturation = e.u.condition[0].left_saturation = 0xffff; e.replay.length = len; return e; }
static volatile int stop;
static void *hammer(void *a) { struct ff_effect e = cst(100, 0); up(&e); ev(e.id, 1); for (int i = 0; !stop; i++) { e.u.constant.level = (i * 997) % 32767; if (ioctl(fd, EVIOCSFF, &e) < 0 && errno == ENODEV) break; if (!(i % 50)) ev(e.id, i % 100 ? 0 : 1); usleep(500); } return 0; }
int main(int c, char **v) {
	const char *s = v[2]; fd = open(v[1], O_RDWR); if (fd < 0) { perror(v[1]); return 1; }
	if (!strcmp(s, "info")) {
		char n[128] = ""; int m; ioctl(fd, EVIOCGNAME(128), n); ioctl(fd, EVIOCGEFFECTS, &m); printf("INFO name=%s effects=%d\n", n, m);
		for (int a = 0; a < ABS_CNT; a++) { unsigned long b[2] = { 0 }; ioctl(fd, EVIOCGBIT(EV_ABS, sizeof b), b); if (b[0] >> a & 1 && a < 64) { struct input_absinfo i; ioctl(fd, EVIOCGABS(a), &i); printf("INFO abs %d min=%d max=%d fuzz=%d flat=%d\n", a, i.minimum, i.maximum, i.fuzz, i.flat); } }
		unsigned char f[FF_CNT / 8 + 1] = { 0 }; ioctl(fd, EVIOCGBIT(EV_FF, sizeof f), f); printf("INFO ff"); for (int i = 0; i < FF_CNT; i++) if (f[i / 8] >> (i % 8) & 1) printf(" %x", i); printf("\n");
		struct input_event e; int k = 0; while (k < 3 && read(fd, &e, sizeof e) == sizeof e) if (e.type == EV_ABS && e.code == 0) { printf("INFO X=%d\n", e.value); k++; }
	} else if (!strcmp(s, "windows")) {	/* same effects as the Windows captures */
		struct ff_effect a = cst(32000, 2500), b = cst(-32000, 2500); a.u.constant.envelope.attack_length = a.u.constant.envelope.fade_length = 1000; up(&a); up(&b);
		struct ff_effect p = per(FF_SINE, 0x7fff, 0, 1000, 5000), q = per(FF_SAW_DOWN, 0x4000, -0x4000, 2000, 5000); q.replay.delay = 1000; up(&p); up(&q);
		struct ff_effect r = cond(FF_SPRING, 0x7fff, 0x7fff, 0, 0, 3000), t = cond(FF_SPRING, -0x7fff, -0x7fff, -0x7fff, 0xffff, 3000), d = cond(FF_DAMPER, 0x7fff, 0x7fff, 0, 0, 3000), fr = cond(FF_FRICTION, 0x3fff, 0x3fff, 0, 0, 0); up(&r); up(&t); up(&d); up(&fr);
		ev(a.id, 1); usleep(300000); ev(a.id, 0); usleep(100000); ev(FF_GAIN, 0x8000); ev(FF_AUTOCENTER, 0xffff); usleep(100000);
	} else if (!strcmp(s, "many")) {
		for (int i = 0; i < 21; i++) { struct ff_effect e = cst(1000 * i, 0); if (up(&e) < 0) printf("MANY stopped at %d\n", i); else ev(e.id, 1); } usleep(700000);
	} else if (!strcmp(s, "fast")) {
		struct ff_effect e = cst(1, 0); up(&e); ev(e.id, 1); usleep(100000); for (int i = 0; i < 3000; i++) { e.u.constant.level = i % 32767; up(&e); usleep(300); } e.u.constant.level = -32767; up(&e); usleep(60000); printf("FAST done\n"); ev(e.id, 0); usleep(60000);
	} else if (!strcmp(s, "core")) {	/* update of a playing and of a finished effect */
		struct ff_effect e = cst(16384, 5000); up(&e); ev(e.id, 1); usleep(100000); e.replay.length = 6000; up(&e); usleep(100000); printf("CORE1\n"); struct ff_effect g = cst(16384, 200); up(&g); ev(g.id, 1); usleep(500000); g.replay.length = 300; up(&g); usleep(100000);
	} else if (!strcmp(s, "hammer")) {
		pthread_t t[4]; for (int i = 0; i < 4; i++) pthread_create(t + i, 0, hammer, 0); sleep(atoi(v[3])); stop = 1; for (int i = 0; i < 4; i++) pthread_join(t[i], 0); printf("HAMMER done\n");
	} else if (!strcmp(s, "hold")) { struct ff_effect e = cst(20000, 0); up(&e); ev(e.id, 1); sleep(atoi(v[3])); }
	close(fd); return 0;
}
