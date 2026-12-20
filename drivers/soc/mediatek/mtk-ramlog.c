// SPDX-License-Identifier: GPL-2.0
#include <linux/console.h>
#include <linux/init.h>
#include <linux/io.h>
#include <linux/kernel.h>
#include <linux/minmax.h>

#define MTK_RC_BASE	0x44400000UL
#define MTK_RC_SIZE	0x10000U
#define MTK_RC_LOG_OFF	0x400U
#define MTK_RC_DATA_SZ	(MTK_RC_SIZE - MTK_RC_LOG_OFF)

static void __iomem *rc_base;
static u32 rc_pos;

static void mtk_rc_write(struct console *c, const char *s, unsigned int n)
{
	if (!rc_base)
		return;
	while (n--) {
		writeb_relaxed(*s++, rc_base + MTK_RC_LOG_OFF + (rc_pos % MTK_RC_DATA_SZ));
		rc_pos++;
	}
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
	/* Preserve 0x000..0x3ff (LK DBGC header + H1/H2/A1..A4 breadcrumbs) */
	writel(0x000a3143, rc_base + 0x218); /* "C1\n" */
	memset_io(rc_base + MTK_RC_LOG_OFF, 0, MTK_RC_DATA_SZ);
	register_console(&mtk_rc_con);
	pr_info("mtk-ramlog: console_initcall active at 0x%lx+0x%x\n",
		MTK_RC_BASE, MTK_RC_LOG_OFF);
	return 0;
}
console_initcall(mtk_rc_init);
