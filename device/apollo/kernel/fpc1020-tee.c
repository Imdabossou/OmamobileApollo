// SPDX-License-Identifier: GPL-2.0-only
/*
 * fpc1020-tee: power, reset and the finger interrupt of an FPC fingerprint
 * sensor read by a trusted app (Xiaomi Mi 10T Pro and others on SM8250).
 *
 * The sensor sits on an SPI bus the secure world owns: capture and matching
 * happen in FPC's trusted app, driven by FPC's HAL in vendor userspace. The
 * HAL needs only this from the kernel, through sysfs files on the platform
 * device whose modalias names "fingerprint_fpc" (the node's name):
 *
 *   device_prepare  "enable" powers the sensor and resets it, "disable" off
 *   hw_reset        "reset" pulses the reset line
 *   irq             reads the interrupt line; poll() wakes on a finger
 *   irq_enable      "1"/"0" unmasks or masks the interrupt
 *   wakeup_enable   "enable"/"disable": a finger wakes the system
 *   fingerdown_wait "enable"/"disable": accepted, the HAL's own state
 *   request_vreg, regulator_enable, pinctl_set, clk_enable, vendor,
 *   handle_wakelock, power_cfg: accepted, as the vendor driver's are; the
 *   resources they stood for are taken at probe here.
 *
 * Written for mainline from the sysfs interface of FPC's fpc1020_tee driver.
 */

#include <linux/delay.h>
#include <linux/gpio/consumer.h>
#include <linux/interrupt.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/pm_wakeup.h>
#include <linux/regulator/consumer.h>
#include <linux/sysfs.h>

#define FPC_TTW_HOLD_MS		1000

struct fpc {
	struct device *dev;
	struct regulator *vdd;
	struct gpio_desc *reset;
	struct gpio_desc *irq_gpio;
	int irq;
	struct mutex lock;	/* power state, irq mask */
	bool prepared;
	bool irq_masked;
	bool wakeup;
	bool fingerdown_wait;
};

/* Reset: high, low, high, as the vendor driver times it. */
static void fpc_hw_reset(struct fpc *fpc)
{
	gpiod_set_value_cansleep(fpc->reset, 0);
	usleep_range(5000, 5100);
	gpiod_set_value_cansleep(fpc->reset, 1);
	usleep_range(5000, 5100);
	gpiod_set_value_cansleep(fpc->reset, 0);
	usleep_range(5000, 5100);
	dev_dbg(fpc->dev, "irq after reset: %d\n",
		gpiod_get_value_cansleep(fpc->irq_gpio));
}

static int fpc_power(struct fpc *fpc, bool on)
{
	int ret = 0;

	lockdep_assert_held(&fpc->lock);
	if (on == fpc->prepared)
		return 0;
	if (on) {
		gpiod_set_value_cansleep(fpc->reset, 1);
		ret = regulator_enable(fpc->vdd);
		if (ret)
			return ret;
		usleep_range(1000, 1100);
		fpc_hw_reset(fpc);
		if (fpc->wakeup)
			enable_irq_wake(fpc->irq);
	} else {
		if (fpc->wakeup)
			disable_irq_wake(fpc->irq);
		gpiod_set_value_cansleep(fpc->reset, 1);
		usleep_range(1000, 1100);
		regulator_disable(fpc->vdd);
	}
	fpc->prepared = on;
	return 0;
}

static irqreturn_t fpc_irq(int irq, void *data)
{
	struct fpc *fpc = data;

	if (READ_ONCE(fpc->wakeup) && READ_ONCE(fpc->prepared))
		pm_wakeup_event(fpc->dev, FPC_TTW_HOLD_MS);
	sysfs_notify(&fpc->dev->kobj, NULL, "irq");
	return IRQ_HANDLED;
}

