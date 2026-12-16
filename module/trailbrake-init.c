// SPDX-License-Identifier: GPL-2.0-only
/*
 * Switches racing wheels from their start-up mode to their full mode.
 *
 * Copyright (C) 2026 Piizz
 *
 * When plugged in, Thrustmaster's Xbox family (TMX, TX, TS-XW) shows up as an
 * Xbox One pad. A vendor control request makes the wheel drop off the bus and
 * come back as the generic "Thrustmaster FFB Wheel" (b65d); a second one turns
 * it into the real wheel. This replaces running tmdrv by hand.
 *
 * Logitech's Xbox editions (G920, G923, RS50) also start as a pad, and switch
 * with a short message to their OUT endpoint. This replaces usb_modeswitch.
 *
 * The kernel's own hid-thrustmaster already handles b65d for the T150, T300
 * and T500RS, so those are left alone. It cannot identify a TMX because it
 * asks for the model with 16 bytes, and the TMX only answers when asked for 8.
 *
 * This is a USB *device* driver layered on top of the generic one: xpad and
 * hid-thrustmaster can still own the interface, so there is no race with them
 * and nothing needs to be blacklisted.
 *
 * Switch values from tmdrv (Andrew Conrad and contributors), TMX-driver
 * (Edward Way), hid-tminit (Dario Pagani, Kim Kuparinen) and
 * logitech-trueforce-linux-driver (mescon and contributors).
 */
#define pr_fmt(fmt) KBUILD_MODNAME ": " fmt

#include <linux/jiffies.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/slab.h>
#include <linux/usb.h>
#include <linux/workqueue.h>
#if __has_include(<linux/unaligned.h>)
#include <linux/unaligned.h>
#else
#include <asm/unaligned.h>	/* before 6.12 */
#endif

#define TMI_VENDOR_ID		0x044f
#define TMI_LOGITECH_ID		0x046d
#define TMI_PID_GENERIC		0xb65d

#define TMI_REQ_MODEL		73	/* 'I' */
#define TMI_REQ_SWITCH		83	/* 'S' */

#define TMI_TIMEOUT		1000			/* ms, control requests */
#define TMI_DELAY		msecs_to_jiffies(300)	/* let other drivers settle */
#define TMI_RETRY		msecs_to_jiffies(3000)
#define TMI_TRIES		3
#define TMI_MEMORY		(15 * HZ)

/* Wheels that start as an Xbox pad */
struct tmi_wheel {
	u16 pid;
	u16 first;	/* switch value while in pad mode */
	u16 second;	/* switch value as b65d, 0 if it skips that step */
	const char *name;
};

static const struct tmi_wheel tmi_wheels[] = {
	{ 0xb67e, 0x0001, 0x0007, "TMX" },
	{ 0xb664, 0x0001, 0x0004, "TX" },
	{ 0xb691, 0x000a, 0x0000, "TS-XW" },
	{ 0xb69c, 0x000b, 0x0000, "T128X" },
	{ 0xb6a5, 0x000b, 0x0000, "T598" },
};

/* Wheels that identify themselves as b65d and the kernel does not know */
struct tmi_model {
	u16 model;
	u16 value;
	const char *name;
};

static const struct tmi_model tmi_models[] = {
	{ 0x0407, 0x0007, "TMX" },
	{ 0x0009, 0x000b, "T128" },
	{ 0x0609, 0x0009, "TS-PC" },
	{ 0x070a, 0x000a, "TS-XW" },
};

/* Logitech wheels in Xbox mode, and the message that takes them out of it */
static const u16 tmi_logitech[] = { 0xc261, 0xc26d, 0xc275 };
static const u8 tmi_logitech_msg[] = { 0x0f, 0x00, 0x01, 0x01, 0x42 };
#define TMI_LOGITECH_EP		1

#define TMI_EXTRA_MAX		8

static struct tmi_wheel tmi_extra[TMI_EXTRA_MAX];
static unsigned int tmi_n_extra;

static char *extra;
module_param(extra, charp, 0444);
MODULE_PARM_DESC(extra,
	"More wheels to switch, in hex: pid:first[:second][,...] (e.g. b67e:1:7)");

struct tmi {
	struct usb_device *udev;
	struct delayed_work work;
	const struct tmi_wheel *wheel;	/* NULL when plugged in as b65d */
	unsigned int tries;
	u16 value;
};

/* Which wheel we just sent to b65d, and on which port it will reappear */
static struct {
	struct mutex lock;
	char port[32];
	const struct tmi_wheel *wheel;
	unsigned long expires;
} tmi_memory = {
	.lock = __MUTEX_INITIALIZER(tmi_memory.lock),
};

static const struct tmi_wheel *tmi_find_wheel(u16 pid)
{
	unsigned int i;

	/* The user's table first, so it can correct ours */
	for (i = 0; i < tmi_n_extra; i++)
		if (tmi_extra[i].pid == pid)
			return &tmi_extra[i];

	for (i = 0; i < ARRAY_SIZE(tmi_wheels); i++)
		if (tmi_wheels[i].pid == pid)
			return &tmi_wheels[i];

	return NULL;
}

