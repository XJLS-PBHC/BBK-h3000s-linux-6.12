// SPDX-License-Identifier: GPL-2.0
/*
 * MT8173/MT8176 "mt-psci" CPU operations.
 *
 * The H3000S vendor BL31 implements PSCI v0.1: CPU_ON only latches the
 * warm-boot entry point and does not power up the core.  The CPU power
 * switches (SPM MTCMOS) have to be driven by the OS, exactly as the
 * vendor 3.18 mt_psci.c + mtcmos.c pair does.
 *
 * Core numbering follows the vendor physical layout:
 *   id 0-3 : CA7 (Cortex-A53) cores 0-3   (MPIDR Aff1 = 0)
 *   id 4-7 : CA15 (Cortex-A72) cores 0-3  (MPIDR Aff1 = 1)
 * MT8176 only populates id 0-5 (4x A53 + 2x A72).
 */

#ifdef CONFIG_ARM64

#define pr_fmt(fmt) "mtk-cpu-psci: " fmt

#include <linux/bits.h>
#include <linux/cpu.h>
#include <linux/delay.h>
#include <linux/errno.h>
#include <linux/init.h>
#include <linux/io.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/smp.h>
#include <linux/spinlock.h>

#include <asm/cpu_ops.h>
#include <asm/cputype.h>
#include <asm/smp_plat.h>

extern const struct cpu_operations cpu_psci_ops;

/* SPM registers (base 0x10006000) */
#define SPM_POWERON_CONFIG_SET		0x0000
#define SPM_CA7_CPU0_PWR_CON		0x0200
#define SPM_CA7_CPUTOP_PWR_CON		0x0208
#define SPM_CA7_CPU1_PWR_CON		0x0218
#define SPM_CA7_CPU2_PWR_CON		0x021c
#define SPM_CA7_CPU3_PWR_CON		0x0220
#define SPM_CA7_CPUTOP_L2_PDN		0x0244
#define SPM_CA7_CPU0_L1_PDN		0x025c
#define SPM_CA7_CPU1_L1_PDN		0x0264
#define SPM_CA7_CPU2_L1_PDN		0x026c
#define SPM_CA7_CPU3_L1_PDN		0x0274
#define SPM_CA15_CPU0_PWR_CON		0x02a0
#define SPM_CA15_CPU1_PWR_CON		0x02a4
#define SPM_CA15_CPU2_PWR_CON		0x02a8
#define SPM_CA15_CPU3_PWR_CON		0x02ac
#define SPM_CA15_CPUTOP_PWR_CON		0x02b0
#define SPM_CA15_L1_PWR_CON		0x02b4
#define SPM_CA15_L2_PWR_CON		0x02b8
#define SPM_SLEEP_DUAL_VCORE_PWR_CON	0x0404
#define SPM_PWR_STATUS			0x060c
#define SPM_PWR_STATUS_2ND		0x0610
#define SPM_SLEEP_TIMER_STA		0x0720

#define SPM_PROJECT_CODE		0x0b16

/* power switch bits */
#define PWR_RST_B			BIT(0)
#define PWR_ISO				BIT(1)
#define PWR_ON				BIT(2)
#define PWR_ON_2ND			BIT(3)
#define PWR_CLK_DIS			BIT(4)
#define SRAM_CKISO			BIT(5)
#define SRAM_ISOINT_B			BIT(6)

#define L1_PDN				BIT(0)
#define L1_PDN_ACK			BIT(8)
#define CA15_L2_PDN			BIT(0)
#define CA15_L2_PDN_ACK			BIT(8)
#define VCA15_PWR_ISO			BIT(13)

/* SPM_PWR_STATUS bits */
#define CA7_CPU0			BIT(9)
#define CA7_CPU1			BIT(10)
#define CA7_CPU2			BIT(11)
#define CA7_CPU3			BIT(12)
#define CA15_CPUTOP			BIT(15)
#define CA15_CPU0			BIT(16)
#define CA15_CPU1			BIT(17)
#define CA15_CPU2			BIT(18)
#define CA15_CPU3			BIT(19)

