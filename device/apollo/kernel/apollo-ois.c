// SPDX-License-Identifier: GPL-2.0-only
/*
 * apollo-ois: the optical image stabiliser of the Xiaomi Mi 10T Pro's wide
 * camera.
 *
 * A ROHM controller of the BU24xxx family with its own gyroscope moves the
 * lens against the hand's shake. It has no memory for its program: the program
 * and its coefficients are loaded at every power-up, then the module's own
 * adjustment from the camera EEPROM, then a list of settings. The sequence and
 * the settings are the stock camera's (its sensor module file and Xiaomi's
 * published cam_ois driver); the two firmware files come from the phone's own
 * vendor partition.
 *
 * It runs whenever the camera does: a runtime PM link makes the camera sensor
 * its consumer, so its rail comes up before the sensor's reset is released, as
 * the chip needs, and goes down after it. The clock is the sensor's too, which
 * is why the program is loaded a little later, from a work item.
 */

#include <linux/bits.h>
#include <linux/firmware.h>
#include <linux/i2c.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/nvmem-consumer.h>
#include <linux/of.h>
#include <linux/pm_runtime.h>
#include <linux/regulator/consumer.h>
#include <linux/slab.h>
#include <linux/unaligned.h>
#include <linux/workqueue.h>

/* The first byte on the bus says what follows */
#define OIS_PROG		0x80	/* program */
#define OIS_COEFF		0x88	/* coefficients */
#define OIS_CMD_START		0x8c01	/* run the program */
#define OIS_REG_VERSION		0x84f6
#define OIS_REG_STATUS		0x84f7
#define OIS_STATUS_PROG_OK	BIT(2)
#define OIS_REG_CTRL		0x847f
#define OIS_CTRL_CENTRE		0x0c0c	/* hold the lens in the middle */
#define OIS_CTRL_ON		0x0d0d

/* The camera bus takes eleven bytes at once, the chip any number */
#define OIS_CHUNK		10

/* From the sensor's power-up to its clock and reset being settled */
#define OIS_START_DELAY_MS	30

struct ois_reg {
	u16 addr;
	u16 val;
};

/* The clock: the PLL, from the sensor's 19.2 MHz */
static const struct ois_reg ois_clock[] = {
	{ 0x8262, 0xff02 }, { 0x8263, 0x9f05 }, { 0x8264, 0x6040 },
	{ 0x8260, 0x1130 }, { 0x8265, 0x8000 }, { 0x8261, 0x0280 },
	{ 0x8261, 0x0380 }, { 0x8261, 0x0988 },
};

static const struct ois_reg ois_prestart[] = {
	{ 0x8205, 0x0c00 }, { 0x8205, 0x0d00 }, { 0x82bd, 0x7000 },
};

/* Where the adjustment in the EEPROM goes, two bytes each, in its order */
static const u16 ois_adjust[] = {
	0x8230, 0x8231, 0x8232, 0x841e, 0x849e, 0x8239, 0x823b, 0x8406, 0x8486,
	0x8446, 0x84c6, 0x840f, 0x848f, 0x846a, 0x846b, 0x846a, 0x846b, 0x8470,
	0x8472,
};

static const struct ois_reg ois_settings[] = {
	{ OIS_REG_CTRL, OIS_CTRL_CENTRE },
	{ 0x8436, 0xfd7f }, { 0x8440, 0xf03f }, { 0x8443, 0xa023 },
	{ 0x841b, 0x8000 }, { 0x84b6, 0xfd7f }, { 0x84c0, 0xf03f },
	{ 0x84c3, 0xa023 }, { 0x849b, 0x8000 }, { 0x8438, 0xe014 },
	{ 0x84b8, 0xe014 }, { 0x8447, 0x5617 }, { 0x84c7, 0x5617 },
	{ 0x8290, 0xfd7f }, { 0x8296, 0x8001 }, { 0x8291, 0x0500 },
	{ 0x8292, 0x0200 }, { 0x8299, 0x8004 },
};

struct ois {
	struct i2c_client *client;
	struct regulator *vdd;
	struct device_link *link;	/* the camera sensor's, to us */
	struct delayed_work start;
	struct mutex lock;		/* running, enabled */
	const u8 *prog, *coeff;
	size_t prog_len, coeff_len;
	u8 adjust[2 * ARRAY_SIZE(ois_adjust)];
	bool running;
	bool enabled;
	bool powered;
};

static int ois_send(struct ois *ois, const u8 *buf, int len)
{
	int ret = i2c_master_send(ois->client, buf, len);

	return ret < 0 ? ret : ret == len ? 0 : -EIO;
}

static int ois_write(struct ois *ois, u16 addr, u16 val)
{
	u8 buf[4];

	put_unaligned_be16(addr, buf);
	put_unaligned_be16(val, buf + 2);

	return ois_send(ois, buf, sizeof(buf));
}

static int ois_write_list(struct ois *ois, const struct ois_reg *r, size_t n)
{
	int ret = 0;

	while (n-- && !ret) {
		ret = ois_write(ois, r->addr, r->val);
		r++;
	}

	return ret;
}

