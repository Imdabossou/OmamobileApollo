// SPDX-License-Identifier: GPL-2.0-only
/*
 * Power-on and status lines of the SDX55M modem paired with SM8250
 * (Xiaomi apollo). The modem has no power GPIO: it boots on a software
 * warm reset of its PMX55 PON block over SPMI, like the downstream esoc
 * driver (sdx55m_toggle_soft_reset) does, then AP2MDM_STATUS is raised and
 * the modem shows up on PCIe.
 */

#include <linux/delay.h>
#include <linux/gpio/consumer.h>
#include <linux/interrupt.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/regmap.h>
#include <linux/sysfs.h>

#define PON_SW_RST_S2_CTL	0x62
#define PON_SW_RST_S2_CTL2	0x63
#define PON_SW_RST_GO		0x64
#define PON_RESET_EN		BIT(7)
#define PON_SW_RST_GO_VAL	0xa5
#define PON_TYPE_WARM_RESET	0x01

struct sdx55m_pon {
	struct device *dev;
	struct regmap *regmap;
	u32 base;
	struct gpio_desc *ap2mdm_status;
	struct gpio_desc *ap2mdm_errfatal;
	struct gpio_desc *mdm2ap_status;
	struct gpio_desc *mdm2ap_errfatal;
};

static int sdx55m_pon_warm_reset(struct sdx55m_pon *pon)
{
	int ret;

	ret = regmap_write(pon->regmap, pon->base + PON_SW_RST_S2_CTL2, 0);
	if (ret)
		return ret;
	usleep_range(500, 600);
	ret = regmap_write(pon->regmap, pon->base + PON_SW_RST_S2_CTL,
			   PON_TYPE_WARM_RESET);
	if (ret)
		return ret;
	ret = regmap_write(pon->regmap, pon->base + PON_SW_RST_S2_CTL2,
			   PON_RESET_EN);
	if (ret)
		return ret;
	usleep_range(500, 600);
	return regmap_write(pon->regmap, pon->base + PON_SW_RST_GO,
			    PON_SW_RST_GO_VAL);
}

static int sdx55m_pon_power_on(struct sdx55m_pon *pon)
{
	int ret;

	gpiod_set_value_cansleep(pon->ap2mdm_status, 0);
	ret = sdx55m_pon_warm_reset(pon);
	if (ret) {
		dev_err(pon->dev, "SPMI warm reset failed: %d\n", ret);
		return ret;
	}
	/* let the PON sequence complete before signalling the AP is up */
	msleep(150);
	gpiod_set_value_cansleep(pon->ap2mdm_status, 1);
	dev_info(pon->dev, "modem reset, AP2MDM_STATUS high, MDM2AP_STATUS=%d\n",
		 gpiod_get_value_cansleep(pon->mdm2ap_status));
	return 0;
}

static irqreturn_t sdx55m_pon_status_irq(int irq, void *data)
{
	struct sdx55m_pon *pon = data;

	dev_info(pon->dev, "MDM2AP_STATUS -> %d\n",
		 gpiod_get_value_cansleep(pon->mdm2ap_status));
	return IRQ_HANDLED;
}

static irqreturn_t sdx55m_pon_errfatal_irq(int irq, void *data)
{
	struct sdx55m_pon *pon = data;

	dev_warn(pon->dev, "MDM2AP_ERRFATAL -> %d (modem crash?)\n",
		 gpiod_get_value_cansleep(pon->mdm2ap_errfatal));
	return IRQ_HANDLED;
}

static ssize_t reset_store(struct device *dev, struct device_attribute *attr,
			   const char *buf, size_t count)
{
	struct sdx55m_pon *pon = dev_get_drvdata(dev);
	int ret;

	ret = sdx55m_pon_power_on(pon);
	return ret ? ret : count;
}
static DEVICE_ATTR_WO(reset);

static ssize_t status_show(struct device *dev, struct device_attribute *attr,
			   char *buf)
{
	struct sdx55m_pon *pon = dev_get_drvdata(dev);

	return sysfs_emit(buf, "mdm2ap_status=%d mdm2ap_errfatal=%d\n",
			  gpiod_get_value_cansleep(pon->mdm2ap_status),
			  gpiod_get_value_cansleep(pon->mdm2ap_errfatal));
}
static DEVICE_ATTR_RO(status);