static void tmi_remember(struct usb_device *udev, const struct tmi_wheel *wheel)
{
	mutex_lock(&tmi_memory.lock);
	strscpy(tmi_memory.port, dev_name(&udev->dev), sizeof(tmi_memory.port));
	tmi_memory.wheel = wheel;
	tmi_memory.expires = jiffies + TMI_MEMORY;
	mutex_unlock(&tmi_memory.lock);
}

static const struct tmi_wheel *tmi_recall(struct usb_device *udev)
{
	const struct tmi_wheel *wheel = NULL;

	mutex_lock(&tmi_memory.lock);
	if (tmi_memory.wheel && time_before(jiffies, tmi_memory.expires) &&
	    !strcmp(tmi_memory.port, dev_name(&udev->dev)))
		wheel = tmi_memory.wheel;
	tmi_memory.wheel = NULL;
	mutex_unlock(&tmi_memory.lock);

	return wheel;
}

static bool tmi_is_logitech(struct usb_device *udev)
{
	return le16_to_cpu(udev->descriptor.idVendor) == TMI_LOGITECH_ID;
}

static int tmi_switch_logitech(struct usb_device *udev)
{
	u8 *buf;
	int ret;

	buf = kmemdup(tmi_logitech_msg, sizeof(tmi_logitech_msg), GFP_KERNEL);
	if (!buf)
		return -ENOMEM;

	/* usb_bulk_msg() also takes care of interrupt endpoints */
	ret = usb_bulk_msg(udev, usb_sndbulkpipe(udev, TMI_LOGITECH_EP), buf,
			   sizeof(tmi_logitech_msg), NULL, TMI_TIMEOUT);
	kfree(buf);

	return ret;
}

static int tmi_get_model(struct usb_device *udev, u16 *model)
{
	/* Some wheels want 16 bytes, others stall unless it is exactly 8 */
	static const u16 sizes[] = { 8, 16 };
	unsigned int i;
	int ret = -ENODEV;
	u8 *buf;

	buf = kmalloc(16, GFP_KERNEL);
	if (!buf)
		return -ENOMEM;

	for (i = 0; i < ARRAY_SIZE(sizes); i++) {
		ret = usb_control_msg(udev, usb_rcvctrlpipe(udev, 0), TMI_REQ_MODEL,
				      USB_DIR_IN | USB_TYPE_VENDOR | USB_RECIP_INTERFACE,
				      0, 0, buf, sizes[i], TMI_TIMEOUT);
		if (ret >= 8 && (buf[0] == 0x47 || buf[0] == 0x49)) {
			*model = get_unaligned_le16(buf + 6);
			ret = 0;
			break;
		}
		if (ret >= 0)
			ret = -EPROTO;
	}

	kfree(buf);
	return ret;
}

/* Returns the value that takes the wheel out of b65d, 0 to leave it alone */
static u16 tmi_generic_value(struct tmi *tmi)
{
	struct usb_device *udev = tmi->udev;
	unsigned int i;
	u16 model;
	int ret;

	tmi->wheel = tmi_recall(udev);
	if (tmi->wheel)
		return tmi->wheel->second;

	ret = tmi_get_model(udev, &model);
	if (ret) {
		/* Gone already: hid-thrustmaster was faster, as it should be */
		if (ret != -ENODEV && ret != -ESHUTDOWN)
			dev_info(&udev->dev, "wheel did not tell its model (%d)\n", ret);
		return 0;
	}

	for (i = 0; i < ARRAY_SIZE(tmi_models); i++) {
		if (tmi_models[i].model == model) {
			dev_info(&udev->dev, "Thrustmaster %s (model %04x)\n",
				 tmi_models[i].name, model);
			return tmi_models[i].value;
		}
	}

	dev_info(&udev->dev, "wheel model %04x left to the kernel's own driver\n", model);
	return 0;
}

static void tmi_work(struct work_struct *work)
{
	struct tmi *tmi = container_of(to_delayed_work(work), struct tmi, work);
	struct usb_device *udev = tmi->udev;
	bool logitech = tmi_is_logitech(udev);
	bool generic = !logitech &&
		       le16_to_cpu(udev->descriptor.idProduct) == TMI_PID_GENERIC;
	int ret;

	if (!tmi->tries && !logitech) {
		tmi->value = generic ? tmi_generic_value(tmi) : tmi->wheel->first;
		if (!tmi->value)
			return;
	} else if (tmi->tries == TMI_TRIES) {
		dev_err(&udev->dev, "wheel ignored the switch to %s mode\n",
			generic ? "full" : "PC");
		return;
	}
	tmi->tries++;

	if (logitech) {
		dev_info(&udev->dev, "switching wheel to PC mode\n");
		ret = tmi_switch_logitech(udev);
		goto sent;
	}

	if (!generic && tmi->wheel->second)
		tmi_remember(udev, tmi->wheel);

	dev_info(&udev->dev, "switching wheel to %s mode (0x%04x)\n",
		 generic || !tmi->wheel->second ? "full" : "PC", tmi->value);

	/*
	 * The wheel usually resets before acknowledging, so an error here means
	 * nothing. What counts is whether it drops off the bus, in which case
	 * tmi_disconnect() cancels the retry.
	 */
	ret = usb_control_msg(udev, usb_sndctrlpipe(udev, 0), TMI_REQ_SWITCH,
			      USB_DIR_OUT | USB_TYPE_VENDOR | USB_RECIP_INTERFACE,
			      tmi->value, 0, NULL, 0, TMI_TIMEOUT);
sent:
	dev_dbg(&udev->dev, "switch request returned %d\n", ret);
	if (ret == -ENODEV || ret == -ESHUTDOWN)
		return;

	schedule_delayed_work(&tmi->work, TMI_RETRY);
}

