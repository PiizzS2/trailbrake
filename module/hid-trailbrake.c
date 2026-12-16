// SPDX-License-Identifier: GPL-2.0-only
/*
 * Force feedback driver for Thrustmaster TMX / TMX Pro and T150 wheels.
 *
 * Copyright (C) 2026 Piizz
 *
 * These wheels speak the Immersion "I-Force 2.0" protocol over USB HID; see
 * Documentation/input/devices/iforce-protocol.rst in the kernel tree. The
 * parameters used here were checked against USB captures of the Windows
 * driver published by the t150_driver and TMX-driver projects.
 *
 * Every command goes through one interrupt OUT URB. Callers only update the
 * state we want the wheel to have and mark what changed; the URB completion
 * handler picks the next packet. That way a game updating an effect at 1 kHz
 * can never queue up stale forces behind a 250 packet/s endpoint, and nothing
 * here sleeps in the atomic context the input core calls us from.
 *
 * Based on the work of:
 *   Dario Pagani and contributors  - t150_driver (GPL-2.0)
 *   Edward Way                     - TMX-driver USB logs
 *   Johann Deneux, Vojtech Pavlik  - iforce driver and protocol notes
 */
#include <linux/bug.h>
#include <linux/hid.h>
#include <linux/input.h>
#include <linux/fixp-arith.h>
#include <linux/jiffies.h>
#include <linux/math.h>
#include <linux/module.h>
#include <linux/slab.h>
#include <linux/spinlock.h>
#include <linux/usb.h>
#include <linux/wait.h>
#include <linux/workqueue.h>
#if __has_include(<linux/unaligned.h>)
#include <linux/unaligned.h>
#else
#include <asm/unaligned.h>	/* before 6.12 */
#endif

#define TMW_VENDOR_ID		0x044f
#define TMW_PID_T150		0xb677
#define TMW_PID_TMX		0xb67f

#define TMW_REPORT_STATUS	0x02	/* current range, sent by the wheel */
#define TMW_REPORT_INPUT	0x07

/* Pedals inside the input report: 10 bits each, 1023 when released */
#define TMW_INPUT_BRAKE		3
#define TMW_INPUT_THROTTLE	5
#define TMW_INPUT_CLUTCH	7
#define TMW_PEDAL_MAX		1023

/* Vendor control requests; the letter is echoed as first byte of the answer */
#define TMW_REQ_VERSION		'V'
#define TMW_REQ_N_EFFECTS	'N'
#define TMW_REQ_RAM		'B'

#define TMW_CTL_TIMEOUT		1000	/* ms */
#define TMW_DRAIN_TIMEOUT	200	/* ms */
#define TMW_OUT_LEN		32
#define TMW_PKT_MAX		15

#define TMW_MAX_EFFECTS		32
#define TMW_FALLBACK_EFFECTS	16	/* when the wheel does not tell us */

/* Wheel memory per effect: one parameter block and one envelope block */
#define TMW_SLOT_SIZE		0x1c
#define TMW_PARAM_ADDR(id)	((id) * TMW_SLOT_SIZE + 0x0e)
#define TMW_ENV_ADDR(id)	((id) * TMW_SLOT_SIZE + 0x1c)

#define TMW_OP_CORE		0x01
#define TMW_OP_ENVELOPE		0x02
#define TMW_OP_CONSTANT		0x03
#define TMW_OP_PERIODIC		0x04
#define TMW_OP_CONDITION	0x05
#define TMW_OP_SET		0x40
#define TMW_OP_PLAY		0x41
#define TMW_OP_STATE		0x42
#define TMW_OP_GAIN		0x43

#define TMW_SET_SPRING_FORCE	0x03
#define TMW_SET_SPRING_ENABLE	0x04
#define TMW_SET_RANGE		0x11

#define TMW_STATE_OFF		0x00
#define TMW_STATE_ON		0x04
#define TMW_STATE_ON_STOP_ALL	0x05

#define TMW_WAVE_CONSTANT	0x00
#define TMW_WAVE_SQUARE		0x20
#define TMW_WAVE_TRIANGLE	0x21
#define TMW_WAVE_SINE		0x22
#define TMW_WAVE_SAW_UP		0x23
#define TMW_WAVE_SAW_DOWN	0x24
#define TMW_WAVE_SPRING		0x40
#define TMW_WAVE_DAMPER		0x41	/* Windows uses it for friction/inertia too */

#define TMW_GAIN_FULL		0x80
#define TMW_CONSTANT_FULL	64	/* what the Windows driver sends at 100% */

/* 0xffff always means 1080 degrees, even on the TMX which stops at 900 */
#define TMW_RANGE_SCALE		1080
#define TMW_RANGE_MIN		270

static unsigned int gain = 75;
module_param(gain, uint, 0444);
MODULE_PARM_DESC(gain, "Initial force feedback gain, 0-100 (default 75, like Windows)");

static unsigned int range;
module_param(range, uint, 0444);
MODULE_PARM_DESC(range, "Initial rotation range in degrees (default: the wheel's maximum)");

static unsigned int autocenter;
module_param(autocenter, uint, 0444);
MODULE_PARM_DESC(autocenter, "Initial autocenter force, 0-100 (default 0)");

struct tmw_info {
	const char *name;
	unsigned int max_range;
};

static const struct tmw_info tmw_t150 = { "T150", 1080 };
static const struct tmw_info tmw_tmx = { "TMX", 900 };

/* Pending work, global. Sent in this order, before any effect. */
enum {
	TMW_G_STOP_ALL,
	TMW_G_OFF,
	TMW_G_ON,
	TMW_G_GAIN,
	TMW_G_RANGE,
	TMW_G_SPRING_FORCE,
	TMW_G_SPRING_ENABLE,
};

