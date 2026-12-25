// SPDX-License-Identifier: GPL-2.0-only
/*
 * Novatek NT36675 TDDI, 1080x2400 DSC video-mode LCD (Xiaomi Mi 10T "apollo",
 * downstream "xiaomi 37 02 0a video mode dsc dsi panel").
 */

#include <linux/backlight.h>
#include <linux/delay.h>
#include <linux/gpio/consumer.h>
#include <linux/input/nt36675.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/regulator/consumer.h>

#include <video/mipi_display.h>

#include <drm/display/drm_dsc.h>
#include <drm/display/drm_dsc_helper.h>
#include <drm/drm_mipi_dsi.h>
#include <drm/drm_modes.h>
#include <drm/drm_panel.h>
#include <drm/drm_probe_helper.h>

struct nt36675 {
	struct drm_panel panel;
	struct mipi_dsi_device *dsi;
	struct regulator *vddio;
	struct gpio_desc *reset_gpio;
	struct drm_dsc_config dsc;
	bool vddio_on;
	bool keep_power;	/* for the next unprepare only */
	struct mutex cabc_lock;	/* cabc, on */
	u8 cabc;
	bool on;
};

static inline struct nt36675 *to_nt36675(struct drm_panel *panel)
{
	return container_of(panel, struct nt36675, panel);
}

void nt36675_panel_keep_power(struct drm_panel *panel)
{
	to_nt36675(panel)->keep_power = true;
}
EXPORT_SYMBOL_GPL(nt36675_panel_keep_power);

static void nt36675_power_off(struct nt36675 *ctx)
{
	if (!ctx->vddio_on)
		return;

	gpiod_set_value_cansleep(ctx->reset_gpio, 1);
	regulator_disable(ctx->vddio);
	ctx->vddio_on = false;
}

/* Downstream: link clock fixed, refresh changed through the vertical front porch */
#define NT36675_HDISPLAY	1080
#define NT36675_HFP		40
#define NT36675_HPW		12
#define NT36675_HBP		43
#define NT36675_VDISPLAY	2400
#define NT36675_VPW		2
#define NT36675_VBP		26
#define NT36675_HTOTAL		(NT36675_HDISPLAY + NT36675_HFP + NT36675_HPW + NT36675_HBP)
#define NT36675_VTOTAL_144	(NT36675_VDISPLAY + 28 + NT36675_VPW + NT36675_VBP)
#define NT36675_CLOCK		(NT36675_HTOTAL * NT36675_VTOTAL_144 * 144 / 1000)

#define NT36675_MODE(hz, vfp)							\
	{									\
		.clock = NT36675_CLOCK,						\
		.hdisplay = NT36675_HDISPLAY,					\
		.hsync_start = NT36675_HDISPLAY + NT36675_HFP,			\
		.hsync_end = NT36675_HDISPLAY + NT36675_HFP + NT36675_HPW,	\
		.htotal = NT36675_HTOTAL,					\
		.vdisplay = NT36675_VDISPLAY,					\
		.vsync_start = NT36675_VDISPLAY + (vfp),			\
		.vsync_end = NT36675_VDISPLAY + (vfp) + NT36675_VPW,		\
		.vtotal = NT36675_VDISPLAY + (vfp) + NT36675_VPW + NT36675_VBP,	\
		.width_mm = 70,							\
		.height_mm = 154,						\
		.type = DRM_MODE_TYPE_DRIVER,					\
	}

/* vtotal(hz) = vtotal(144) * 144 / hz, to the nearest line */
#define NT36675_VFP(hz)		((NT36675_VTOTAL_144 * 144 + (hz) / 2) / (hz) -	\
				 NT36675_VDISPLAY - NT36675_VPW - NT36675_VBP)

/* The rates of the vendor's panel node; the first is the preferred one */
static const struct drm_display_mode nt36675_modes[] = {
	NT36675_MODE(144, 28),
	NT36675_MODE(120, NT36675_VFP(120)),
	NT36675_MODE(90, NT36675_VFP(90)),
	NT36675_MODE(60, NT36675_VFP(60)),
	NT36675_MODE(50, NT36675_VFP(50)),
	NT36675_MODE(48, NT36675_VFP(48)),
	NT36675_MODE(30, NT36675_VFP(30)),
};