static struct attribute *sdx55m_pon_attrs[] = {
	&dev_attr_reset.attr,
	&dev_attr_status.attr,
	NULL
};
ATTRIBUTE_GROUPS(sdx55m_pon);

static int sdx55m_pon_request_irq(struct sdx55m_pon *pon, struct gpio_desc *gpio,
				  irq_handler_t handler, const char *name)
{
	int irq = gpiod_to_irq(gpio);

	if (irq < 0)
		return irq;
	return devm_request_threaded_irq(pon->dev, irq, NULL, handler,
					 IRQF_TRIGGER_RISING | IRQF_TRIGGER_FALLING |
					 IRQF_ONESHOT, name, pon);
}

static int sdx55m_pon_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct sdx55m_pon *pon;
	int ret;

	pon = devm_kzalloc(dev, sizeof(*pon), GFP_KERNEL);
	if (!pon)
		return -ENOMEM;
	pon->dev = dev;

	pon->regmap = dev_get_regmap(dev->parent, NULL);
	if (!pon->regmap)
		return dev_err_probe(dev, -ENODEV, "no parent regmap\n");

	ret = of_property_read_u32(dev->of_node, "reg", &pon->base);
	if (ret)
		return dev_err_probe(dev, ret, "no reg property\n");

	pon->ap2mdm_status = devm_gpiod_get(dev, "ap2mdm-status", GPIOD_OUT_LOW);
	if (IS_ERR(pon->ap2mdm_status))
		return dev_err_probe(dev, PTR_ERR(pon->ap2mdm_status), "ap2mdm-status\n");
	pon->ap2mdm_errfatal = devm_gpiod_get(dev, "ap2mdm-errfatal", GPIOD_OUT_LOW);
	if (IS_ERR(pon->ap2mdm_errfatal))
		return dev_err_probe(dev, PTR_ERR(pon->ap2mdm_errfatal), "ap2mdm-errfatal\n");
	pon->mdm2ap_status = devm_gpiod_get(dev, "mdm2ap-status", GPIOD_IN);
	if (IS_ERR(pon->mdm2ap_status))
		return dev_err_probe(dev, PTR_ERR(pon->mdm2ap_status), "mdm2ap-status\n");
	pon->mdm2ap_errfatal = devm_gpiod_get(dev, "mdm2ap-errfatal", GPIOD_IN);
	if (IS_ERR(pon->mdm2ap_errfatal))
		return dev_err_probe(dev, PTR_ERR(pon->mdm2ap_errfatal), "mdm2ap-errfatal\n");

	ret = sdx55m_pon_request_irq(pon, pon->mdm2ap_status,
				     sdx55m_pon_status_irq, "mdm2ap-status");
	if (ret)
		dev_warn(dev, "no MDM2AP_STATUS irq: %d\n", ret);
	ret = sdx55m_pon_request_irq(pon, pon->mdm2ap_errfatal,
				     sdx55m_pon_errfatal_irq, "mdm2ap-errfatal");
	if (ret)
		dev_warn(dev, "no MDM2AP_ERRFATAL irq: %d\n", ret);

	platform_set_drvdata(pdev, pon);

	/* The modem is already in PBL at boot; a reset drops the trained PCIe link */
	gpiod_set_value_cansleep(pon->ap2mdm_status, 1);
	dev_info(dev, "AP2MDM_STATUS high, MDM2AP_STATUS=%d\n",
		 gpiod_get_value_cansleep(pon->mdm2ap_status));
	return 0;
}

static const struct of_device_id sdx55m_pon_of_match[] = {
	{ .compatible = "qcom,sdx55m-pon" },
	{ }
};
MODULE_DEVICE_TABLE(of, sdx55m_pon_of_match);

static struct platform_driver sdx55m_pon_driver = {
	.probe = sdx55m_pon_probe,
	.driver = {
		.name = "sdx55m-pon",
		.of_match_table = sdx55m_pon_of_match,
		.dev_groups = sdx55m_pon_groups,
	},
};
module_platform_driver(sdx55m_pon_driver);

MODULE_DESCRIPTION("SDX55M modem power-on via PMX55 PON");
MODULE_LICENSE("GPL");