/* Pending work, per effect. Sent in this order. */
enum {
	TMW_E_STOP,
	TMW_E_ENVELOPE,
	TMW_E_PARAMS,
	TMW_E_CORE,
	TMW_E_PLAY,
};

/* User level of each kind of effect, in percent */
enum {
	TMW_L_CONSTANT,
	TMW_L_PERIODIC,
	TMW_L_SPRING,
	TMW_L_DAMPER,
	TMW_L_FRICTION,
	TMW_L_COUNT
};

/* Same values as hid-lg4ff, which Oversteer follows */
enum {
	TMW_COMBINE_NONE,
	TMW_COMBINE_BRAKE,
	TMW_COMBINE_CLUTCH,
};

#define TMW_E_UPLOAD	(BIT(TMW_E_ENVELOPE) | BIT(TMW_E_PARAMS) | BIT(TMW_E_CORE))

struct tmw_packet {
	u8 len;
	u8 data[TMW_PKT_MAX];
};

struct tmw_effect {
	unsigned long dirty;
	struct tmw_packet envelope;
	struct tmw_packet params;
	struct tmw_packet core;
	struct ff_effect source;	/* as the game sent it, before our levels */

	bool uploaded;
	bool playing;
	u8 count;		/* repetitions requested by the last play */
	u16 length;		/* ms, 0 = endless */
	u16 delay;		/* ms */
	unsigned long end;	/* jiffies, when length != 0 */
};

struct tmw {
	struct hid_device *hdev;
	struct usb_device *udev;
	const struct tmw_info *info;
	u8 version;
	unsigned int n_effects;

	struct urb *urb;
	u8 *buf;
	struct work_struct unstall_work;
	wait_queue_head_t idle;

	spinlock_t lock;	/* everything below */
	bool urb_busy;
	bool stopped;		/* removed or suspended: submit nothing */
	bool stalled;		/* the wheel refused a packet, being cleared */
	bool opened;
	unsigned long dirty;
	unsigned int next_effect;
	u16 range_raw;
	u16 gain;		/* set by the user (sysfs) */
	u16 app_gain;		/* set by the game (FF_GAIN) */
	u16 spring;
	u8 levels[TMW_L_COUNT];
	u8 combine;
	struct tmw_effect effects[TMW_MAX_EFFECTS];
};

static struct tmw *tmw_from_input(struct input_dev *input)
{
	struct hid_device *hdev = input_get_drvdata(input);

	return hid_get_drvdata(hdev);
}

/* ---------------------------------------------------------------- output */

static unsigned int tmw_build_global(struct tmw *tmw, unsigned int what, u8 *p)
{
	switch (what) {
	case TMW_G_STOP_ALL:
	case TMW_G_OFF:
	case TMW_G_ON:
		p[0] = TMW_OP_STATE;
		p[1] = what == TMW_G_STOP_ALL ? TMW_STATE_ON_STOP_ALL :
		       what == TMW_G_ON ? TMW_STATE_ON : TMW_STATE_OFF;
		return 2;
	case TMW_G_GAIN:
		p[0] = TMW_OP_GAIN;
		p[1] = DIV_ROUND_CLOSEST_ULL((u64)tmw->gain * tmw->app_gain *
					     TMW_GAIN_FULL, 0xffffULL * 0xffff);
		return 2;
	case TMW_G_RANGE:
		p[0] = TMW_OP_SET;
		p[1] = TMW_SET_RANGE;
		put_unaligned_le16(tmw->range_raw, p + 2);
		return 4;
	case TMW_G_SPRING_FORCE:
		p[0] = TMW_OP_SET;
		p[1] = TMW_SET_SPRING_FORCE;
		put_unaligned_le16(DIV_ROUND_CLOSEST(tmw->spring * 100, 0xffff), p + 2);
		return 4;
	case TMW_G_SPRING_ENABLE:
		p[0] = TMW_OP_SET;
		p[1] = TMW_SET_SPRING_ENABLE;
		put_unaligned_le16(tmw->spring ? 1 : 0, p + 2);
		return 4;
	}

	return 0;
}

static unsigned int tmw_build_effect(struct tmw_effect *e, unsigned int id,
				     unsigned int what, u8 *p)
{
	const struct tmw_packet *pkt = NULL;

	switch (what) {
	case TMW_E_STOP:
	case TMW_E_PLAY:
		p[0] = TMW_OP_PLAY;
		p[1] = id;
		p[2] = what == TMW_E_PLAY ? 0x41 : 0x00;
		p[3] = what == TMW_E_PLAY ? e->count : 1;
		return 4;
	case TMW_E_ENVELOPE:
		pkt = &e->envelope;
		break;
	case TMW_E_PARAMS:
		pkt = &e->params;
		break;
	case TMW_E_CORE:
		pkt = &e->core;
		break;
	}

	if (!pkt)
		return 0;

	memcpy(p, pkt->data, pkt->len);
	return pkt->len;
}

/* Fill tmw->buf with the most urgent pending packet. Returns 0 if none. */
static unsigned int tmw_next_packet(struct tmw *tmw)
{
	unsigned int i, what;

	if (tmw->dirty) {
		what = __ffs(tmw->dirty);
		__clear_bit(what, &tmw->dirty);
		return tmw_build_global(tmw, what, tmw->buf);
	}

	/* Round robin, so a busy effect cannot starve the others */
	for (i = 0; i < tmw->n_effects; i++) {
		unsigned int id = (tmw->next_effect + i) % tmw->n_effects;
		struct tmw_effect *e = &tmw->effects[id];

		if (!e->dirty)
			continue;

		what = __ffs(e->dirty);
		__clear_bit(what, &e->dirty);
		/* Finish this effect before moving on to the next one */
		tmw->next_effect = e->dirty ? id : id + 1;
		return tmw_build_effect(e, id, what, tmw->buf);
	}

	return 0;
}