static void nt36675_reset(struct nt36675 *ctx)
{
	/* downstream reset-sequence: <1 2>, <0 10>, <1 5>, <0 1>, <1 10> (level, ms) */
	gpiod_set_value_cansleep(ctx->reset_gpio, 0);
	usleep_range(2000, 3000);
	gpiod_set_value_cansleep(ctx->reset_gpio, 1);
	usleep_range(10000, 11000);
	gpiod_set_value_cansleep(ctx->reset_gpio, 0);
	usleep_range(5000, 6000);
	gpiod_set_value_cansleep(ctx->reset_gpio, 1);
	usleep_range(1000, 2000);
	gpiod_set_value_cansleep(ctx->reset_gpio, 0);
	usleep_range(10000, 11000);
}

static int nt36675_on(struct nt36675 *ctx)
{
	struct mipi_dsi_multi_context dsi_ctx = { .dsi = ctx->dsi };

	ctx->dsi->mode_flags |= MIPI_DSI_MODE_LPM;

	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xff, 0xe0);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xfb, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x35, 0x82);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xff, 0xf0);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xfb, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x5a, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x9f, 0x19);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x9c, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xff, 0xd0);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xfb, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xff, 0xc0);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xfb, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x9c, 0x11);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x9d, 0x11);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xff, 0x23);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xfb, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x00, 0x80);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x01, 0x84);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x05, 0x2d);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x06, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x07, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x08, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x09, 0x45);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x11, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x12, 0x95);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x15, 0x68);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x16, 0x0b);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x29, 0x0a);
	/* CABC */
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x30, 0xff);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x31, 0xfe);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x32, 0xfd);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x33, 0xfb);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x34, 0xf8);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x35, 0xf5);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x36, 0xf3);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x37, 0xf2);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x38, 0xf2);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x39, 0xf2);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x3a, 0xef);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x3b, 0xec);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x3d, 0xe9);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x3f, 0xe5);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x40, 0xe5);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x41, 0xe5);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x2a, 0x13);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x45, 0xff);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x46, 0xf4);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x47, 0xe7);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x48, 0xda);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x49, 0xcd);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x4a, 0xc0);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x4b, 0xb3);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x4c, 0xb2);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x4d, 0xb2);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x4e, 0xb2);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x4f, 0x99);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x50, 0x80);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x51, 0x68);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x52, 0x66);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x53, 0x66);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x54, 0x66);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x2b, 0x0e);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x58, 0xff);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x59, 0xfb);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x5a, 0xf7);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x5b, 0xf3);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x5c, 0xef);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x5d, 0xe3);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x5e, 0xda);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x5f, 0xd8);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x60, 0xd8);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x61, 0xd8);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x62, 0xcb);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x63, 0xbf);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x64, 0xb3);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x65, 0xb2);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x66, 0xb2);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x67, 0xb2);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xff, 0x27);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xfb, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x40, 0x20);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xff, 0x10);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, MIPI_DCS_SET_DISPLAY_BRIGHTNESS, 0x0f, 0xff);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, MIPI_DCS_WRITE_CONTROL_DISPLAY, 0x24);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xff, 0x10);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xfb, 0x01);
	mipi_dsi_dcs_set_tear_on_multi(&dsi_ctx, MIPI_DSI_DCS_TEAR_MODE_VBLANK);
	mipi_dsi_dcs_exit_sleep_mode_multi(&dsi_ctx);
	mipi_dsi_msleep(&dsi_ctx, 70);
	mipi_dsi_dcs_set_display_on_multi(&dsi_ctx);
	/* ESD */
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xff, 0x27);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xfb, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x3f, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x43, 0x08);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x40, 0x25);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xff, 0x10);

	return dsi_ctx.accum_err;
}

/*
 * Content adaptive backlight: the panel lightens dark pictures and asks the
 * backlight (qcom,cabc-sel) for that much less light. 0 off, 1 gentle, for text
 * and menus, 2 for photos, 3 strongest, for films.
 */
static int nt36675_set_cabc(struct nt36675 *ctx)
{
	struct mipi_dsi_multi_context dsi_ctx = { .dsi = ctx->dsi };

	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xff, 0x10);
	mipi_dsi_dcs_write_var_seq_multi(&dsi_ctx, MIPI_DCS_WRITE_POWER_SAVE,
					 ctx->cabc);

	return dsi_ctx.accum_err;
}

