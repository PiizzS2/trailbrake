// SPDX-License-Identifier: GPL-2.0-only
/* Emulated Thrustmaster wheel on top of raw-gadget + dummy_hcd.
 * Descriptors and answers are those of a real TMX (TMX-driver wheel.log).
 * usage: emu <tmx|tmx-b65d|tx|tsxw|t150|stubborn>   ; logs to stdout */
#include <errno.h>
#include <fcntl.h>
#include <linux/usb/ch9.h>
#include <linux/usb/raw_gadget.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

typedef unsigned char u8; typedef unsigned short u16;
static u8 rd_generic[] = {0x05,0x01,0x09,0x05,0xA1,0x01,0x15,0x00,0x25,0x01,0x35,0x00,0x45,0x01,0x75,0x01,0x95,0x0D,0x05,0x09,0x19,0x01,0x29,0x0D,0x81,0x02,0x95,0x03,0x81,0x01,0x05,0x01,0x25,0x07,0x46,0x3B,0x01,0x75,0x04,0x95,0x01,0x65,0x14,0x09,0x39,0x81,0x42,0x05,0x01,0x09,0x30,0x15,0x00,0x26,0xFF,0x0F,0x35,0x00,0x46,0xFF,0x0F,0x65,0x00,0x75,0x0C,0x95,0x01,0x81,0x02,0x26,0xFF,0x00,0x46,0xFF,0x00,0x09,0x31,0x09,0x32,0x09,0x35,0x75,0x08,0x95,0x03,0x81,0x02,0x06,0x00,0xFF,0x09,0x20,0x09,0x21,0x09,0x22,0x09,0x23,0x09,0x24,0x09,0x25,0x09,0x26,0x09,0x27,0x09,0x28,0x09,0x29,0x09,0x2A,0x09,0x2B,0x95,0x0C,0x81,0x02,0x0A,0x21,0x26,0x95,0x08,0xB1,0x02,0x0A,0x21,0x26,0x91,0x02,0x26,0xFF,0x03,0x46,0xFF,0x03,0x09,0x2C,0x09,0x2D,0x09,0x2E,0x09,0x2F,0x75,0x10,0x95,0x04,0x81,0x02,0xC0};
static u8 rd_wheel[] = {0x05,0x01,0x09,0x04,0xA1,0x01,0x09,0x01,0xA1,0x00,0x85,0x07,0x09,0x30,0x15,0x00,0x27,0xFF,0xFF,0x00,0x00,0x35,0x00,0x47,0xFF,0xFF,0x00,0x00,0x75,0x10,0x95,0x01,0x81,0x02,0x09,0x31,0x26,0xFF,0x03,0x46,0xFF,0x03,0x81,0x02,0x09,0x35,0x81,0x02,0x09,0x36,0x81,0x02,0x81,0x03,0x05,0x09,0x19,0x01,0x29,0x0D,0x25,0x01,0x45,0x01,0x75,0x01,0x95,0x0D,0x81,0x02,0x75,0x0B,0x95,0x01,0x81,0x03,0x05,0x01,0x09,0x39,0x25,0x07,0x46,0x3B,0x01,0x55,0x00,0x65,0x14,0x75,0x04,0x81,0x42,0x65,0x00,0x81,0x03,0x85,0x0A,0x06,0x00,0xFF,0x09,0x0A,0x75,0x08,0x95,0x0E,0x26,0xFF,0x00,0x46,0xFF,0x00,0x91,0x02,0x85,0x02,0x09,0x02,0x81,0x02,0x09,0x14,0x85,0x14,0x81,0x02,0xC0,0xC0};

static u8 rd_g29[] = {0x05,0x01,0x09,0x04,0xA1,0x01,0xA1,0x02,0x15,0x00,0x25,0x07,0x35,0x00,0x46,0x3b,0x01,0x65,0x14,0x09,0x39,0x75,0x04,0x95,0x01,0x81,0x42,0x65,0x00,0x25,0x01,0x45,0x01,0x05,0x09,0x19,0x01,0x29,0x19,0x75,0x01,0x95,0x19,0x81,0x02,0x95,0x03,0x81,0x03,0x05,0x01,0x15,0x00,0x27,0xff,0xff,0x00,0x00,0x47,0xff,0xff,0x00,0x00,0x09,0x30,0x75,0x10,0x95,0x01,0x81,0x02,0x26,0xff,0x00,0x46,0xff,0x00,0x09,0x32,0x09,0x35,0x09,0x31,0x75,0x08,0x95,0x03,0x81,0x02,0xC0,0xA1,0x02,0x06,0x00,0xff,0x09,0x02,0x95,0x07,0x75,0x08,0x26,0xff,0x00,0x91,0x02,0xC0,0xC0};
static struct timespec t0;
static pthread_mutex_t lm = PTHREAD_MUTEX_INITIALIZER;
static void lg(const char *tag, const u8 *d, int n) {
	struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
	pthread_mutex_lock(&lm);
	printf("%ld.%03ld %s ", (long)t.tv_sec, t.tv_nsec / 1000000, tag);
	for (int i = 0; i < n; i++) printf("%02x", d[i]);
	printf("\n"); fflush(stdout);
	pthread_mutex_unlock(&lm);
}
struct ep0io { struct usb_raw_ep_io io; u8 data[256]; };
static int fd; static u16 pid; static volatile int up, ep_in, ep_out;
static const char *model; static u16 range = 0xd554; static volatile sig_atomic_t inject, quitting;
static int is_gip(u16 p) { return p == 0xb67e || p == 0xb664 || p == 0xb691 || p == 0xc26d || p == 0xb69c; }
static int logi(void) { return pid >> 8 == 0xc2; }
static volatile u16 nx_out; static pthread_t principal;