static void tmw_forget_effects(struct tmw *tmw)
{
	unsigned int i;

	for (i = 0; i < tmw->n_effects; i++)
		tmw->effects[i].dirty = 0;
}

static void tmw_kick(struct tmw *tmw)
{
	unsigned int len;
	int ret;

	lockdep_assert_held(&tmw->lock);

	if (tmw->urb_busy || tmw->stopped || tmw->stalled)
		return;

	len = tmw_next_packet(tmw);
	if (!len)
		return;

	tmw->urb->transfer_buffer_length = len;
	ret = usb_submit_urb(tmw->urb, GFP_ATOMIC);
	if (ret) {
		if (ret == -ENODEV || ret == -ENOENT || ret == -ESHUTDOWN) {
			/* Unplugged, nobody is listening any more */
			tmw->dirty = 0;
			tmw_forget_effects(tmw);
		} else {
			hid_warn_ratelimited(tmw->hdev, "failed to send command: %d\n", ret);
		}
		return;
	}
	tmw->urb_busy = true;
}

static void tmw_urb_complete(struct urb *urb)
{
	struct tmw *tmw = urb->context;
	unsigned long flags;

	spin_lock_irqsave(&tmw->lock, flags);
	tmw->urb_busy = false;

	switch (urb->status) {
	case 0:
		break;
	case -ENOENT:
	case -ECONNRESET:
	case -ESHUTDOWN:
	case -ENODEV:
		/* Cancelled or unplugged */
		goto out;
	case -EPIPE:
		/* Nothing gets through until the halt is cleared, which sleeps */
		hid_warn_ratelimited(tmw->hdev, "wheel refused command %*ph\n",
				     (int)min(urb->transfer_buffer_length, 4U), tmw->buf);
		tmw->stalled = true;
		schedule_work(&tmw->unstall_work);
		goto out;
	default:
		hid_warn_ratelimited(tmw->hdev, "command failed: %d\n", urb->status);
		break;
	}

	tmw_kick(tmw);
out:
	if (!tmw->urb_busy)
		wake_up(&tmw->idle);
	spin_unlock_irqrestore(&tmw->lock, flags);
}

static void tmw_unstall(struct work_struct *work)
{
	struct tmw *tmw = container_of(work, struct tmw, unstall_work);
	unsigned long flags;

	usb_clear_halt(tmw->udev, tmw->urb->pipe);

	spin_lock_irqsave(&tmw->lock, flags);
	tmw->stalled = false;
	tmw_kick(tmw);
	spin_unlock_irqrestore(&tmw->lock, flags);
}

static void tmw_mark(struct tmw *tmw, unsigned long what)
{
	unsigned long flags;

	spin_lock_irqsave(&tmw->lock, flags);
	tmw->dirty |= what;
	tmw_kick(tmw);
	spin_unlock_irqrestore(&tmw->lock, flags);
}

/* Let go of the wheel, so it does not keep pulling on its own, then go quiet */
static void tmw_stop_output(struct tmw *tmw)
{
	unsigned long flags;

	spin_lock_irqsave(&tmw->lock, flags);
	tmw_forget_effects(tmw);
	tmw->dirty = BIT(TMW_G_STOP_ALL) | BIT(TMW_G_OFF);
	tmw_kick(tmw);
	spin_unlock_irqrestore(&tmw->lock, flags);

	wait_event_timeout(tmw->idle,
			   !READ_ONCE(tmw->urb_busy) && !READ_ONCE(tmw->dirty),
			   msecs_to_jiffies(TMW_DRAIN_TIMEOUT));

	spin_lock_irqsave(&tmw->lock, flags);
	tmw->stopped = true;
	spin_unlock_irqrestore(&tmw->lock, flags);

	usb_kill_urb(tmw->urb);
	cancel_work_sync(&tmw->unstall_work);
	/* If the work never got to run, do not stay stalled after a resume */
	tmw->stalled = false;
}

/* -------------------------------------------------------- force feedback */

static void tmw_build_envelope(struct tmw_packet *pkt, unsigned int id,
			       const struct ff_envelope *env, unsigned int full)
{
	u8 *p = pkt->data;

	p[0] = TMW_OP_ENVELOPE;
	put_unaligned_le16(TMW_ENV_ADDR(id), p + 1);
	put_unaligned_le16(env->attack_length, p + 3);
	p[5] = min_t(u32, env->attack_level, 0x7fff) * full / 0x7fff;
	put_unaligned_le16(env->fade_length, p + 6);
	p[8] = min_t(u32, env->fade_level, 0x7fff) * full / 0x7fff;
	pkt->len = 9;
}

static void tmw_build_condition(struct tmw_effect *e, unsigned int id,
				const struct ff_condition_effect *c, bool spring,
				unsigned int level)
{
	/* Saturation limits the Windows driver uses: wheel axis, unused axis */
	const u8 sat = spring ? 0x54 : 0x64;
	const u8 sat_unused = spring ? 0x46 : 0x64;
	u8 *p = e->params.data;

	p[0] = TMW_OP_CONDITION;
	put_unaligned_le16(TMW_PARAM_ADDR(id), p + 1);
	/* Slope and limit together, so the whole curve shrinks evenly */
	p[3] = (s8)(c->right_coeff * (int)level / 0x7fff);
	p[4] = (s8)(c->left_coeff * (int)level / 0x7fff);
	put_unaligned_le16((s16)(c->center * 500 / 0x7fff), p + 5);
	put_unaligned_le16((u32)c->deadband * 1000 / 0xffff, p + 7);
	p[9] = (u32)c->right_saturation * sat / 0xffff * level / 100;
	p[10] = (u32)c->left_saturation * sat / 0xffff * level / 100;
	e->params.len = 11;

	/* The second block describes an axis the wheel does not have */
	p = e->envelope.data;
	p[0] = TMW_OP_CONDITION;
	put_unaligned_le16(TMW_ENV_ADDR(id), p + 1);
	p[9] = sat_unused;
	p[10] = sat;
	e->envelope.len = 11;
}