/* The chip takes its values low byte first, and gives them high byte first */
static int ois_read(struct ois *ois, u16 addr, u16 *val)
{
	u8 reg[2], data[2];
	struct i2c_msg msgs[] = {
		{ .addr = ois->client->addr, .len = 2, .buf = reg },
		{ .addr = ois->client->addr, .len = 2, .buf = data,
		  .flags = I2C_M_RD },
	};
	int ret;

	put_unaligned_be16(addr, reg);
	ret = i2c_transfer(ois->client->adapter, msgs, ARRAY_SIZE(msgs));
	if (ret != ARRAY_SIZE(msgs))
		return ret < 0 ? ret : -EIO;
	*val = get_unaligned_be16(data);

	return 0;
}

static int ois_load(struct ois *ois, u8 op, const u8 *data, size_t len)
{
	u8 buf[1 + OIS_CHUNK] = { op };
	int ret;

	while (len) {
		size_t n = min_t(size_t, len, OIS_CHUNK);

		if (!READ_ONCE(ois->powered))
			return -ECANCELED;
		memcpy(buf + 1, data, n);
		ret = ois_send(ois, buf, n + 1);
		if (ret)
			return ret;
		data += n;
		len -= n;
	}

	return 0;
}

static int ois_get_file(struct ois *ois, const char *name, const u8 **data,
			size_t *len)
{
	struct device *dev = &ois->client->dev;
	const struct firmware *fw;
	int ret;

	if (*data)
		return 0;
	ret = firmware_request_nowarn(&fw, name, dev);
	if (ret)
		return ret;
	*data = devm_kmemdup(dev, fw->data, fw->size, GFP_KERNEL);
	*len = fw->size;
	release_firmware(fw);

	return *data ? 0 : -ENOMEM;
}

static int ois_boot(struct ois *ois)
{
	u8 start[2];
	unsigned int i;
	u16 status;
	int ret;

	ret = ois_write_list(ois, ois_clock, ARRAY_SIZE(ois_clock));
	if (ret)
		return ret;
	ret = ois_load(ois, OIS_PROG, ois->prog, ois->prog_len);
	if (ret)
		return ret;
	ret = ois_read(ois, OIS_REG_STATUS, &status);
	if (ret)
		return ret;
	if (!(status & OIS_STATUS_PROG_OK)) {
		dev_err(&ois->client->dev, "program refused, status %#x\n",
			status);
		return -EIO;
	}
	ret = ois_load(ois, OIS_COEFF, ois->coeff, ois->coeff_len);
	if (ret)
		return ret;
	ret = ois_write_list(ois, ois_prestart, ARRAY_SIZE(ois_prestart));
	if (ret)
		return ret;
	put_unaligned_be16(OIS_CMD_START, start);
	ret = ois_send(ois, start, sizeof(start));
	if (ret)
		return ret;
	/* As they stand in the EEPROM: it has the chip's byte order */
	for (i = 0; i < ARRAY_SIZE(ois_adjust); i++) {
		ret = ois_write(ois, ois_adjust[i],
				get_unaligned_be16(ois->adjust + 2 * i));
		if (ret)
			return ret;
	}

	return ois_write_list(ois, ois_settings, ARRAY_SIZE(ois_settings));
}

static void ois_start(struct work_struct *work)
{
	struct ois *ois = container_of(work, struct ois, start.work);
	struct device *dev = &ois->client->dev;
	u16 version = 0;
	int ret;

	ret = ois_get_file(ois, "apollo_ois.prog", &ois->prog, &ois->prog_len);
	if (!ret)
		ret = ois_get_file(ois, "apollo_ois.coeff", &ois->coeff,
				   &ois->coeff_len);
	if (ret) {
		dev_warn_once(dev, "no firmware (%d), the lens stays still\n",
			      ret);
		return;
	}

	guard(mutex)(&ois->lock);
	ret = ois_boot(ois);
	if (!ret)
		ret = ois_read(ois, OIS_REG_VERSION, &version);
	if (!ret && ois->enabled)
		ret = ois_write(ois, OIS_REG_CTRL, OIS_CTRL_ON);
	if (ret) {
		if (READ_ONCE(ois->powered))
			dev_err(dev, "start failed: %d\n", ret);
		return;
	}
	ois->running = true;
	dev_dbg(dev, "running, program version %u\n", version);
}

static ssize_t stabilise_show(struct device *dev, struct device_attribute *attr,
			      char *buf)
{
	struct ois *ois = dev_get_drvdata(dev);

	return sysfs_emit(buf, "%d\n", ois->enabled);
}

static ssize_t stabilise_store(struct device *dev,
			       struct device_attribute *attr, const char *buf,
			       size_t count)
{
	struct ois *ois = dev_get_drvdata(dev);
	bool on;
	int ret;

	ret = kstrtobool(buf, &on);
	if (ret)
		return ret;
	guard(mutex)(&ois->lock);
	if (ois->running)
		ret = ois_write(ois, OIS_REG_CTRL,
				on ? OIS_CTRL_ON : OIS_CTRL_CENTRE);
	if (!ret)
		ois->enabled = on;

	return ret ?: count;
}
static DEVICE_ATTR_RW(stabilise);