/* SPM_SLEEP_TIMER_STA standby WFI bits */
#define CA7_CPU0_STANDBYWFI		BIT(16)
#define CA7_CPU1_STANDBYWFI		BIT(17)
#define CA7_CPU2_STANDBYWFI		BIT(18)
#define CA7_CPU3_STANDBYWFI		BIT(19)
#define CA15_CPU0_STANDBYWFI		BIT(20)
#define CA15_CPU1_STANDBYWFI		BIT(21)
#define CA15_CPU2_STANDBYWFI		BIT(22)
#define CA15_CPU3_STANDBYWFI		BIT(23)
#define CA15_CPUTOP_STANDBYWFI		BIT(25)

/* INFRACFG (base 0x10001000) */
#define INFRA_TOPAXI_PROTECTEN		0x0220
#define INFRA_TOPAXI_PROTECTSTA1	0x0228
#define TOP_AXI_PROT_EN_CA15_ADB	BIT(30)

/* MCUCFG (base 0x10200000) */
#define CA15L_MISCDBG			0x020c
#define CA15L_ACINACTM			BIT(0)

#define MTCMOS_TIMEOUT_US		20000

static void __iomem *spm_base;
static void __iomem *infracfg_base;
static void __iomem *mcucfg_base;
static raw_spinlock_t mtcmos_lock;
static bool mtcmos_ready;

static inline u32 spm_read(u32 off)
{
	return readl(spm_base + off);
}

static inline void spm_write(u32 off, u32 val)
{
	writel(val, spm_base + off);
}

static int spm_wait_mask(u32 off, u32 mask, u32 target)
{
	unsigned int timeout = MTCMOS_TIMEOUT_US;

	while (timeout--) {
		if ((spm_read(off) & mask) == target)
			return 0;
		udelay(1);
	}

	pr_err("timeout: reg 0x%x mask 0x%x target 0x%x now 0x%x\n",
	       off, mask, target, spm_read(off));
	return -ETIMEDOUT;
}

static int spm_wait_core_status(u32 bit, bool on)
{
	u32 target = on ? bit : 0;
	int ret;

	ret = spm_wait_mask(SPM_PWR_STATUS, bit, target);
	if (ret)
		return ret;
	return spm_wait_mask(SPM_PWR_STATUS_2ND, bit, target);
}

static int mtk_infra_prot(u32 mask, bool set)
{
	unsigned int timeout = 100000; /* 1 s */
	u32 val, sta;

	val = readl(infracfg_base + INFRA_TOPAXI_PROTECTEN);
	if (set)
		val |= mask;
	else
		val &= ~mask;
	writel(val, infracfg_base + INFRA_TOPAXI_PROTECTEN);

	while (timeout--) {
		sta = readl(infracfg_base + INFRA_TOPAXI_PROTECTSTA1);
		if (set ? ((sta & mask) == mask) : !(sta & mask))
			return 0;
		udelay(10);
	}

	pr_err("bus protection %s timeout mask=0x%x sta=0x%x\n",
	       set ? "set" : "clear", mask, sta);
	return -ETIMEDOUT;
}

static inline void mtk_ca15_acinactm(bool set)
{
	u32 val = readl(mcucfg_base + CA15L_MISCDBG);

	if (set)
		val |= CA15L_ACINACTM;
	else
		val &= ~CA15L_ACINACTM;
	writel(val, mcucfg_base + CA15L_MISCDBG);
}

static const u32 ca7_pwr_con[4] = {
	SPM_CA7_CPU0_PWR_CON, SPM_CA7_CPU1_PWR_CON,
	SPM_CA7_CPU2_PWR_CON, SPM_CA7_CPU3_PWR_CON,
};
static const u32 ca7_l1_pdn[4] = {
	SPM_CA7_CPU0_L1_PDN, SPM_CA7_CPU1_L1_PDN,
	SPM_CA7_CPU2_L1_PDN, SPM_CA7_CPU3_L1_PDN,
};
static const u32 ca7_status_bit[4] = {
	CA7_CPU0, CA7_CPU1, CA7_CPU2, CA7_CPU3,
};
static const u32 ca7_wfi_bit[4] = {
	CA7_CPU0_STANDBYWFI, CA7_CPU1_STANDBYWFI,
	CA7_CPU2_STANDBYWFI, CA7_CPU3_STANDBYWFI,
};