static int tmw_build_packets(struct tmw_effect *e, const struct ff_effect *ff,
			     const u8 *levels)
{
	unsigned int id = ff->id;
	u8 *p = e->params.data;
	s32 level;
	u8 wave;

	switch (ff->type) {
	case FF_CONSTANT:
		/* Project the 2D direction on the wheel's only axis */
		level = ff->u.constant.level *
			fixp_sin16(((u32)ff->direction * 360) >> 16);
		level = (level >> 15) * levels[TMW_L_CONSTANT] / 100;
		level = DIV_ROUND_CLOSEST(level * TMW_CONSTANT_FULL, 0x7fff);

		p[0] = TMW_OP_CONSTANT;
		put_unaligned_le16(TMW_PARAM_ADDR(id), p + 1);
		p[3] = (s8)clamp(level, -TMW_CONSTANT_FULL, TMW_CONSTANT_FULL);
		e->params.len = 4;

		tmw_build_envelope(&e->envelope, id, &ff->u.constant.envelope,
				   TMW_CONSTANT_FULL * levels[TMW_L_CONSTANT] / 100);
		wave = TMW_WAVE_CONSTANT;
		break;

	case FF_PERIODIC:
		switch (ff->u.periodic.waveform) {
		case FF_SQUARE:
			wave = TMW_WAVE_SQUARE;
			break;
		case FF_TRIANGLE:
			wave = TMW_WAVE_TRIANGLE;
			break;
		case FF_SINE:
			wave = TMW_WAVE_SINE;
			break;
		case FF_SAW_UP:
			wave = TMW_WAVE_SAW_UP;
			break;
		case FF_SAW_DOWN:
			wave = TMW_WAVE_SAW_DOWN;
			break;
		default:
			return -EINVAL;
		}

		p[0] = TMW_OP_PERIODIC;
		put_unaligned_le16(TMW_PARAM_ADDR(id), p + 1);
		level = levels[TMW_L_PERIODIC];
		p[3] = (s8)(ff->u.periodic.magnitude * level / 100 * 127 / 0x7fff);
		p[4] = (s8)(ff->u.periodic.offset * level / 100 * 127 / 0x7fff);
		p[5] = ff->u.periodic.phase >> 8;
		put_unaligned_le16(ff->u.periodic.period, p + 6);
		e->params.len = 8;

		tmw_build_envelope(&e->envelope, id, &ff->u.periodic.envelope,
				   127 * level / 100);
		break;

	case FF_SPRING:
		tmw_build_condition(e, id, &ff->u.condition[0], true,
				    levels[TMW_L_SPRING]);
		wave = TMW_WAVE_SPRING;
		break;

	case FF_DAMPER:
	case FF_FRICTION:
	case FF_INERTIA:
		tmw_build_condition(e, id, &ff->u.condition[0], false,
				    levels[ff->type == FF_FRICTION ? TMW_L_FRICTION :
								     TMW_L_DAMPER]);
		wave = TMW_WAVE_DAMPER;
		break;

	default:
		return -EINVAL;
	}

	p = e->core.data;
	p[0] = TMW_OP_CORE;
	p[1] = id;
	p[2] = wave;
	p[3] = 0x40;		/* X axis only, no trigger button */
	put_unaligned_le16(ff->replay.length ?: 0xffff, p + 4);
	p[6] = 0;		/* direction: already in the level */
	put_unaligned_le16(0, p + 7);
	put_unaligned_le16(TMW_PARAM_ADDR(id), p + 9);
	put_unaligned_le16(TMW_ENV_ADDR(id), p + 11);
	put_unaligned_le16(ff->replay.delay, p + 13);
	e->core.len = 15;

	e->length = ff->replay.length;
	e->delay = ff->replay.delay;
	e->source = *ff;

	return 0;
}

static bool tmw_packet_differs(const struct tmw_packet *a, const struct tmw_packet *b)
{
	return a->len != b->len || memcmp(a->data, b->data, a->len);
}

static bool tmw_is_playing(const struct tmw_effect *e)
{
	return e->playing && (!e->length || time_before(jiffies, e->end));
}

static int tmw_ff_upload(struct input_dev *input, struct ff_effect *ff,
			 struct ff_effect *old)
{
	struct tmw *tmw = tmw_from_input(input);
	struct tmw_effect *e = &tmw->effects[ff->id];
	struct tmw_effect new = {};
	unsigned long flags;
	int ret;

	spin_lock_irqsave(&tmw->lock, flags);

	ret = tmw_build_packets(&new, ff, tmw->levels);
	if (ret)
		goto out;

	if (!old) {
		/* New effect in a recycled slot; a pending stop must survive */
		new.dirty = TMW_E_UPLOAD | (e->dirty & BIT(TMW_E_STOP));
		*e = new;
	} else {
		if (tmw_packet_differs(&e->envelope, &new.envelope))
			__set_bit(TMW_E_ENVELOPE, &e->dirty);
		if (tmw_packet_differs(&e->params, &new.params))
			__set_bit(TMW_E_PARAMS, &e->dirty);
		if (tmw_packet_differs(&e->core, &new.core)) {
			__set_bit(TMW_E_CORE, &e->dirty);
			/* Redefining an effect stops it on the wheel */
			if (tmw_is_playing(e))
				__set_bit(TMW_E_PLAY, &e->dirty);
		}
		e->envelope = new.envelope;
		e->params = new.params;
		e->core = new.core;
		e->length = new.length;
		e->delay = new.delay;
		e->source = new.source;
	}
	e->uploaded = true;