static ssize_t cabc_show(struct device *dev, struct device_attribute *attr,
			 char *buf)
{
	struct nt36675 *ctx = dev_get_drvdata(dev);

	return sysfs_emit(buf, "%u\n", ctx->cabc);
}

static ssize_t cabc_store(struct device *dev, struct device_attribute *attr,
			  const char *buf, size_t count)
{
	struct nt36675 *ctx = dev_get_drvdata(dev);
	int ret;
	u8 val;

	ret = kstrtou8(buf, 0, &val);
	if (ret)
		return ret;
	if (val > 3)
		return -EINVAL;
	guard(mutex)(&ctx->cabc_lock);
	ctx->cabc = val;
	if (ctx->on)
		ret = nt36675_set_cabc(ctx);

	return ret ?: count;
}
static DEVICE_ATTR_RW(cabc);

static struct attribute *nt36675_attrs[] = {
	&dev_attr_cabc.attr,
	NULL
};
ATTRIBUTE_GROUPS(nt36675);

static int nt36675_off(struct nt36675 *ctx)
{
	struct mipi_dsi_multi_context dsi_ctx = { .dsi = ctx->dsi };

	ctx->dsi->mode_flags &= ~MIPI_DSI_MODE_LPM;

	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xff, 0x27);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xfb, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x3f, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xff, 0x10);
	mipi_dsi_dcs_set_display_off_multi(&dsi_ctx);
	mipi_dsi_dcs_enter_sleep_mode_multi(&dsi_ctx);
	mipi_dsi_msleep(&dsi_ctx, 70);

	return dsi_ctx.accum_err;
}

static int nt36675_prepare(struct drm_panel *panel)
{
	struct nt36675 *ctx = to_nt36675(panel);
	struct device *dev = &ctx->dsi->dev;
	struct drm_dsc_picture_parameter_set pps;
	int ret;

	ctx->keep_power = false;
	if (!ctx->vddio_on) {
		ret = regulator_enable(ctx->vddio);
		if (ret < 0) {
			dev_err(dev, "failed to enable vddio: %d\n", ret);
			return ret;
		}
		ctx->vddio_on = true;
	}
	usleep_range(1000, 2000);

	nt36675_reset(ctx);

	ret = nt36675_on(ctx);
	if (ret < 0) {
		dev_err(dev, "failed to initialize panel: %d\n", ret);
		goto err;
	}

	drm_dsc_pps_payload_pack(&pps, &ctx->dsc);
	ret = mipi_dsi_picture_parameter_set(ctx->dsi, &pps);
	if (ret < 0) {
		dev_err(dev, "failed to transmit PPS: %d\n", ret);
		goto err;
	}

	ret = mipi_dsi_compression_mode(ctx->dsi, true);
	if (ret < 0) {
		dev_err(dev, "failed to enable compression mode: %d\n", ret);
		goto err;
	}

	scoped_guard(mutex, &ctx->cabc_lock) {
		ctx->on = true;
		/* Off after a reset; a failure costs only the saving */
		if (ctx->cabc && nt36675_set_cabc(ctx))
			dev_warn(dev, "failed to set the backlight saving\n");
	}

	return 0;

err:
	nt36675_power_off(ctx);
	return ret;
}

static int nt36675_unprepare(struct drm_panel *panel)
{
	struct nt36675 *ctx = to_nt36675(panel);
	struct device *dev = &ctx->dsi->dev;
	int ret;

	scoped_guard(mutex, &ctx->cabc_lock)
		ctx->on = false;
	ret = nt36675_off(ctx);
	if (ret < 0)
		dev_err(dev, "failed to un-initialize panel: %d\n", ret);

	if (!ctx->keep_power)
		nt36675_power_off(ctx);
	ctx->keep_power = false;

	return 0;
}

static int nt36675_get_modes(struct drm_panel *panel,
			     struct drm_connector *connector)
{
	int i, count = 0;