static const u32 ca15_pwr_con[4] = {
	SPM_CA15_CPU0_PWR_CON, SPM_CA15_CPU1_PWR_CON,
	SPM_CA15_CPU2_PWR_CON, SPM_CA15_CPU3_PWR_CON,
};
static const u32 ca15_status_bit[4] = {
	CA15_CPU0, CA15_CPU1, CA15_CPU2, CA15_CPU3,
};
static const u32 ca15_wfi_bit[4] = {
	CA15_CPU0_STANDBYWFI, CA15_CPU1_STANDBYWFI,
	CA15_CPU2_STANDBYWFI, CA15_CPU3_STANDBYWFI,
};
static const u32 ca15_l1_pdn_bit[4] = {
	BIT(0), BIT(1), BIT(2), BIT(3),
};
static const u32 ca15_l1_ack_bit[4] = {
	BIT(8), BIT(9), BIT(10), BIT(11),
};

static int ca7_power_on(int core)
{
	u32 off = ca7_pwr_con[core];
	u32 l1 = ca7_l1_pdn[core];
	u32 bit = ca7_status_bit[core];
	unsigned long flags;
	int ret = 0;

	raw_spin_lock_irqsave(&mtcmos_lock, flags);

	spm_write(off, spm_read(off) | PWR_ON);
	udelay(1);
	spm_write(off, spm_read(off) | PWR_ON_2ND);
	ret = spm_wait_core_status(bit, true);
	if (ret)
		goto out;

	spm_write(off, spm_read(off) & ~PWR_ISO);
	spm_write(l1, spm_read(l1) & ~L1_PDN);
	ret = spm_wait_mask(l1, L1_PDN_ACK, 0);
	if (ret)
		goto out;

	udelay(1);
	spm_write(off, spm_read(off) | SRAM_ISOINT_B);
	spm_write(off, spm_read(off) & ~SRAM_CKISO);
	spm_write(off, spm_read(off) & ~PWR_CLK_DIS);
	spm_write(off, spm_read(off) | PWR_RST_B);

out:
	raw_spin_unlock_irqrestore(&mtcmos_lock, flags);
	return ret;
}

static int ca7_power_off(int core, bool check_wfi)
{
	u32 off = ca7_pwr_con[core];
	u32 l1 = ca7_l1_pdn[core];
	u32 bit = ca7_status_bit[core];
	unsigned long flags;
	int ret = 0;

	if (check_wfi) {
		ret = spm_wait_mask(SPM_SLEEP_TIMER_STA, ca7_wfi_bit[core],
				    ca7_wfi_bit[core]);
		if (ret)
			return ret;
	}

	raw_spin_lock_irqsave(&mtcmos_lock, flags);

	spm_write(off, spm_read(off) | PWR_ISO);
	spm_write(off, spm_read(off) | SRAM_CKISO);
	spm_write(off, spm_read(off) & ~SRAM_ISOINT_B);
	spm_write(l1, spm_read(l1) | L1_PDN);
	ret = spm_wait_mask(l1, L1_PDN_ACK, L1_PDN_ACK);
	if (ret)
		goto out;

	spm_write(off, spm_read(off) & ~PWR_RST_B);
	spm_write(off, spm_read(off) | PWR_CLK_DIS);
	spm_write(off, spm_read(off) & ~PWR_ON);
	spm_write(off, spm_read(off) & ~PWR_ON_2ND);
	ret = spm_wait_core_status(bit, false);

out:
	raw_spin_unlock_irqrestore(&mtcmos_lock, flags);
	return ret;
}