	tmw_kick(tmw);
out:
	spin_unlock_irqrestore(&tmw->lock, flags);

	return ret;
}

/* Apply a new level right away, also to the effects a game already sent */
static void tmw_set_level(struct tmw *tmw, unsigned int which, u8 value)
{
	unsigned long flags;
	unsigned int i;

	spin_lock_irqsave(&tmw->lock, flags);
	tmw->levels[which] = value;

	for (i = 0; i < tmw->n_effects; i++) {
		struct tmw_effect *e = &tmw->effects[i];
		struct tmw_effect new = {};

		if (!e->uploaded || tmw_build_packets(&new, &e->source, tmw->levels))
			continue;
		if (tmw_packet_differs(&e->envelope, &new.envelope))
			__set_bit(TMW_E_ENVELOPE, &e->dirty);
		if (tmw_packet_differs(&e->params, &new.params))
			__set_bit(TMW_E_PARAMS, &e->dirty);
		e->envelope = new.envelope;
		e->params = new.params;
	}
	tmw_kick(tmw);
	spin_unlock_irqrestore(&tmw->lock, flags);
}

static int tmw_ff_erase(struct input_dev *input, int id)
{
	struct tmw *tmw = tmw_from_input(input);
	struct tmw_effect *e = &tmw->effects[id];
	unsigned long flags;

	/* The input core has already asked us to stop it */
	spin_lock_irqsave(&tmw->lock, flags);
	e->dirty &= BIT(TMW_E_STOP);
	e->uploaded = false;
	e->playing = false;
	spin_unlock_irqrestore(&tmw->lock, flags);

	return 0;
}

/* Called with interrupts off and dev->event_lock held */
static int tmw_ff_playback(struct input_dev *input, int id, int value)
{
	struct tmw *tmw = tmw_from_input(input);
	struct tmw_effect *e = &tmw->effects[id];
	unsigned long flags;

	spin_lock_irqsave(&tmw->lock, flags);
	if (value > 0) {
		e->count = min(value, 0xff);
		e->playing = true;
		e->end = jiffies + msecs_to_jiffies(e->delay + e->length * e->count);
		__set_bit(TMW_E_PLAY, &e->dirty);
	} else {
		e->playing = false;
		__clear_bit(TMW_E_PLAY, &e->dirty);
		__set_bit(TMW_E_STOP, &e->dirty);
	}
	tmw_kick(tmw);
	spin_unlock_irqrestore(&tmw->lock, flags);

	return 0;
}

static void tmw_ff_set_gain(struct input_dev *input, u16 value)
{
	struct tmw *tmw = tmw_from_input(input);
	unsigned long flags;

	spin_lock_irqsave(&tmw->lock, flags);
	tmw->app_gain = value;
	__set_bit(TMW_G_GAIN, &tmw->dirty);
	tmw_kick(tmw);
	spin_unlock_irqrestore(&tmw->lock, flags);
}

static void tmw_set_spring(struct tmw *tmw, u16 value)
{
	unsigned long flags;

	spin_lock_irqsave(&tmw->lock, flags);
	tmw->spring = value;
	tmw->dirty |= BIT(TMW_G_SPRING_FORCE) | BIT(TMW_G_SPRING_ENABLE);
	tmw_kick(tmw);
	spin_unlock_irqrestore(&tmw->lock, flags);
}

static void tmw_ff_set_autocenter(struct input_dev *input, u16 value)
{
	tmw_set_spring(tmw_from_input(input), value);
}

/* ----------------------------------------------------------------- input */

static int tmw_input_open(struct input_dev *input)
{
	struct tmw *tmw = tmw_from_input(input);
	unsigned long flags;
	int ret;

	/*
	 * HID would let the device autosuspend between two input reports. With
	 * forces playing that must not happen (TLP and powertop enable it).
	 */
	ret = hid_hw_power(tmw->hdev, PM_HINT_FULLON);
	if (ret < 0)
		return ret;

	ret = hid_hw_open(tmw->hdev);
	if (ret) {
		hid_hw_power(tmw->hdev, PM_HINT_NORMAL);
		return ret;
	}

	spin_lock_irqsave(&tmw->lock, flags);
	tmw->opened = true;
	__clear_bit(TMW_G_OFF, &tmw->dirty);
	__set_bit(TMW_G_ON, &tmw->dirty);
	tmw_kick(tmw);
	spin_unlock_irqrestore(&tmw->lock, flags);

	return 0;
}

static void tmw_input_close(struct input_dev *input)
{
	struct tmw *tmw = tmw_from_input(input);
	unsigned long flags;
	unsigned int i;

	spin_lock_irqsave(&tmw->lock, flags);
	tmw->opened = false;
	tmw_forget_effects(tmw);
	for (i = 0; i < tmw->n_effects; i++)
		tmw->effects[i].playing = false;
	/* The next game starts from the user's own gain */
	tmw->app_gain = 0xffff;
	__clear_bit(TMW_G_ON, &tmw->dirty);
	tmw->dirty |= BIT(TMW_G_STOP_ALL) | BIT(TMW_G_OFF) | BIT(TMW_G_GAIN);
	tmw_kick(tmw);
	spin_unlock_irqrestore(&tmw->lock, flags);

	hid_hw_close(tmw->hdev);
	hid_hw_power(tmw->hdev, PM_HINT_NORMAL);
}

