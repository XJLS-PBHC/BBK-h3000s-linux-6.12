// SPDX-License-Identifier: GPL-2.0-only
/*
 * BOE NT35523 1536x2048 dual-DSI panel for BBK S3 Pro (H3000S).
 *
 * The bootloader (LK) owns the panel power/reset/ID GPIOs and initializes
 * the NT35523 before Linux starts.  Keep the LK-initialized panel untouched;
 * this driver only exposes the display mode and backlight to DRM/DSI and
 * skips tearing down the panel on disable/unprepare/reboot.
 */

#include <linux/backlight.h>
#include <linux/module.h>
#include <linux/of.h>

#include <drm/drm_mipi_dsi.h>
#include <drm/drm_modes.h>
#include <drm/drm_panel.h>

struct nt35523 {
	struct drm_panel panel;
};

static const struct drm_display_mode nt35523_mode = {
	.clock		= 247932,
	.hdisplay	= 1536,
	.hsync_start	= 1536 + 200,
	.hsync_end	= 1536 + 200 + 4,
	.htotal		= 1536 + 200 + 4 + 200,
	.vdisplay	= 2048,
	.vsync_start	= 2048 + 40,
	.vsync_end	= 2048 + 40 + 2,
	.vtotal		= 2048 + 40 + 2 + 40,
	.width_mm	= 148,
	.height_mm	= 197,
};

static int nt35523_get_modes(struct drm_panel *panel,
			     struct drm_connector *connector)
{
	struct drm_display_mode *mode;

	mode = drm_mode_duplicate(connector->dev, &nt35523_mode);
	if (!mode)
		return -ENOMEM;

	drm_mode_set_name(mode);
	mode->type = DRM_MODE_TYPE_DRIVER | DRM_MODE_TYPE_PREFERRED;
	connector->display_info.width_mm = mode->width_mm;
	connector->display_info.height_mm = mode->height_mm;
	connector->display_info.bpc = 8;
	drm_mode_probed_add(connector, mode);

	return 1;
}

/* The panel is already initialized and powered by LK; never tear it down. */
static int nt35523_prepare(struct drm_panel *panel)
{
	return 0;
}

static int nt35523_enable(struct drm_panel *panel)
{
	return 0;
}

static int nt35523_disable(struct drm_panel *panel)
{
	return 0;
}

static int nt35523_unprepare(struct drm_panel *panel)
{
	return 0;
}

static const struct drm_panel_funcs nt35523_funcs = {
	.prepare	= nt35523_prepare,
	.enable		= nt35523_enable,
	.disable	= nt35523_disable,
	.unprepare	= nt35523_unprepare,
	.get_modes	= nt35523_get_modes,
};

static int nt35523_dsi_probe(struct mipi_dsi_device *dsi)
{
	struct nt35523 *ctx;
	int ret;

	ctx = devm_kzalloc(&dsi->dev, sizeof(*ctx), GFP_KERNEL);
	if (!ctx)
		return -ENOMEM;

	mipi_dsi_set_drvdata(dsi, ctx);

	drm_panel_init(&ctx->panel, &dsi->dev, &nt35523_funcs,
		       DRM_MODE_CONNECTOR_DSI);
	ctx->panel.prepare_prev_first = true;

	ret = drm_panel_of_backlight(&ctx->panel);
	if (ret)
		return dev_err_probe(&dsi->dev, ret,
				     "failed to get backlight\n");

	drm_panel_add(&ctx->panel);

	dsi->mode_flags = MIPI_DSI_MODE_VIDEO | MIPI_DSI_MODE_VIDEO_BURST |
			  MIPI_DSI_MODE_LPM | MIPI_DSI_CLOCK_NON_CONTINUOUS;
	dsi->format = MIPI_DSI_FMT_RGB888;
	dsi->lanes = 4;

	ret = mipi_dsi_attach(dsi);
	if (ret) {
		drm_panel_remove(&ctx->panel);
		return ret;
	}

	dev_info(&dsi->dev, "using bootloader-initialized NT35523 panel\n");
	return 0;
}

static void nt35523_dsi_remove(struct mipi_dsi_device *dsi)
{
	struct nt35523 *ctx = mipi_dsi_get_drvdata(dsi);

	mipi_dsi_detach(dsi);
	drm_panel_remove(&ctx->panel);
}

static const struct of_device_id nt35523_of_match[] = {
	{ .compatible = "boe,nt35523" },
	{ }
};
MODULE_DEVICE_TABLE(of, nt35523_of_match);

static struct mipi_dsi_driver nt35523_dsi_driver = {
	.probe		= nt35523_dsi_probe,
	.remove		= nt35523_dsi_remove,
	.driver = {
		.name		= "panel-boe-nt35523",
		.of_match_table	= nt35523_of_match,
	},
};
module_mipi_dsi_driver(nt35523_dsi_driver);

MODULE_DESCRIPTION("BOE NT35523 dual-DSI panel driver");
MODULE_LICENSE("GPL");