static u16 next_pid(u16 p, u16 v) {
	if (!strcmp(model, "stubborn")) return 0;
	if (p == 0xb67e && v == 1) return 0xb65d;
	if (p == 0xb664 && v == 1) return 0xb65d;
	if (p == 0xb691 && v == 0xa) return 0xb692;
	if (p == 0xb69c && v == 0xb) return 0xb696;
	if (p == 0xb65d) {
		if (!strncmp(model, "tmx", 3) && v == 7) return 0xb67f;
		if (!strcmp(model, "tx") && v == 4) return 0xb669;
		if (!strcmp(model, "t150") && v == 6) return 0xb677;
		if (!strcmp(model, "tspc") && v == 9) return 0xb689;
	}
	return 0;
}
static void *in_thread(void *a) {
	struct { struct usb_raw_ep_io io; u8 d[64]; } r; int first = 1; u16 pos = 0x8000;
	while (up) {
		if (ep_in < 0) { usleep(2000); continue; }
		memset(&r, 0, sizeof r); r.io.ep = ep_in; r.io.length = 15;
		if (logi()) {	/* G29: hat+25 buttons, X, throttle, brake, clutch */
			if (is_gip(pid)) { usleep(50000); continue; }
			pos += 300; r.io.length = 9; r.d[0] = 8; r.d[1] = pos & 4096 ? 1 : 0; r.d[4] = pos; r.d[5] = pos >> 8;
			r.d[6] = getenv("ANIMAR") ? 255 - (pos >> 7 & 255) : 255; r.d[7] = r.d[8] = 255;
		} else if (first || inject) {
			if (inject) { range = 0x7fff; inject = 0; }
			r.d[0] = 2; r.d[1] = range; r.d[2] = range >> 8; first = 0;
			lg("IN", r.d, 3);
		} else {
			pos += 1; r.d[0] = 7; r.d[1] = pos; r.d[2] = pos >> 8; r.d[3] = r.d[5] = r.d[7] = 0xff; r.d[4] = r.d[6] = r.d[8] = 3; r.d[14] = 0x0f; if (getenv("ANIMAR")) { u16 g = 1023 - (pos * 4 & 1023); r.d[5] = g; r.d[6] = g >> 8; r.d[3] = 800 & 255; r.d[4] = 800 >> 8; r.d[11] = pos & 64 ? 2 : 0; pos += 40; r.d[1] = pos; r.d[2] = pos >> 8; }
		}
		if (ioctl(fd, USB_RAW_IOCTL_EP_WRITE, &r) < 0) { if (errno == ESHUTDOWN || errno == EINTR) break; usleep(2000); }
		usleep(8000);
	}
	return 0;
}
static void *out_thread(void *a) {
	struct { struct usb_raw_ep_io io; u8 d[64]; } r;
	while (up) {
		if (ep_out < 0) { usleep(2000); continue; }
		memset(&r, 0, sizeof r); r.io.ep = ep_out; r.io.length = 32;
		int n = ioctl(fd, USB_RAW_IOCTL_EP_READ, &r);
		if (n < 0) { if (errno == ESHUTDOWN || errno == EINTR) break; usleep(2000); continue; }
		lg("OUT", r.d, n);
		/* "stall" model: refuse the first square wave, as a picky firmware might */
		if (!strcmp(model, "tmx-stall") && n == 15 && r.d[2] == 0x20) { strcpy((char *)model, "tmx-ok"); ioctl(fd, USB_RAW_IOCTL_EP_SET_HALT, ep_out); lg("HALT", r.d, 0); }
		if (pid == 0xc26d && n == 5 && !memcmp(r.d, "\x0f\0\1\1\x42", 5)) { nx_out = 0xc26e; pthread_kill(principal, SIGUSR2); return 0; }
		if (n == 4 && r.d[0] == 0x40 && r.d[1] == 0x11) range = r.d[2] | r.d[3] << 8;
		usleep(4000);	/* bInterval 4; dummy_hcd does not pace by itself */
	}
	return 0;
}
static int enable(int in) {
	struct usb_endpoint_descriptor e = { 7, USB_DT_ENDPOINT, 0, 3, 0, 0 };
	e.bEndpointAddress = in ? (is_gip(pid) ? 0x81 : 0x82) : 1; e.wMaxPacketSize = is_gip(pid) || pid == 0xb65d ? 64 : 32; e.bInterval = in ? (is_gip(pid) ? 4 : 2) : 4;
	int r = ioctl(fd, USB_RAW_IOCTL_EP_ENABLE, &e); if (r < 0) perror("ep_enable"); return r;
}
static int str(u8 *o, const char *s) { int n = strlen(s); o[0] = 2 + 2 * n; o[1] = 3; for (int i = 0; i < n; i++) { o[2 + 2 * i] = s[i]; o[3 + 2 * i] = 0; } return o[0]; }
static void on_usr1(int s) { inject = 1; }