static const unsigned short tmw_ff_bits[] = {
	FF_CONSTANT,
	FF_PERIODIC, FF_SQUARE, FF_TRIANGLE, FF_SINE, FF_SAW_UP, FF_SAW_DOWN,
	FF_SPRING, FF_DAMPER, FF_FRICTION, FF_INERTIA,
	FF_GAIN, FF_AUTOCENTER,
};

/* Runs before the input device is registered, so games see it complete */
static int tmw_input_configured(struct hid_device *hdev, struct hid_input *hidinput)
{
	struct tmw *tmw = hid_get_drvdata(hdev);
	struct input_dev *input = hidinput->input;
	unsigned int i;
	int ret;

	if (!test_bit(ABS_X, input->absbit))
		return 0;

	/*
	 * HID assumes a worn out joystick and adds a dead zone (flat) and a
	 * noise filter (fuzz). A wheel needs neither.
	 */
	for (i = ABS_X; i < ABS_HAT0X; i++) {
		if (test_bit(i, input->absbit)) {
			input_abs_set_fuzz(input, i, 0);
			input_abs_set_flat(input, i, 0);
		}
	}

	for (i = 0; i < ARRAY_SIZE(tmw_ff_bits); i++)
		input_set_capability(input, EV_FF, tmw_ff_bits[i]);

	ret = input_ff_create(input, tmw->n_effects);
	if (ret) {
		hid_err(hdev, "failed to create force feedback device: %d\n", ret);
		return ret;
	}

	input->ff->upload = tmw_ff_upload;
	input->ff->erase = tmw_ff_erase;
	input->ff->playback = tmw_ff_playback;
	input->ff->set_gain = tmw_ff_set_gain;
	input->ff->set_autocenter = tmw_ff_set_autocenter;
	input->open = tmw_input_open;
	input->close = tmw_input_close;

	return 0;
}

/*
 * Put two pedals on the throttle axis, for old games that only read one:
 * centred at rest, throttle one way and the other pedal the other way.
 */
static void tmw_combine_pedals(u8 *data, unsigned int other)
{
	u16 throttle = get_unaligned_le16(data + TMW_INPUT_THROTTLE);
	u16 second = get_unaligned_le16(data + other);

	throttle = min(throttle, TMW_PEDAL_MAX);
	second = min(second, TMW_PEDAL_MAX);
	put_unaligned_le16((TMW_PEDAL_MAX + throttle - second) / 2,
			   data + TMW_INPUT_THROTTLE);
	put_unaligned_le16(TMW_PEDAL_MAX, data + other);
}

static int tmw_raw_event(struct hid_device *hdev, struct hid_report *report,
			 u8 *data, int size)
{
	struct tmw *tmw = hid_get_drvdata(hdev);
	unsigned long flags;

	if (data[0] == TMW_REPORT_INPUT && size >= TMW_INPUT_CLUTCH + 2) {
		switch (READ_ONCE(tmw->combine)) {
		case TMW_COMBINE_BRAKE:
			tmw_combine_pedals(data, TMW_INPUT_BRAKE);
			break;
		case TMW_COMBINE_CLUTCH:
			tmw_combine_pedals(data, TMW_INPUT_CLUTCH);
			break;
		}
		return 0;
	}

	if (data[0] != TMW_REPORT_STATUS || size < 3)
		return 0;

	/*
	 * The range can also be changed with the buttons on the wheel. Ignore
	 * the report if we are about to set a new one ourselves.
	 */
	spin_lock_irqsave(&tmw->lock, flags);
	if (!test_bit(TMW_G_RANGE, &tmw->dirty))
		WRITE_ONCE(tmw->range_raw, get_unaligned_le16(data + 1));
	spin_unlock_irqrestore(&tmw->lock, flags);

	return 0;
}

/* ----------------------------------------------------------------- sysfs */

static u16 tmw_range_to_raw(unsigned int degrees)
{
	return DIV_ROUND_CLOSEST(degrees * 0xffff, TMW_RANGE_SCALE);
}

static ssize_t range_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	struct tmw *tmw = dev_get_drvdata(dev);

	return sysfs_emit(buf, "%u\n",
			  DIV_ROUND_CLOSEST(READ_ONCE(tmw->range_raw) * TMW_RANGE_SCALE, 0xffff));
}

static ssize_t range_store(struct device *dev, struct device_attribute *attr,
			   const char *buf, size_t count)
{
	struct tmw *tmw = dev_get_drvdata(dev);
	unsigned long flags;
	unsigned int value;
	int ret;

	ret = kstrtouint(buf, 10, &value);
	if (ret)
		return ret;

	value = clamp(value, TMW_RANGE_MIN, tmw->info->max_range);

	spin_lock_irqsave(&tmw->lock, flags);
	WRITE_ONCE(tmw->range_raw, tmw_range_to_raw(value));
	__set_bit(TMW_G_RANGE, &tmw->dirty);
	tmw_kick(tmw);
	spin_unlock_irqrestore(&tmw->lock, flags);

	return count;
}
static DEVICE_ATTR_RW(range);

static ssize_t gain_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	struct tmw *tmw = dev_get_drvdata(dev);

	return sysfs_emit(buf, "%u\n", READ_ONCE(tmw->gain));
}

static ssize_t gain_store(struct device *dev, struct device_attribute *attr,
			  const char *buf, size_t count)
{
	struct tmw *tmw = dev_get_drvdata(dev);
	u16 value;
	int ret;

	ret = kstrtou16(buf, 10, &value);
	if (ret)
		return ret;

	WRITE_ONCE(tmw->gain, value);
	tmw_mark(tmw, BIT(TMW_G_GAIN));

	return count;
}
static DEVICE_ATTR_RW(gain);