static int ca15_cpusys_power_on(void)
{
	unsigned long flags;
	int ret = 0;

	/*
	 * Vendor 3.18 also toggles CPU DCM when the chip is SW ver 01.
	 * The DCM block is already brought up by mtk-mt8173-dcm on this
	 * SoC revision, so only the dual-vcore isolation is cleared here.
	 */
	if (spm_read(SPM_SLEEP_DUAL_VCORE_PWR_CON) & VCA15_PWR_ISO)
		spm_write(SPM_SLEEP_DUAL_VCORE_PWR_CON,
			  spm_read(SPM_SLEEP_DUAL_VCORE_PWR_CON) &
			  ~VCA15_PWR_ISO);

	raw_spin_lock_irqsave(&mtcmos_lock, flags);

	spm_write(SPM_CA15_CPUTOP_PWR_CON,
		  spm_read(SPM_CA15_CPUTOP_PWR_CON) | PWR_ON);
	ret = spm_wait_mask(SPM_PWR_STATUS, CA15_CPUTOP, CA15_CPUTOP);
	if (ret)
		goto out;

	spm_write(SPM_CA15_CPUTOP_PWR_CON,
		  spm_read(SPM_CA15_CPUTOP_PWR_CON) | PWR_ON_2ND);
	ret = spm_wait_mask(SPM_PWR_STATUS_2ND, CA15_CPUTOP, CA15_CPUTOP);
	if (ret)
		goto out;

	spm_write(SPM_CA15_CPUTOP_PWR_CON,
		  spm_read(SPM_CA15_CPUTOP_PWR_CON) & ~PWR_CLK_DIS);

	spm_write(SPM_CA15_L2_PWR_CON,
		  spm_read(SPM_CA15_L2_PWR_CON) & ~CA15_L2_PDN);
	ret = spm_wait_mask(SPM_CA15_L2_PWR_CON, CA15_L2_PDN_ACK, 0);
	if (ret)
		goto out;

	spm_write(SPM_CA15_CPUTOP_PWR_CON,
		  spm_read(SPM_CA15_CPUTOP_PWR_CON) | SRAM_ISOINT_B);
	spm_write(SPM_CA15_CPUTOP_PWR_CON,
		  spm_read(SPM_CA15_CPUTOP_PWR_CON) & ~SRAM_CKISO);
	spm_write(SPM_CA15_CPUTOP_PWR_CON,
		  spm_read(SPM_CA15_CPUTOP_PWR_CON) & ~PWR_ISO);
	spm_write(SPM_CA15_CPUTOP_PWR_CON,
		  spm_read(SPM_CA15_CPUTOP_PWR_CON) | PWR_RST_B);

out:
	raw_spin_unlock_irqrestore(&mtcmos_lock, flags);
	if (ret)
		return ret;

	ret = mtk_infra_prot(TOP_AXI_PROT_EN_CA15_ADB, false);
	if (ret)
		return ret;

	mtk_ca15_acinactm(false);
	return 0;
}

static int ca15_cpusys_power_off(bool check_wfi)
{
	unsigned long flags;
	int ret;

	mtk_ca15_acinactm(true);

	if (check_wfi) {
		ret = spm_wait_mask(SPM_SLEEP_TIMER_STA,
				    CA15_CPUTOP_STANDBYWFI,
				    CA15_CPUTOP_STANDBYWFI);
		if (ret)
			return ret;
	}

	ret = mtk_infra_prot(TOP_AXI_PROT_EN_CA15_ADB, true);
	if (ret)
		return ret;

	raw_spin_lock_irqsave(&mtcmos_lock, flags);

	spm_write(SPM_CA15_CPUTOP_PWR_CON,
		  spm_read(SPM_CA15_CPUTOP_PWR_CON) | SRAM_CKISO);
	spm_write(SPM_CA15_CPUTOP_PWR_CON,
		  spm_read(SPM_CA15_CPUTOP_PWR_CON) & ~SRAM_ISOINT_B);
	spm_write(SPM_CA15_L2_PWR_CON,
		  spm_read(SPM_CA15_L2_PWR_CON) | CA15_L2_PDN);
	ret = spm_wait_mask(SPM_CA15_L2_PWR_CON, CA15_L2_PDN_ACK,
			    CA15_L2_PDN_ACK);
	if (ret)
		goto out;

	spm_write(SPM_CA15_CPUTOP_PWR_CON,
		  spm_read(SPM_CA15_CPUTOP_PWR_CON) & ~PWR_RST_B);
	spm_write(SPM_CA15_CPUTOP_PWR_CON,
		  spm_read(SPM_CA15_CPUTOP_PWR_CON) | PWR_CLK_DIS);
	spm_write(SPM_CA15_CPUTOP_PWR_CON,
		  spm_read(SPM_CA15_CPUTOP_PWR_CON) | PWR_ISO);
	spm_write(SPM_CA15_CPUTOP_PWR_CON,
		  spm_read(SPM_CA15_CPUTOP_PWR_CON) & ~PWR_ON);
	spm_write(SPM_CA15_CPUTOP_PWR_CON,
		  spm_read(SPM_CA15_CPUTOP_PWR_CON) & ~PWR_ON_2ND);
	ret = spm_wait_mask(SPM_PWR_STATUS, CA15_CPUTOP, 0);
	if (!ret)
		ret = spm_wait_mask(SPM_PWR_STATUS_2ND, CA15_CPUTOP, 0);

out:
	raw_spin_unlock_irqrestore(&mtcmos_lock, flags);
	if (ret)
		return ret;

	if (!(spm_read(SPM_SLEEP_DUAL_VCORE_PWR_CON) & VCA15_PWR_ISO))
		spm_write(SPM_SLEEP_DUAL_VCORE_PWR_CON,
			  spm_read(SPM_SLEEP_DUAL_VCORE_PWR_CON) |
			  VCA15_PWR_ISO);
	return 0;
}