static ssize_t device_prepare_store(struct device *dev,
				    struct device_attribute *attr,
				    const char *buf, size_t count)
{
	struct fpc *fpc = dev_get_drvdata(dev);
	int ret;

	mutex_lock(&fpc->lock);
	if (sysfs_streq(buf, "enable"))
		ret = fpc_power(fpc, true);
	else if (sysfs_streq(buf, "disable"))
		ret = fpc_power(fpc, false);
	else
		ret = -EINVAL;
	mutex_unlock(&fpc->lock);
	return ret ? ret : count;
}
static DEVICE_ATTR_WO(device_prepare);

static ssize_t hw_reset_store(struct device *dev,
			      struct device_attribute *attr,
			      const char *buf, size_t count)
{
	struct fpc *fpc = dev_get_drvdata(dev);

	if (!sysfs_streq(buf, "reset"))
		return -EINVAL;
	mutex_lock(&fpc->lock);
	fpc_hw_reset(fpc);
	mutex_unlock(&fpc->lock);
	return count;
}
static DEVICE_ATTR_WO(hw_reset);

static ssize_t irq_show(struct device *dev, struct device_attribute *attr,
			char *buf)
{
	struct fpc *fpc = dev_get_drvdata(dev);

	return sysfs_emit(buf, "%d\n", gpiod_get_value_cansleep(fpc->irq_gpio));
}

/* The vendor driver logs a write, for latency measurements: accept it. */
static ssize_t irq_store(struct device *dev, struct device_attribute *attr,
			 const char *buf, size_t count)
{
	return count;
}
static DEVICE_ATTR_RW(irq);

static ssize_t irq_enable_store(struct device *dev,
				struct device_attribute *attr,
				const char *buf, size_t count)
{
	struct fpc *fpc = dev_get_drvdata(dev);
	bool on;

	if (kstrtobool(buf, &on))
		return -EINVAL;
	mutex_lock(&fpc->lock);
	if (on && fpc->irq_masked)
		enable_irq(fpc->irq);
	else if (!on && !fpc->irq_masked)
		disable_irq(fpc->irq);
	fpc->irq_masked = !on;
	mutex_unlock(&fpc->lock);
	return count;
}
static DEVICE_ATTR_WO(irq_enable);

static ssize_t wakeup_enable_store(struct device *dev,
				   struct device_attribute *attr,
				   const char *buf, size_t count)
{
	struct fpc *fpc = dev_get_drvdata(dev);
	bool on;

	if (sysfs_streq(buf, "enable"))
		on = true;
	else if (sysfs_streq(buf, "disable"))
		on = false;
	else
		return -EINVAL;
	mutex_lock(&fpc->lock);
	if (fpc->prepared && on != fpc->wakeup) {
		if (on)
			enable_irq_wake(fpc->irq);
		else
			disable_irq_wake(fpc->irq);
	}
	WRITE_ONCE(fpc->wakeup, on);
	mutex_unlock(&fpc->lock);
	return count;
}
static DEVICE_ATTR_WO(wakeup_enable);

static struct device_attribute dev_attr_power_cfg =
	__ATTR(power_cfg, 0200, NULL, wakeup_enable_store);

static ssize_t fingerdown_wait_store(struct device *dev,
				     struct device_attribute *attr,
				     const char *buf, size_t count)
{
	struct fpc *fpc = dev_get_drvdata(dev);

	if (sysfs_streq(buf, "enable"))
		fpc->fingerdown_wait = true;
	else if (sysfs_streq(buf, "disable"))
		fpc->fingerdown_wait = false;
	else
		return -EINVAL;
	return count;
}
static DEVICE_ATTR_WO(fingerdown_wait);

/* Files the HAL writes whose resources are this driver's already. */
static ssize_t accept_store(struct device *dev, struct device_attribute *attr,
			    const char *buf, size_t count)
{
	return count;
}
static struct device_attribute dev_attr_request_vreg =
	__ATTR(request_vreg, 0200, NULL, accept_store);
static struct device_attribute dev_attr_regulator_enable =
	__ATTR(regulator_enable, 0200, NULL, accept_store);