static ssize_t autocenter_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	struct tmw *tmw = dev_get_drvdata(dev);

	return sysfs_emit(buf, "%u\n", READ_ONCE(tmw->spring));
}

static ssize_t autocenter_store(struct device *dev, struct device_attribute *attr,
				const char *buf, size_t count)
{
	u16 value;
	int ret;

	ret = kstrtou16(buf, 10, &value);
	if (ret)
		return ret;

	tmw_set_spring(dev_get_drvdata(dev), value);

	return count;
}
static DEVICE_ATTR_RW(autocenter);

#define TMW_LEVEL_ATTR(_name, _which)						\
static ssize_t _name##_show(struct device *dev, struct device_attribute *attr,	\
			    char *buf)						\
{										\
	struct tmw *tmw = dev_get_drvdata(dev);					\
										\
	return sysfs_emit(buf, "%u\n", READ_ONCE(tmw->levels[_which]));		\
}										\
static ssize_t _name##_store(struct device *dev, struct device_attribute *attr,	\
			     const char *buf, size_t count)			\
{										\
	u8 value;								\
	int ret;								\
										\
	ret = kstrtou8(buf, 10, &value);					\
	if (ret)								\
		return ret;							\
	if (value > 100)							\
		return -EINVAL;							\
										\
	tmw_set_level(dev_get_drvdata(dev), _which, value);			\
	return count;								\
}										\
static DEVICE_ATTR_RW(_name)

TMW_LEVEL_ATTR(constant_level, TMW_L_CONSTANT);
TMW_LEVEL_ATTR(periodic_level, TMW_L_PERIODIC);
TMW_LEVEL_ATTR(spring_level, TMW_L_SPRING);
TMW_LEVEL_ATTR(damper_level, TMW_L_DAMPER);
TMW_LEVEL_ATTR(friction_level, TMW_L_FRICTION);

static ssize_t combine_pedals_show(struct device *dev, struct device_attribute *attr,
				   char *buf)
{
	struct tmw *tmw = dev_get_drvdata(dev);

	return sysfs_emit(buf, "%u\n", READ_ONCE(tmw->combine));
}

static ssize_t combine_pedals_store(struct device *dev, struct device_attribute *attr,
				    const char *buf, size_t count)
{
	struct tmw *tmw = dev_get_drvdata(dev);
	u8 value;
	int ret;

	ret = kstrtou8(buf, 10, &value);
	if (ret)
		return ret;
	if (value > TMW_COMBINE_CLUTCH)
		return -EINVAL;

	WRITE_ONCE(tmw->combine, value);

	return count;
}
static DEVICE_ATTR_RW(combine_pedals);

static ssize_t firmware_version_show(struct device *dev, struct device_attribute *attr,
				     char *buf)
{
	struct tmw *tmw = dev_get_drvdata(dev);

	return sysfs_emit(buf, "%u\n", tmw->version);
}
static DEVICE_ATTR_RO(firmware_version);

/* Names and units are the ones Oversteer knows */
static struct attribute *tmw_attrs[] = {
	&dev_attr_range.attr,
	&dev_attr_gain.attr,
	&dev_attr_autocenter.attr,
	&dev_attr_constant_level.attr,
	&dev_attr_periodic_level.attr,
	&dev_attr_spring_level.attr,
	&dev_attr_damper_level.attr,
	&dev_attr_friction_level.attr,
	&dev_attr_combine_pedals.attr,
	&dev_attr_firmware_version.attr,
	NULL
};
ATTRIBUTE_GROUPS(tmw);

/* ----------------------------------------------------------------- probe */

/* Ask for a value; the answer is the request letter followed by the data */
static int tmw_query(struct tmw *tmw, u8 request, u8 *answer, unsigned int size)
{
	u8 *buf = kzalloc(8, GFP_KERNEL);
	int ret;

	if (!buf)
		return -ENOMEM;

	/* The TMX stalls unless exactly 8 bytes are requested */
	ret = usb_control_msg(tmw->udev, usb_rcvctrlpipe(tmw->udev, 0), request,
			      USB_DIR_IN | USB_TYPE_VENDOR | USB_RECIP_INTERFACE,
			      0, 0, buf, 8, TMW_CTL_TIMEOUT);
	if (ret >= 0) {
		if (ret >= 1 + size && buf[0] == request) {
			memcpy(answer, buf + 1, size);
			ret = 0;
		} else {
			ret = -EPROTO;
		}
	}

	kfree(buf);
	return ret;
}

static void tmw_identify(struct tmw *tmw)
{
	u8 answer[2];
	unsigned int ram;

	tmw->n_effects = TMW_FALLBACK_EFFECTS;

	if (!tmw_query(tmw, TMW_REQ_VERSION, answer, 1))
		tmw->version = answer[0];

	if (!tmw_query(tmw, TMW_REQ_N_EFFECTS, answer, 1) && answer[0])
		tmw->n_effects = min(answer[0], TMW_MAX_EFFECTS);

	if (!tmw_query(tmw, TMW_REQ_RAM, answer, 2)) {
		ram = get_unaligned_le16(answer);
		/* The first block starts at 0x0e */
		if (ram >= 2 * TMW_SLOT_SIZE)
			tmw->n_effects = min(tmw->n_effects, ram / TMW_SLOT_SIZE - 1);
	}
}

static void tmw_free_urb(void *data)
{
	usb_free_urb(data);
}