static struct attribute *ois_attrs[] = {
	&dev_attr_stabilise.attr,
	NULL
};
ATTRIBUTE_GROUPS(ois);

static int ois_runtime_resume(struct device *dev)
{
	struct ois *ois = dev_get_drvdata(dev);
	int ret;

	ret = regulator_enable(ois->vdd);
	if (ret)
		return ret;
	WRITE_ONCE(ois->powered, true);
	schedule_delayed_work(&ois->start, msecs_to_jiffies(OIS_START_DELAY_MS));

	return 0;
}

static int ois_runtime_suspend(struct device *dev)
{
	struct ois *ois = dev_get_drvdata(dev);

	WRITE_ONCE(ois->powered, false);
	cancel_delayed_work_sync(&ois->start);
	scoped_guard(mutex, &ois->lock)
		ois->running = false;

	return regulator_disable(ois->vdd);
}

static int ois_read_adjust(struct ois *ois)
{
	struct device *dev = &ois->client->dev;
	size_t len;
	u8 *data __free(kfree) = NULL;
	struct nvmem_cell *cell;

	cell = nvmem_cell_get(dev, "adjustment");
	if (IS_ERR(cell))
		return PTR_ERR(cell);
	data = nvmem_cell_read(cell, &len);
	nvmem_cell_put(cell);
	if (IS_ERR(data))
		return PTR_ERR(no_free_ptr(data));
	/* An empty EEPROM reads as ones */
	if (len != sizeof(ois->adjust) || !memchr_inv(data, 0xff, len))
		return -EINVAL;
	memcpy(ois->adjust, data, len);

	return 0;
}

static int ois_probe(struct i2c_client *client)
{
	struct device *dev = &client->dev;
	struct device_node *np;
	struct i2c_client *camera;
	struct ois *ois;
	int ret;

	ois = devm_kzalloc(dev, sizeof(*ois), GFP_KERNEL);
	if (!ois)
		return -ENOMEM;
	ois->client = client;
	ois->enabled = true;
	i2c_set_clientdata(client, ois);
	INIT_DELAYED_WORK(&ois->start, ois_start);
	ret = devm_mutex_init(dev, &ois->lock);
	if (ret)
		return ret;

	ois->vdd = devm_regulator_get(dev, "vdd");
	if (IS_ERR(ois->vdd))
		return dev_err_probe(dev, PTR_ERR(ois->vdd), "no vdd\n");

	ret = ois_read_adjust(ois);
	if (ret)
		return dev_err_probe(dev, ret, "no adjustment in the EEPROM\n");

	np = of_parse_phandle(dev->of_node, "xiaomi,camera", 0);
	if (!np)
		return dev_err_probe(dev, -EINVAL, "no camera named\n");
	camera = of_find_i2c_device_by_node(np);
	of_node_put(np);
	if (!camera)
		return -EPROBE_DEFER;

	pm_runtime_enable(dev);
	ois->link = device_link_add(&camera->dev, dev,
				    DL_FLAG_PM_RUNTIME | DL_FLAG_STATELESS);
	put_device(&camera->dev);
	if (!ois->link) {
		pm_runtime_disable(dev);
		return dev_err_probe(dev, -EINVAL, "no link to the camera\n");
	}

	return 0;
}

static void ois_remove(struct i2c_client *client)
{
	struct device *dev = &client->dev;
	struct ois *ois = i2c_get_clientdata(client);

	device_link_del(ois->link);
	pm_runtime_disable(dev);
	if (!pm_runtime_status_suspended(dev))
		ois_runtime_suspend(dev);
	pm_runtime_set_suspended(dev);
}

static const struct dev_pm_ops ois_pm_ops = {
	RUNTIME_PM_OPS(ois_runtime_suspend, ois_runtime_resume, NULL)
	SYSTEM_SLEEP_PM_OPS(pm_runtime_force_suspend, pm_runtime_force_resume)
};

static const struct of_device_id ois_of_match[] = {
	{ .compatible = "xiaomi,apollo-ois" },
	{ }
};
MODULE_DEVICE_TABLE(of, ois_of_match);

static struct i2c_driver ois_driver = {
	.driver = {
		.name = "apollo-ois",
		.of_match_table = ois_of_match,
		.pm = pm_ptr(&ois_pm_ops),
		.dev_groups = ois_groups,
	},
	.probe = ois_probe,
	.remove = ois_remove,
};
module_i2c_driver(ois_driver);

MODULE_DESCRIPTION("Xiaomi Mi 10T Pro wide camera stabiliser");
MODULE_FIRMWARE("apollo_ois.prog");
MODULE_FIRMWARE("apollo_ois.coeff");
MODULE_LICENSE("GPL");
