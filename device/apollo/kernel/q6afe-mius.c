// SPDX-License-Identifier: GPL-2.0-only
/*
 * Ultrasound proximity of Xiaomi phones (MIUS) on a Qualcomm audio DSP.
 *
 * The proximity engine runs in the ADSP firmware: an AFE module on the
 * ultrasound capture port (TX_CODEC_DMA_TX_4) listens to a microphone while
 * the earpiece plays the engine's 20 to 30 kHz pattern, and reports far/near
 * as an AFE event (opcode 0x0FF10208, value 0 = far, 1 = near). The two audio
 * links carry no data from Linux; they only have to run. This driver
 * switches the engine on and off and exposes its state as an IIO proximity
 * sensor: in_proximity_raw is 100 near, 0 far, with in_proximity_nearlevel
 * 50 for iio-sensor-proxy (near is a value above the near level).
 *
 * After Xiaomi's GPL drivers apr_mius.c, mius_mixer_controls.c and
 * us_prox.c (techpack/audio and drivers/iio/proximity of their sm8250
 * kernels), which do the same through the vendor AFE driver.
 *
 * sysfs (on the IIO device):
 *   enable      1/0: start or stop the engine (pseudo port 0x8002 and the
 *               module's enable parameter), as Android's
 *               "Mi_Ultrasound Tx Port" and "Mi_Ultrasound Enable"
 *   set_param   "MODULE PARAM HEX" (all hex): set any parameter of a module
 *               on the ultrasound port, for bring-up
 *   last_event  the last event as received, and the number of events
 */
#include <linux/iio/iio.h>
#include <linux/iio/sysfs.h>
#include <linux/hex.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/mod_devicetable.h>
#include <linux/mutex.h>
#include <linux/platform_device.h>
#include <linux/spinlock.h>
#include <linux/string.h>
#include "q6afe.h"

#define MIUS_EVENT		0x0FF10208
#define MIUS_PORT_ID		0xB039	/* AFE_PORT_ID_TX_CODEC_DMA_TX_4 */
#define MIUS_PSEUDO_PORT	0x8002	/* AFE_PORT_ID_PSEUDOPORT_02 */
#define MIUS_MODULE_TX		0x1000A211
#define MIUS_PARAM_ENABLE	1	/* MIUS_ULTRASOUND_ENABLE */
#define MIUS_MAX_PARAM		(456 * 4)	/* MIUS_SET_PARAMS_SIZE u32s, in bytes */
#define MIUS_EVENT_WORDS	8
#define MIUS_NEAR		100
#define MIUS_NEAR_LEVEL		50

struct mius {
	struct device *dev;
	struct device *afe;
	struct mutex lock;	/* enable state and DSP commands */
	bool enabled;
	spinlock_t ev_lock;	/* the fields below, written from the AFE callback */
	bool near;
	u32 last_opcode;
	u32 last[MIUS_EVENT_WORDS];
	size_t last_words;
	unsigned long events;
};

/* AFE callback (atomic): payload = module, param, size, data... */
static void mius_event(void *priv, u32 opcode, const void *payload, size_t size)
{
	struct mius *m = priv;
	const u32 *w = payload;
	size_t n = min_t(size_t, size / sizeof(u32), MIUS_EVENT_WORDS);
	unsigned long flags;

	spin_lock_irqsave(&m->ev_lock, flags);
	m->last_opcode = opcode;
	memcpy(m->last, w, n * sizeof(u32));
	m->last_words = n;
	m->events++;
	if (opcode == MIUS_EVENT && n >= 4) {
		/*
		 * the engine's label: 0 far, 1 near. Switched on, it sends 0,
		 * or its last label if that is less than a second old. Any
		 * other value toggles, as in Xiaomi's driver.
		 */
		if (w[3] == 0 || w[3] == 1)
			m->near = w[3] == 1;
		else
			m->near = !m->near;
	}
	spin_unlock_irqrestore(&m->ev_lock, flags);

	dev_dbg(m->dev, "event 0x%x: %*ph\n", opcode, (int)(n * 4), w);
}

static int mius_set_enabled(struct mius *m, bool on)
{
	u32 msg[4] = { on, 0, 0, 0 };
	int ret;

	guard(mutex)(&m->lock);
	if (on == m->enabled)
		return 0;

	if (on) {
		ret = q6afe_pseudo_port(m->afe, MIUS_PSEUDO_PORT, true);
		if (ret) {
			dev_err(m->dev, "pseudo port start: %d\n", ret);
			return ret;
		}
	}
	ret = q6afe_us_set_param(m->afe, MIUS_PORT_ID, MIUS_MODULE_TX,
				 MIUS_PARAM_ENABLE, msg, sizeof(msg));
	if (ret)
		dev_err(m->dev, "engine %s: %d\n", on ? "enable" : "disable", ret);
	if (!on || ret)
		q6afe_pseudo_port(m->afe, MIUS_PSEUDO_PORT, false);
	/* off once the pseudo port is stopped, even if the module refused */
	if (on && ret)
		return ret;

	m->enabled = on;
	if (!on) {
		unsigned long flags;

		spin_lock_irqsave(&m->ev_lock, flags);
		m->near = false;
		spin_unlock_irqrestore(&m->ev_lock, flags);
	}
	return ret;
}

static ssize_t enable_show(struct device *dev, struct device_attribute *attr,
			   char *buf)
{
	struct mius *m = iio_priv(dev_to_iio_dev(dev));

	return sysfs_emit(buf, "%d\n", m->enabled);
}

static ssize_t enable_store(struct device *dev, struct device_attribute *attr,
			    const char *buf, size_t len)
{
	struct mius *m = iio_priv(dev_to_iio_dev(dev));
	bool on;
	int ret;

	ret = kstrtobool(buf, &on);
	if (ret)
		return ret;
	ret = mius_set_enabled(m, on);
	return ret ? ret : len;
}
static DEVICE_ATTR_RW(enable);

