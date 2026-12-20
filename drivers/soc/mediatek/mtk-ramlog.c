// SPDX-License-Identifier: GPL-2.0
#include <linux/console.h>
#include <linux/init.h>
#include <linux/io.h>
#include <linux/kernel.h>
#include <linux/minmax.h>

#define MTK_RC_BASE	0x44400000UL
#define MTK_RC_SIZE	0x10000U
#define MTK_RC_HDR_SZ	0x80U
#define MTK_RC_DATA_SZ	(MTK_RC_SIZE - MTK_RC_HDR_SZ)

static void __iomem *rc_base;
static u32 rc_pos;

static void mtk_rc_write(struct console *c, const char *s, unsigned int n)
{
	if (!rc_base)
		return;
	while (n--) {
		writeb_relaxed(*s++, rc_base + MTK_RC_HDR_SZ + (rc_pos % MTK_RC_DATA_SZ));
		rc_pos++;
	}
	writel_relaxed(rc_pos % MTK_RC_DATA_SZ, rc_base + 0x34);
	writel_relaxed(min_t(u32, rc_pos, MTK_RC_DATA_SZ), rc_base + 0x38);
}

static struct console mtk_rc_con = {
	.name = "mtkram",
	.write = mtk_rc_write,
	.flags = CON_PRINTBUFFER | CON_ENABLED | CON_ANYTIME,
	.index = -1,
};

static int __init mtk_rc_init(void)
{
	rc_base = ioremap_wc(MTK_RC_BASE, MTK_RC_SIZE);
	if (!rc_base)
		return -ENOMEM;
	memset_io(rc_base, 0, MTK_RC_SIZE);
	writel(0x43474244, rc_base + 0x00); /* "DBGC" */
	writel(MTK_RC_SIZE, rc_base + 0x28); /* sz_buffer */
	writel(0x00000040, rc_base + 0x2c); /* off_linux */
	writel(MTK_RC_HDR_SZ, rc_base + 0x30); /* off_console */
	writel(MTK_RC_DATA_SZ, rc_base + 0x3c); /* sz_console */
	register_console(&mtk_rc_con);
	pr_info("mtk-ramlog: early console active at 0x%lx (%u bytes)\n",
		MTK_RC_BASE, MTK_RC_SIZE);
	return 0;
}
early_initcall(mtk_rc_init);