static int ca15_power_on(int core)
{
	u32 bit = ca15_status_bit[core];
	u32 pwr = ca15_pwr_con[core];
	unsigned long flags;
	int ret = 0;

	if (!(spm_read(SPM_PWR_STATUS) & CA15_CPUTOP) &&
	    !(spm_read(SPM_PWR_STATUS_2ND) & CA15_CPUTOP)) {
		ret = ca15_cpusys_power_on();
		if (ret)
			return ret;
	}

	raw_spin_lock_irqsave(&mtcmos_lock, flags);

	spm_write(pwr, spm_read(pwr) | PWR_ON);
	ret = spm_wait_mask(SPM_PWR_STATUS, bit, bit);
	if (ret)
		goto out;

	spm_write(pwr, spm_read(pwr) | PWR_ON_2ND);
	ret = spm_wait_mask(SPM_PWR_STATUS_2ND, bit, bit);
	if (ret)
		goto out;

	spm_write(SPM_CA15_L1_PWR_CON,
		  spm_read(SPM_CA15_L1_PWR_CON) & ~ca15_l1_pdn_bit[core]);
	ret = spm_wait_mask(SPM_CA15_L1_PWR_CON, ca15_l1_ack_bit[core], 0);
	if (ret)
		goto out;

	spm_write(pwr, spm_read(pwr) & ~SRAM_CKISO);
	spm_write(pwr, spm_read(pwr) & ~PWR_ISO);
	spm_write(pwr, spm_read(pwr) | PWR_RST_B);

out:
	raw_spin_unlock_irqrestore(&mtcmos_lock, flags);
	return ret;
}

static int ca15_power_off(int core, bool check_wfi)
{
	u32 bit = ca15_status_bit[core];
	u32 pwr = ca15_pwr_con[core];
	unsigned long flags;
	u32 ca15_all = CA15_CPU0 | CA15_CPU1 | CA15_CPU2 | CA15_CPU3;
	int ret = 0;

	if (check_wfi) {
		ret = spm_wait_mask(SPM_SLEEP_TIMER_STA, ca15_wfi_bit[core],
				    ca15_wfi_bit[core]);
		if (ret)
			return ret;
	}

	raw_spin_lock_irqsave(&mtcmos_lock, flags);

	spm_write(pwr, spm_read(pwr) | SRAM_CKISO);
	spm_write(SPM_CA15_L1_PWR_CON,
		  spm_read(SPM_CA15_L1_PWR_CON) | ca15_l1_pdn_bit[core]);
	ret = spm_wait_mask(SPM_CA15_L1_PWR_CON, ca15_l1_ack_bit[core],
			    ca15_l1_ack_bit[core]);
	if (ret)
		goto out;

	spm_write(pwr, spm_read(pwr) | PWR_ISO);
	spm_write(pwr, spm_read(pwr) & ~PWR_ON);
	spm_write(pwr, spm_read(pwr) & ~PWR_ON_2ND);
	ret = spm_wait_core_status(bit, false);
	if (ret)
		goto out;

	spm_write(pwr, spm_read(pwr) & ~PWR_RST_B);

out:
	raw_spin_unlock_irqrestore(&mtcmos_lock, flags);
	if (ret)
		return ret;

	if (!((spm_read(SPM_PWR_STATUS) | spm_read(SPM_PWR_STATUS_2ND)) &
	      ca15_all))
		return ca15_cpusys_power_off(check_wfi);
	return 0;
}

static int mtk_cpu_to_id(unsigned int cpu)
{
	unsigned long mpidr = cpu_logical_map(cpu);
	unsigned int aff0 = MPIDR_AFFINITY_LEVEL(mpidr, 0);
	unsigned int aff1 = MPIDR_AFFINITY_LEVEL(mpidr, 1);

	return aff0 + (aff1 << 2);
}