/* "MODULE PARAM HEXBYTES", e.g. "1000a211 1 01000000000000000000000000000000" */
static ssize_t set_param_store(struct device *dev, struct device_attribute *attr,
			       const char *buf, size_t len)
{
	struct mius *m = iio_priv(dev_to_iio_dev(dev));
	u32 module, param;
	const char *hex;
	size_t n;
	int ret, used;

	if (sscanf(buf, "%x %x %n", &module, &param, &used) != 2)
		return -EINVAL;
	hex = buf + used;
	n = strcspn(hex, " \n");
	if (!n || n % 2 || n / 2 > MIUS_MAX_PARAM)
		return -EINVAL;

	u8 *data __free(kfree) = kmalloc(n / 2, GFP_KERNEL);
	if (!data)
		return -ENOMEM;
	if (hex2bin(data, hex, n / 2))
		return -EINVAL;

	guard(mutex)(&m->lock);
	ret = q6afe_us_set_param(m->afe, MIUS_PORT_ID, module, param, data, n / 2);
	dev_info(m->dev, "set_param 0x%x/0x%x (%zu bytes): %d\n", module, param,
		 n / 2, ret);
	return ret ? ret : len;
}
static DEVICE_ATTR_WO(set_param);

static ssize_t last_event_show(struct device *dev, struct device_attribute *attr,
			       char *buf)
{
	struct mius *m = iio_priv(dev_to_iio_dev(dev));
	u32 w[MIUS_EVENT_WORDS], opcode;
	unsigned long flags, events;
	size_t n, i;
	int len;

	spin_lock_irqsave(&m->ev_lock, flags);
	opcode = m->last_opcode;
	n = m->last_words;
	memcpy(w, m->last, sizeof(w));
	events = m->events;
	spin_unlock_irqrestore(&m->ev_lock, flags);

	len = sysfs_emit(buf, "events %lu opcode 0x%x:", events, opcode);
	for (i = 0; i < n; i++)
		len += sysfs_emit_at(buf, len, " %08x", w[i]);
	len += sysfs_emit_at(buf, len, "\n");
	return len;
}
static DEVICE_ATTR_RO(last_event);

static struct attribute *mius_attrs[] = {
	&dev_attr_enable.attr,
	&dev_attr_set_param.attr,
	&dev_attr_last_event.attr,
	NULL
};

static const struct attribute_group mius_group = {
	.attrs = mius_attrs,
};

static int mius_read_raw(struct iio_dev *indio_dev,
			 struct iio_chan_spec const *chan, int *val, int *val2,
			 long mask)
{
	struct mius *m = iio_priv(indio_dev);
	unsigned long flags;

	if (mask != IIO_CHAN_INFO_RAW)
		return -EINVAL;
	spin_lock_irqsave(&m->ev_lock, flags);
	*val = m->near ? MIUS_NEAR : 0;
	spin_unlock_irqrestore(&m->ev_lock, flags);
	return IIO_VAL_INT;
}

static ssize_t mius_read_near_level(struct iio_dev *indio_dev, uintptr_t priv,
				    const struct iio_chan_spec *chan, char *buf)
{
	return sysfs_emit(buf, "%d\n", MIUS_NEAR_LEVEL);
}

static const struct iio_chan_spec_ext_info mius_ext_info[] = {
	{
		.name = "nearlevel",
		.shared = IIO_SEPARATE,
		.read = mius_read_near_level,
	},
	{ }
};

static const struct iio_info mius_info = {
	.read_raw = mius_read_raw,
	.attrs = &mius_group,
};

static const struct iio_chan_spec mius_channels[] = {
	{
		.type = IIO_PROXIMITY,
		.info_mask_separate = BIT(IIO_CHAN_INFO_RAW),
		.ext_info = mius_ext_info,
	},
};

static void mius_unregister(void *data)
{
	struct mius *m = data;

	q6afe_us_register(m->afe, NULL, NULL);
	mius_set_enabled(m, false);
}

static int mius_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct iio_dev *indio_dev;
	struct mius *m;
	int ret;

	if (!dev->parent || !dev_get_drvdata(dev->parent))
		return -EPROBE_DEFER;

	indio_dev = devm_iio_device_alloc(dev, sizeof(*m));
	if (!indio_dev)
		return -ENOMEM;
	m = iio_priv(indio_dev);
	m->dev = dev;
	m->afe = dev->parent;
	mutex_init(&m->lock);
	spin_lock_init(&m->ev_lock);

	ret = q6afe_us_register(m->afe, mius_event, m);
	if (ret)
		return dev_err_probe(dev, ret, "AFE ultrasound events taken\n");
	ret = devm_add_action_or_reset(dev, mius_unregister, m);
	if (ret)
		return ret;

	indio_dev->name = "ultrasound-proximity";
	indio_dev->info = &mius_info;
	indio_dev->channels = mius_channels;
	indio_dev->num_channels = ARRAY_SIZE(mius_channels);
	indio_dev->modes = INDIO_DIRECT_MODE;

	return devm_iio_device_register(dev, indio_dev);
}

static const struct of_device_id mius_of_match[] = {
	{ .compatible = "xiaomi,mius-proximity" },
	{ }
};
MODULE_DEVICE_TABLE(of, mius_of_match);

static struct platform_driver mius_driver = {
	.probe = mius_probe,
	.driver = {
		.name = "q6afe-mius",
		.of_match_table = mius_of_match,
	},
};
module_platform_driver(mius_driver);

MODULE_DESCRIPTION("Xiaomi ultrasound proximity on the Qualcomm audio DSP");
MODULE_LICENSE("GPL");