static int tmw_probe(struct hid_device *hdev, const struct hid_device_id *id)
{
	struct usb_endpoint_descriptor *ep_out;
	struct usb_interface *intf;
	unsigned int degrees;
	struct tmw *tmw;
	int ret;

	if (!hid_is_usb(hdev))
		return -EINVAL;

	intf = to_usb_interface(hdev->dev.parent);
	ret = usb_find_int_out_endpoint(intf->cur_altsetting, &ep_out);
	if (ret) {
		hid_err(hdev, "no interrupt OUT endpoint\n");
		return ret;
	}

	tmw = devm_kzalloc(&hdev->dev, sizeof(*tmw), GFP_KERNEL);
	if (!tmw)
		return -ENOMEM;

	tmw->buf = devm_kzalloc(&hdev->dev, TMW_OUT_LEN, GFP_KERNEL);
	if (!tmw->buf)
		return -ENOMEM;

	tmw->urb = usb_alloc_urb(0, GFP_KERNEL);
	if (!tmw->urb)
		return -ENOMEM;
	ret = devm_add_action_or_reset(&hdev->dev, tmw_free_urb, tmw->urb);
	if (ret)
		return ret;

	spin_lock_init(&tmw->lock);
	INIT_WORK(&tmw->unstall_work, tmw_unstall);
	init_waitqueue_head(&tmw->idle);
	tmw->hdev = hdev;
	tmw->udev = interface_to_usbdev(intf);
	tmw->info = (const struct tmw_info *)id->driver_data;
	usb_fill_int_urb(tmw->urb, tmw->udev,
			 usb_sndintpipe(tmw->udev, ep_out->bEndpointAddress),
			 tmw->buf, 0, tmw_urb_complete, tmw, ep_out->bInterval);

	degrees = range ? clamp(range, TMW_RANGE_MIN, tmw->info->max_range) :
			  tmw->info->max_range;
	tmw->range_raw = tmw_range_to_raw(degrees);
	tmw->gain = min(gain, 100U) * 0xffff / 100;
	tmw->app_gain = 0xffff;
	memset(tmw->levels, 100, sizeof(tmw->levels));
	tmw->spring = min(autocenter, 100U) * 0xffff / 100;
	hid_set_drvdata(hdev, tmw);

	tmw_identify(tmw);

	ret = hid_parse(hdev);
	if (ret) {
		hid_err(hdev, "parse failed: %d\n", ret);
		return ret;
	}

	ret = hid_hw_start(hdev, HID_CONNECT_DEFAULT & ~HID_CONNECT_FF);
	if (ret) {
		hid_err(hdev, "hw start failed: %d\n", ret);
		tmw_stop_output(tmw);
		return ret;
	}

	tmw_mark(tmw, BIT(TMW_G_GAIN) | BIT(TMW_G_RANGE) |
		      BIT(TMW_G_SPRING_FORCE) | BIT(TMW_G_SPRING_ENABLE));

	hid_info(hdev, "Thrustmaster %s ready: firmware %u, %u effects, %u degrees\n",
		 tmw->info->name, tmw->version, tmw->n_effects, degrees);

	return 0;
}

static void tmw_remove(struct hid_device *hdev)
{
	struct tmw *tmw = hid_get_drvdata(hdev);

	/* Closes the input device, after which no new command can appear */
	hid_hw_stop(hdev);
	tmw_stop_output(tmw);
}

static int tmw_suspend(struct hid_device *hdev, pm_message_t message)
{
	tmw_stop_output(hid_get_drvdata(hdev));
	return 0;
}

/* The wheel may have lost power: tell it everything again */
static int tmw_resume(struct hid_device *hdev)
{
	struct tmw *tmw = hid_get_drvdata(hdev);
	unsigned long flags;
	unsigned int i;

	spin_lock_irqsave(&tmw->lock, flags);
	tmw->stopped = false;
	tmw->dirty = BIT(TMW_G_GAIN) | BIT(TMW_G_RANGE) |
		     BIT(TMW_G_SPRING_FORCE) | BIT(TMW_G_SPRING_ENABLE) |
		     (tmw->opened ? BIT(TMW_G_ON) : BIT(TMW_G_OFF));
	for (i = 0; i < tmw->n_effects; i++) {
		struct tmw_effect *e = &tmw->effects[i];

		e->dirty = e->uploaded ? TMW_E_UPLOAD : 0;
		if (e->uploaded && tmw_is_playing(e))
			__set_bit(TMW_E_PLAY, &e->dirty);
	}
	tmw_kick(tmw);
	spin_unlock_irqrestore(&tmw->lock, flags);

	return 0;
}

static const struct hid_device_id tmw_devices[] = {
	{ HID_USB_DEVICE(TMW_VENDOR_ID, TMW_PID_TMX),
	  .driver_data = (kernel_ulong_t)&tmw_tmx },
	{ HID_USB_DEVICE(TMW_VENDOR_ID, TMW_PID_T150),
	  .driver_data = (kernel_ulong_t)&tmw_t150 },
	{ }
};
MODULE_DEVICE_TABLE(hid, tmw_devices);

static struct hid_driver tmw_driver = {
	.name = "hid-trailbrake",
	.id_table = tmw_devices,
	.probe = tmw_probe,
	.remove = tmw_remove,
	.raw_event = tmw_raw_event,
	.input_configured = tmw_input_configured,
	.suspend = pm_ptr(tmw_suspend),
	.resume = pm_ptr(tmw_resume),
	.reset_resume = pm_ptr(tmw_resume),
	.driver = {
		.dev_groups = tmw_groups,
	},
};
module_hid_driver(tmw_driver);

MODULE_AUTHOR("Piizz");
MODULE_DESCRIPTION("Force feedback driver for Thrustmaster TMX and T150 wheels");
MODULE_LICENSE("GPL");
MODULE_VERSION("1.5.0");
