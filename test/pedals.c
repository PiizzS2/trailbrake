// SPDX-License-Identifier: GPL-2.0-only
/* Emulated USB pedal set (three 16-bit axes, no buttons) on raw-gadget + dummy_hcd.
 * usage: pedais <udc number> <vid:pid> <control file> [i]
 * "i": inverted axes, and reports only when something changes
 * The control file holds the three axis values, or "P <axis> <top>" for one full press
 * and release (3 s) timed here; it is read before every report. */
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
#include <unistd.h>

typedef unsigned char u8;
static const u8 rd[] = { 0x05,1, 0x09,4, 0xa1,1, 0x09,1, 0xa1,0, 0x15,0, 0x27,0xff,0xff,0,0, 0x75,16, 0x95,3, 0x09,0x30, 0x09,0x31, 0x09,0x32, 0x81,2, 0xc0, 0xc0 };
static int fd; static volatile int ep = -1, sair;
static const char *ctl; static int inv;

static void *in_thread(void *a)
{
	struct { struct usb_raw_ep_io io; u8 d[8]; } r; unsigned n = 0;
	while (!sair) {
		usleep(8000);
		if (ep < 0) continue;
		int v[3] = { 900, 900, 900 }; FILE *f = fopen(ctl, "r");
		int ax, top; static int seen;
		if (f && fscanf(f, "P %d %d", &ax, &top) == 2) {
			int ms = 8 * seen++;	/* 0.8 s down, 1.4 s held, 0.8 s up */
			int f = ms < 800 ? ms : ms < 2200 ? 800 : ms < 3000 ? 3000 - ms : 0;
			v[ax % 3] = 900 + (long)(top - 900) * f / 800;
		} else {
			seen = 0;
			if (f) { rewind(f); if (fscanf(f, "%d %d %d", v, v + 1, v + 2) != 3) v[0] = v[1] = v[2] = 900; }
		}
		if (f) fclose(f);
		r.io.ep = ep; r.io.flags = 0; r.io.length = 6; n++;
		static int last[3] = { 900, 900, 900 };
		if (inv) { if (!memcmp(last, v, sizeof v)) continue; memcpy(last, v, sizeof v); }
		for (int i = 0; i < 3; i++) { int x = v[i] + (int)((n * 7 + i * 5) % 41) - 20; if (inv) x = 65535 - x; r.d[2 * i] = x; r.d[2 * i + 1] = x >> 8; }	/* load cell noise */
		if (ioctl(fd, USB_RAW_IOCTL_EP_WRITE, &r) < 0 && errno == ESHUTDOWN) break;
	}
	return 0;
}
static void nop(int s) {}
static void term(int s) { sair = 1; }

int main(int c, char **v)
{
	struct usb_raw_init in = { .driver_name = "dummy_udc", .speed = USB_SPEED_FULL };
	unsigned vid, pid; pthread_t t;
	struct sigaction s = { .sa_handler = term }, u = { .sa_handler = nop }; sigaction(SIGTERM, &s, 0); sigaction(SIGUSR2, &u, 0);
	sscanf(v[2], "%x:%x", &vid, &pid); ctl = v[3]; inv = c > 4;
	snprintf((char *)in.device_name, sizeof in.device_name, "dummy_udc.%s", v[1]);
	fd = open("/dev/raw-gadget", O_RDWR);
	if (fd < 0 || ioctl(fd, USB_RAW_IOCTL_INIT, &in) < 0 || ioctl(fd, USB_RAW_IOCTL_RUN, 0) < 0) { perror("raw-gadget"); return 1; }
	pthread_create(&t, 0, in_thread, 0);
	while (!sair) {
		struct { struct usb_raw_event e; struct usb_ctrlrequest c; } ev; struct { struct usb_raw_ep_io io; u8 d[256]; } r;
		ev.e.type = 0; ev.e.length = sizeof ev.c;
		if (ioctl(fd, USB_RAW_IOCTL_EVENT_FETCH, &ev) < 0) { if (errno == EINTR) continue; break; }
		if (ev.e.type != USB_RAW_EVENT_CONTROL) continue;
		struct usb_ctrlrequest *q = &ev.c; int n = -1; memset(&r, 0, sizeof r);
		if (q->bRequest == USB_REQ_GET_DESCRIPTOR && q->bRequestType & 0x80) switch (q->wValue >> 8) {
		case USB_DT_DEVICE: { u8 d[18] = { 18, 1, 0, 2, 0, 0, 0, 64, vid, vid >> 8, pid, pid >> 8, 0, 1, 1, 2, 0, 1 }; memcpy(r.d, d, n = 18); break; }
		case USB_DT_CONFIG: { u8 d[] = { 9, 2, 34, 0, 1, 1, 0, 0x80, 50, 9, 4, 0, 0, 1, 3, 0, 0, 0, 9, 0x21, 0x11, 1, 0, 1, 0x22, sizeof rd, 0, 7, 5, 0x81, 3, 8, 0, 4 }; memcpy(r.d, d, n = sizeof d); break; }
		case USB_DT_STRING: if (!(q->wValue & 255)) memcpy(r.d, "\4\3\x09\4", n = 4); else { const char *p = (q->wValue & 255) == 1 ? "Acme" : "Load Cell Pedals"; n = 2 + 2 * strlen(p); r.d[0] = n; r.d[1] = 3; for (int i = 0; p[i]; i++) r.d[2 + 2 * i] = p[i]; } break;
		case 0x22: memcpy(r.d, rd, n = sizeof rd);
		} else if (!q->bRequestType && q->bRequest == USB_REQ_SET_CONFIGURATION) {
			if (ep < 0) { struct usb_endpoint_descriptor e = { 7, USB_DT_ENDPOINT, 0x81, 3, 8, 4 }; int i = ioctl(fd, USB_RAW_IOCTL_EP_ENABLE, &e); ioctl(fd, USB_RAW_IOCTL_VBUS_DRAW, 50); ioctl(fd, USB_RAW_IOCTL_CONFIGURE, 0); ep = i; }
			r.io.length = 0; ioctl(fd, USB_RAW_IOCTL_EP0_READ, &r); continue;
		} else if (!(q->bRequestType & 0x80)) { r.io.length = q->wLength; ioctl(fd, USB_RAW_IOCTL_EP0_READ, &r); continue; }
		if (n < 0) { ioctl(fd, USB_RAW_IOCTL_EP0_STALL, 0); continue; }
		r.io.length = n < q->wLength ? n : q->wLength; ioctl(fd, USB_RAW_IOCTL_EP0_WRITE, &r);
	}
	sair = 1; for (int i = 0; i < 20; i++) { pthread_kill(t, SIGUSR2); usleep(5000); }
	return 0;
}