static bool tmi_match(struct usb_device *udev)
{
	u16 pid = le16_to_cpu(udev->descriptor.idProduct);
	unsigned int i;

	if (tmi_is_logitech(udev)) {
		for (i = 0; i < ARRAY_SIZE(tmi_logitech); i++)
			if (tmi_logitech[i] == pid)
				return true;
		return false;
	}

	if (le16_to_cpu(udev->descriptor.idVendor) != TMI_VENDOR_ID)
		return false;

	return pid == TMI_PID_GENERIC || tmi_find_wheel(pid);
}

static int tmi_probe(struct usb_device *udev)
{
	struct tmi *tmi;

	tmi = kzalloc(sizeof(*tmi), GFP_KERNEL);
	if (!tmi)
		return -ENOMEM;

	tmi->udev = udev;
	if (!tmi_is_logitech(udev))
		tmi->wheel = tmi_find_wheel(le16_to_cpu(udev->descriptor.idProduct));
	INIT_DELAYED_WORK(&tmi->work, tmi_work);
	dev_set_drvdata(&udev->dev, tmi);

	schedule_delayed_work(&tmi->work, TMI_DELAY);

	return 0;
}

static void tmi_disconnect(struct usb_device *udev)
{
	struct tmi *tmi = dev_get_drvdata(&udev->dev);

	cancel_delayed_work_sync(&tmi->work);
	dev_set_drvdata(&udev->dev, NULL);
	kfree(tmi);
}

static struct usb_device_driver tmi_driver = {
	.name = "trailbrake-init",
	.match = tmi_match,
	.probe = tmi_probe,
	.disconnect = tmi_disconnect,
	.supports_autosuspend = 1,
	.generic_subclass = 1,
};

/* Only for module autoloading; tmi_match() decides */
static const struct usb_device_id tmi_ids[] = {
	{ USB_DEVICE(TMI_VENDOR_ID, 0xb67e) },
	{ USB_DEVICE(TMI_VENDOR_ID, 0xb664) },
	{ USB_DEVICE(TMI_VENDOR_ID, 0xb691) },
	{ USB_DEVICE(TMI_VENDOR_ID, 0xb69c) },
	{ USB_DEVICE(TMI_VENDOR_ID, 0xb6a5) },
	{ USB_DEVICE(TMI_LOGITECH_ID, 0xc261) },
	{ USB_DEVICE(TMI_LOGITECH_ID, 0xc26d) },
	{ USB_DEVICE(TMI_LOGITECH_ID, 0xc275) },
	{ USB_DEVICE(TMI_VENDOR_ID, TMI_PID_GENERIC) },
	{ }
};
MODULE_DEVICE_TABLE(usb, tmi_ids);

static int __init tmi_parse_extra(void)
{
	char *copy, *rest, *item;
	int ret = 0;

	if (!extra || !*extra)
		return 0;

	copy = kstrdup(extra, GFP_KERNEL);
	if (!copy)
		return -ENOMEM;

	rest = copy;
	while ((item = strsep(&rest, ",")) != NULL) {
		struct tmi_wheel *w = &tmi_extra[tmi_n_extra];

		if (!*item)
			continue;
		if (tmi_n_extra == TMI_EXTRA_MAX) {
			pr_err("too many wheels in extra=, the limit is %d\n", TMI_EXTRA_MAX);
			ret = -EINVAL;
			break;
		}
		if (sscanf(item, "%hx:%hx:%hx", &w->pid, &w->first, &w->second) < 2 ||
		    !w->first || w->pid == TMI_PID_GENERIC) {
			pr_err("cannot understand extra=%s\n", item);
			ret = -EINVAL;
			break;
		}
		w->name = "extra";
		tmi_n_extra++;
	}

	kfree(copy);
	return ret;
}

static int __init tmi_init(void)
{
	int ret;

	ret = tmi_parse_extra();
	if (ret)
		return ret;

	/* Since 7.4 this is a macro that fills in the module by itself */
#ifdef usb_register_device_driver
	return usb_register_device_driver(&tmi_driver);
#else
	return usb_register_device_driver(&tmi_driver, THIS_MODULE);
#endif
}
module_init(tmi_init);

static void __exit tmi_exit(void)
{
	usb_deregister_device_driver(&tmi_driver);
}
module_exit(tmi_exit);

MODULE_AUTHOR("Piizz");
MODULE_DESCRIPTION("Switches Thrustmaster and Logitech wheels to their full mode");
MODULE_LICENSE("GPL");
MODULE_VERSION("1.5.1");