static struct device_attribute dev_attr_pinctl_set =
	__ATTR(pinctl_set, 0200, NULL, accept_store);
static struct device_attribute dev_attr_clk_enable =
	__ATTR(clk_enable, 0200, NULL, accept_store);
static struct device_attribute dev_attr_vendor =
	__ATTR(vendor, 0200, NULL, accept_store);
static struct device_attribute dev_attr_handle_wakelock =
	__ATTR(handle_wakelock, 0200, NULL, accept_store);

static struct attribute *fpc_attrs[] = {
	&dev_attr_device_prepare.attr,
	&dev_attr_hw_reset.attr,
	&dev_attr_irq.attr,
	&dev_attr_irq_enable.attr,
	&dev_attr_wakeup_enable.attr,
	&dev_attr_power_cfg.attr,
	&dev_attr_fingerdown_wait.attr,
	&dev_attr_request_vreg.attr,
	&dev_attr_regulator_enable.attr,
	&dev_attr_pinctl_set.attr,
	&dev_attr_clk_enable.attr,
	&dev_attr_vendor.attr,
	&dev_attr_handle_wakelock.attr,
	NULL
};
ATTRIBUTE_GROUPS(fpc);

static int fpc_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct fpc *fpc;
	int ret;

	fpc = devm_kzalloc(dev, sizeof(*fpc), GFP_KERNEL);
	if (!fpc)
		return -ENOMEM;
	fpc->dev = dev;
	mutex_init(&fpc->lock);
	platform_set_drvdata(pdev, fpc);

	fpc->vdd = devm_regulator_get(dev, "vdd");
	if (IS_ERR(fpc->vdd))
		return dev_err_probe(dev, PTR_ERR(fpc->vdd), "vdd\n");
	/* Asserted: the sensor stays in reset until the HAL prepares it */
	fpc->reset = devm_gpiod_get(dev, "reset", GPIOD_OUT_HIGH);
	if (IS_ERR(fpc->reset))
		return dev_err_probe(dev, PTR_ERR(fpc->reset), "reset gpio\n");
	fpc->irq_gpio = devm_gpiod_get(dev, "irq", GPIOD_IN);
	if (IS_ERR(fpc->irq_gpio))
		return dev_err_probe(dev, PTR_ERR(fpc->irq_gpio), "irq gpio\n");
	fpc->irq = gpiod_to_irq(fpc->irq_gpio);
	if (fpc->irq < 0)
		return fpc->irq;

	device_init_wakeup(dev, true);
	fpc->wakeup = true;
	ret = devm_request_threaded_irq(dev, fpc->irq, NULL, fpc_irq,
					IRQF_TRIGGER_RISING | IRQF_ONESHOT,
					"fpc1020", fpc);
	if (ret)
		return dev_err_probe(dev, ret, "irq\n");
	dev_info(dev, "FPC sensor, powered off until the HAL prepares it\n");
	return 0;
}

static void fpc_remove(struct platform_device *pdev)
{
	struct fpc *fpc = platform_get_drvdata(pdev);

	mutex_lock(&fpc->lock);
	fpc_power(fpc, false);
	mutex_unlock(&fpc->lock);
	device_init_wakeup(&pdev->dev, false);
}

static const struct of_device_id fpc_of_match[] = {
	{ .compatible = "fpc,fpc1020" },
	{ }
};
MODULE_DEVICE_TABLE(of, fpc_of_match);

static struct platform_driver fpc_driver = {
	.probe = fpc_probe,
	.remove = fpc_remove,
	.driver = {
		.name = "fpc1020-tee",
		.of_match_table = fpc_of_match,
		.dev_groups = fpc_groups,
	},
};
module_platform_driver(fpc_driver);

MODULE_DESCRIPTION("FPC fingerprint sensor power and interrupt for a TEE");
MODULE_LICENSE("GPL");