	for (i = 0; i < ARRAY_SIZE(nt36675_modes); i++) {
		struct drm_display_mode *mode;

		mode = drm_mode_duplicate(connector->dev, &nt36675_modes[i]);
		if (!mode)
			return -ENOMEM;

		drm_mode_set_name(mode);
		if (i == 0)
			mode->type |= DRM_MODE_TYPE_PREFERRED;
		drm_mode_probed_add(connector, mode);
		count++;
	}

	connector->display_info.width_mm = nt36675_modes[0].width_mm;
	connector->display_info.height_mm = nt36675_modes[0].height_mm;

	return count;
}

static const struct drm_panel_funcs nt36675_panel_funcs = {
	.prepare = nt36675_prepare,
	.unprepare = nt36675_unprepare,
	.get_modes = nt36675_get_modes,
};

static int nt36675_probe(struct mipi_dsi_device *dsi)
{
	struct device *dev = &dsi->dev;
	struct nt36675 *ctx;
	int ret;

	ctx = devm_drm_panel_alloc(dev, struct nt36675, panel,
				   &nt36675_panel_funcs,
				   DRM_MODE_CONNECTOR_DSI);
	if (IS_ERR(ctx))
		return PTR_ERR(ctx);

	ctx->vddio = devm_regulator_get(dev, "vddio");
	if (IS_ERR(ctx->vddio))
		return dev_err_probe(dev, PTR_ERR(ctx->vddio), "failed to get vddio\n");

	ctx->reset_gpio = devm_gpiod_get(dev, "reset", GPIOD_ASIS);
	if (IS_ERR(ctx->reset_gpio))
		return dev_err_probe(dev, PTR_ERR(ctx->reset_gpio), "failed to get reset-gpios\n");

	ctx->dsi = dsi;
	mipi_dsi_set_drvdata(dsi, ctx);

	dsi->lanes = 4;
	dsi->format = MIPI_DSI_FMT_RGB888;
	dsi->mode_flags = MIPI_DSI_MODE_VIDEO | MIPI_DSI_MODE_VIDEO_BURST |
			  MIPI_DSI_MODE_VIDEO_HSE | MIPI_DSI_CLOCK_NON_CONTINUOUS |
			  MIPI_DSI_MODE_LPM;

	ctx->dsc.dsc_version_major = 1;
	ctx->dsc.dsc_version_minor = 1;
	ctx->dsc.slice_height = 20;
	ctx->dsc.slice_width = 540;
	ctx->dsc.slice_count = 2;
	ctx->dsc.bits_per_component = 8;
	ctx->dsc.bits_per_pixel = 8 << 4;
	ctx->dsc.block_pred_enable = true;
	dsi->dsc = &ctx->dsc;
	dsi->dsc_slice_per_pkt = 2;

	ctx->panel.prepare_prev_first = true;

	ret = devm_mutex_init(dev, &ctx->cabc_lock);
	if (ret)
		return ret;

	ret = drm_panel_of_backlight(&ctx->panel);
	if (ret)
		return dev_err_probe(dev, ret, "failed to get backlight\n");

	drm_panel_add(&ctx->panel);

	ret = mipi_dsi_attach(dsi);
	if (ret < 0) {
		drm_panel_remove(&ctx->panel);
		return dev_err_probe(dev, ret, "failed to attach to DSI host\n");
	}

	return 0;
}

static void nt36675_remove(struct mipi_dsi_device *dsi)
{
	struct nt36675 *ctx = mipi_dsi_get_drvdata(dsi);
	int ret;

	ret = mipi_dsi_detach(dsi);
	if (ret < 0)
		dev_err(&dsi->dev, "failed to detach from DSI host: %d\n", ret);

	drm_panel_remove(&ctx->panel);
	nt36675_power_off(ctx);
}

static const struct of_device_id nt36675_of_match[] = {
	{ .compatible = "novatek,nt36675" },
	{ /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, nt36675_of_match);

static struct mipi_dsi_driver nt36675_driver = {
	.probe = nt36675_probe,
	.remove = nt36675_remove,
	.driver = {
		.name = "panel-novatek-nt36675",
		.of_match_table = nt36675_of_match,
		.dev_groups = nt36675_groups,
	},
};
module_mipi_dsi_driver(nt36675_driver);

MODULE_DESCRIPTION("DRM driver for the Novatek NT36675 DSC video-mode DSI panel");
MODULE_LICENSE("GPL");