/* one life of the device; returns the next pid, or 0 */
static u16 life(void) {
	struct usb_raw_init in = { .driver_name = "dummy_udc", .device_name = "dummy_udc.0", .speed = USB_SPEED_FULL };
	u16 nx = 0; pthread_t a, b;
	fd = open("/dev/raw-gadget", O_RDWR); if (fd < 0) { perror("raw-gadget"); exit(1); }
	if (ioctl(fd, USB_RAW_IOCTL_INIT, &in) < 0) { perror("init"); exit(1); }
	if (ioctl(fd, USB_RAW_IOCTL_RUN, 0) < 0) { perror("run"); exit(1); }
	up = 1; ep_in = ep_out = -1; u8 p[2] = { pid >> 8, pid }; lg("PLUG", p, 2);
	pthread_create(&a, 0, in_thread, 0); pthread_create(&b, 0, out_thread, 0);
	for (;;) {
		struct { struct usb_raw_event e; struct usb_ctrlrequest c; } ev; ev.e.type = 0; ev.e.length = sizeof ev.c;
		if (ioctl(fd, USB_RAW_IOCTL_EVENT_FETCH, &ev) < 0) { if (errno == EINTR) { if (quitting) break; if (nx_out) { nx = nx_out; nx_out = 0; break; } continue; } break; }
		if (ev.e.type == USB_RAW_EVENT_SUSPEND || ev.e.type == USB_RAW_EVENT_RESUME || ev.e.type == USB_RAW_EVENT_RESET || ev.e.type == USB_RAW_EVENT_DISCONNECT) { u8 t = ev.e.type; lg("EVENT", &t, 1); continue; }
		if (ev.e.type != USB_RAW_EVENT_CONTROL) continue;
		struct ep0io r; memset(&r, 0, sizeof r); int n = -1; struct usb_ctrlrequest *c = &ev.c; int wheel = !is_gip(pid) && pid != 0xb65d;
		if ((c->bRequestType & 0x60) == 0x40) {
			lg("CTRL", (u8 *)c, 8);
			if (c->bRequestType & 0x80) {
				int t150 = !strcmp(model, "t150");
				if (c->bRequest == 73 && !t150 && strcmp(model, "stubborn") && c->wLength == 8) { memcpy(r.data, "\x47\0\x41\0\0\0\x07\x04", 8); n = 8; if (!strcmp(model, "tx")) n = -1; }
				if (c->bRequest == 73 && !strcmp(model, "tspc")) { memcpy(r.data, "\x49\0\x21\0\0\0\x09\x06", 8); n = 16; }
				if (c->bRequest == 73 && t150) { memcpy(r.data, "\x49\0\x21\0\0\0\x06\x03", 8); n = 16; }
				if (c->bRequest == 'V') { r.data[0] = 'V'; r.data[1] = 15; n = 4; }
				if (c->bRequest == 'B' && !is_gip(pid)) { memcpy(r.data, "B\xe8\x03", 3); n = 3; }
				if (c->bRequest == 'N' && !is_gip(pid)) { memcpy(r.data, "N\x14", 2); n = 2; }
			} else if (c->bRequest == 83) {
				nx = next_pid(pid, c->wValue);
				if (nx) break;	/* resets without acknowledging, like the real one */
				r.io.length = 0; ioctl(fd, USB_RAW_IOCTL_EP0_READ, &r); continue;
			}
		} else if (c->bRequest == USB_REQ_GET_DESCRIPTOR) {
			switch (c->wValue >> 8) {
			case USB_DT_DEVICE: { u8 d[18] = { 18, 1, 0, 2, 0, 0, 0, 64, 0x4f, 4, pid, pid >> 8, 0, 1, 1, 2, 0, 1 }; if (logi()) { d[8] = 0x6d; d[9] = 0x04; d[12] = 0; d[13] = 0x89; } if (is_gip(pid)) d[4] = d[5] = d[6] = 0xff; memcpy(r.data, d, 18); n = 18; break; }
			case USB_DT_CONFIG: if (is_gip(pid)) { u8 d[] = { 9, 2, 32, 0, 1, 1, 0, 0xe0, 0x32, 9, 4, 0, 0, 2, 0xff, 0x47, 0xd0, 0, 7, 5, 1, 3, 64, 0, 4, 7, 5, 0x81, 3, 64, 0, 4 }; memcpy(r.data, d, n = sizeof d); }
				else { u8 d[] = { 9, 2, 41, 0, 1, 1, 0, 0xe0, 0x32, 9, 4, 0, 0, 2, 3, 0, 0, 0, 9, 0x21, 0x11, 1, 0, 1, 0x22, 0, 0, 7, 5, 0x82, 3, 64, 0, 2, 7, 5, 1, 3, 64, 0, 4 }; d[25] = logi() ? sizeof rd_g29 : wheel ? sizeof rd_wheel : sizeof rd_generic; if (wheel) d[31] = d[38] = 32; memcpy(r.data, d, n = sizeof d); } break;
			case USB_DT_STRING: switch (c->wValue & 255) { case 0: memcpy(r.data, "\4\3\x09\4", n = 4); break; case 1: n = str(r.data, "Thrustmaster"); break; case 2: n = str(r.data, wheel ? "Thrustmaster TMX Racing Wheel" : pid == 0xb65d ? "Thrustmaster FFB Wheel" : "Thrustmaster TMX GIP Racing Wheel"); } break;
			case 0x22: if (logi()) { memcpy(r.data, rd_g29, n = sizeof rd_g29); break; } n = wheel ? sizeof rd_wheel : sizeof rd_generic; memcpy(r.data, wheel ? rd_wheel : rd_generic, n); break;
			}
		} else if (c->bRequestType == 0 && c->bRequest == USB_REQ_SET_CONFIGURATION) {
			if (ep_in < 0) { int i = enable(1), o = enable(0); ioctl(fd, USB_RAW_IOCTL_VBUS_DRAW, 50); ioctl(fd, USB_RAW_IOCTL_CONFIGURE, 0); ep_in = i; ep_out = o; }
			r.io.length = 0; ioctl(fd, USB_RAW_IOCTL_EP0_READ, &r); continue;
		} else if (!(c->bRequestType & 0x80)) { r.io.length = c->wLength; ioctl(fd, USB_RAW_IOCTL_EP0_READ, &r); continue; }
		if (n < 0) { ioctl(fd, USB_RAW_IOCTL_EP0_STALL, 0); continue; }
		r.io.length = n < c->wLength ? n : c->wLength;
		ioctl(fd, USB_RAW_IOCTL_EP0_WRITE, &r);
	}
	up = 0;
	pthread_kill(a, SIGUSR2); pthread_kill(b, SIGUSR2);
	/* threads may re-enter a blocking ioctl: keep poking them until they leave */
	for (int i = 0; i < 40; i++) { usleep(5000); pthread_kill(a, SIGUSR2); pthread_kill(b, SIGUSR2); }
	close(fd);
	pthread_detach(a); pthread_detach(b);
	lg("UNPLUG", p, 2);
	return nx;
}
static void nop(int s) {}
static void on_term(int s) { quitting = 1; }
int main(int c, char **v) {
	struct sigaction u = { .sa_handler = nop }; sigaction(SIGUSR2, &u, 0);
	struct sigaction i = { .sa_handler = on_usr1, .sa_flags = SA_RESTART }; sigaction(SIGUSR1, &i, 0);
	struct sigaction t = { .sa_handler = on_term }; sigaction(SIGTERM, &t, 0);
	model = v[1]; principal = pthread_self(); clock_gettime(CLOCK_MONOTONIC, &t0);
	pid = !strcmp(model, "g29") ? 0xc24f : !strcmp(model, "g923x") ? 0xc26d : !strcmp(model, "t128x") ? 0xb69c : !strcmp(model, "tspc") ? 0xb65d : !strcmp(model, "tx") ? 0xb664 : !strcmp(model, "tsxw") ? 0xb691 : !strcmp(model, "t150") || !strcmp(model, "tmx-b65d") ? 0xb65d : 0xb67e;
	while (pid && !quitting) { pid = life(); usleep(300000); }
	return 0;
}