static int mtk_mtcmos_power_on(unsigned int cpu)
{
	int id = mtk_cpu_to_id(cpu);

	if (id < 0 || id >= 6) {
		pr_err("CPU%u: unsupported MTCMOS id %d\n", cpu, id);
		return -EINVAL;
	}
	if (id < 4)
		return ca7_power_on(id);
	return ca15_power_on(id - 4);
}

static int mtk_mtcmos_power_off(unsigned int cpu, bool check_wfi)
{
	int id = mtk_cpu_to_id(cpu);

	if (id < 0 || id >= 6) {
		pr_err("CPU%u: unsupported MTCMOS id %d\n", cpu, id);
		return -EINVAL;
	}
	if (id < 4)
		return ca7_power_off(id, check_wfi);
	return ca15_power_off(id - 4, check_wfi);
}

static int __init mtk_mtcmos_init(void)
{
	struct device_node *np;

	if (mtcmos_ready)
		return 0;

	np = of_find_compatible_node(NULL, NULL, "mediatek,mt8173-scpsys");
	if (!np)
		return -ENODEV;
	spm_base = of_iomap(np, 0);
	of_node_put(np);
	if (!spm_base)
		return -ENOMEM;

	np = of_find_compatible_node(NULL, NULL, "mediatek,mt8173-infracfg");
	if (!np)
		return -ENODEV;
	infracfg_base = of_iomap(np, 0);
	of_node_put(np);
	if (!infracfg_base)
		return -ENOMEM;

	np = of_find_compatible_node(NULL, NULL, "mediatek,mt8173-mcucfg");
	if (!np)
		return -ENODEV;
	mcucfg_base = of_iomap(np, 0);
	of_node_put(np);
	if (!mcucfg_base)
		return -ENOMEM;

	raw_spin_lock_init(&mtcmos_lock);
	spm_write(SPM_POWERON_CONFIG_SET,
		  (SPM_PROJECT_CODE << 16) | BIT(0));
	mtcmos_ready = true;
	pr_info("SPM CPU MTCMOS control ready\n");
	return 0;
}

static int __init mtk_cpu_psci_init(unsigned int cpu)
{
	return 0;
}

static int __init mtk_cpu_psci_prepare(unsigned int cpu)
{
	int ret = mtk_mtcmos_init();

	if (ret) {
		pr_err("MTCMOS init failed: %d\n", ret);
		return ret;
	}
	return cpu_psci_ops.cpu_prepare(cpu);
}

static int mtk_cpu_psci_boot(unsigned int cpu)
{
	int ret;

	ret = cpu_psci_ops.cpu_boot(cpu);
	if (ret)
		return ret;

	ret = mtk_mtcmos_power_on(cpu);
	if (ret)
		pr_err("CPU%u: failed to power on (%d)\n", cpu, ret);
	return ret;
}

#ifdef CONFIG_HOTPLUG_CPU
static bool mtk_cpu_psci_can_disable(unsigned int cpu)
{
	if (!cpu_psci_ops.cpu_can_disable)
		return true;
	return cpu_psci_ops.cpu_can_disable(cpu);
}

static int mtk_cpu_psci_disable(unsigned int cpu)
{
	if (!cpu_psci_ops.cpu_disable)
		return -EOPNOTSUPP;
	return cpu_psci_ops.cpu_disable(cpu);
}

static void mtk_cpu_psci_die(unsigned int cpu)
{
	cpu_psci_ops.cpu_die(cpu);
}

static int mtk_cpu_psci_kill(unsigned int cpu)
{
	int ret;

	if (cpu_psci_ops.cpu_kill) {
		ret = cpu_psci_ops.cpu_kill(cpu);
		if (ret)
			return ret;
	}
	ret = mtk_mtcmos_power_off(cpu, true);
	if (ret)
		pr_err("CPU%u: failed to power off (%d)\n", cpu, ret);
	return ret;
}
#endif

const struct cpu_operations mtk_cpu_psci_ops = {
	.name		= "mt-psci",
	.cpu_init	= mtk_cpu_psci_init,
	.cpu_prepare	= mtk_cpu_psci_prepare,
	.cpu_boot	= mtk_cpu_psci_boot,
#ifdef CONFIG_HOTPLUG_CPU
	.cpu_can_disable = mtk_cpu_psci_can_disable,
	.cpu_disable	= mtk_cpu_psci_disable,
	.cpu_die	= mtk_cpu_psci_die,
	.cpu_kill	= mtk_cpu_psci_kill,
#endif
};

#endif /* CONFIG_ARM64 */
