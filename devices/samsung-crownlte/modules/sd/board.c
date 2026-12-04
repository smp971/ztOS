// SPDX-License-Identifier: GPL-2.0-only
/* Crown legacy PIO SD host with reversible board setup and read-only mode.
 * Board references: stock SM-N960F DT and Lineage universal9810
 * 5a2dd7d6 cal-if/exynos9810/cmucal-sfr.c and s2mps18 regulator tables. */
#include <linux/delay.h>
#include <linux/io.h>
#include <linux/ioport.h>
#include <linux/iopoll.h>
#include <linux/module.h>
#include <linux/of.h>

extern bool s9p_acpm_is_ready(void);
extern int s9p_acpm_pmic_read(u8 reg, u8 *value);
extern int s9p_acpm_pmic_write(u8 reg, u8 value);

#define CMU_FSYS1 0x11400000
#define CONTROLLER 0x11500000
#define LDO31 0x68
#define LDO2 0x4a
#define VMMC_2P8_ON 0xe8 /* 1.8 V + 40 * 25 mV; stock VMMC is 2.8 V */
#define USER 0x120
#define ACLK 0x2030
#define SDCLK 0x2034
#define QCH 0x3028
#define GATE_OWN (BIT(20) | BIT(21) | BIT(28))
#define QCH_OWN (BIT(0) | BIT(2))

static bool probe_controller;
static bool use_top_osc;


static void __iomem *cmu, *controller, *top;
static bool top_saved;
static u32 old_top_mux, old_top_div, old_top_gate;
static bool rail_saved, clocks_saved, region_owned;
static u8 old_rail;
static u8 old_io_rail;
static bool io_rail_saved;
static u32 old_user, old_aclk, old_sdclk, old_qch;
static u32 verid, hcon, clksel64;

static void update(u32 offset, u32 mask, u32 value)
{
	writel((readl(cmu + offset) & ~mask) | (value & mask), cmu + offset);
}
static void top_update(u32 offset, u32 mask, u32 value)
{
	writel((readl(top + offset) & ~mask) | (value & mask), top + offset);
}

static void cleanup(void)
{
	if (controller) { iounmap(controller); controller = NULL; }
	if (clocks_saved) {
		update(QCH, QCH_OWN, old_qch);
		update(SDCLK, GATE_OWN, old_sdclk);
		update(ACLK, GATE_OWN, old_aclk);
		update(USER, BIT(4), old_user);
		clocks_saved = false;
	}
	if (top_saved) {
		top_update(0x106c, 7, old_top_mux);
		top_update(0x1864, 0x1ff, old_top_div);
		top_update(0x2070, GATE_OWN, old_top_gate);
		top_saved = false;
	}
	if (top) { iounmap(top); top = NULL; }
	if (io_rail_saved) {
		int ret = s9p_acpm_pmic_write(LDO2, old_io_rail);
		if (ret) pr_err("crown-sd: failed to restore VQMMC: %d\n", ret);
		io_rail_saved = false;
	}
	if (rail_saved) {
		int ret = s9p_acpm_pmic_write(LDO31, old_rail);
		if (ret) pr_err("crown-sd: failed to restore VMMC: %d\n", ret);
		rail_saved = false;
	}
	if (cmu) { iounmap(cmu); cmu = NULL; }
	if (region_owned) { release_mem_region(CONTROLLER, 0x2000); region_owned = false; }
}

static int __init crown_sd_probe_init(void)
{
	u32 value;
	u8 rail;
	int ret;
	if (!of_machine_is_compatible("samsung,crownlte")) return -ENODEV;
	if (!s9p_acpm_is_ready()) return -EPROBE_DEFER;
	cmu = ioremap(CMU_FSYS1, 0x4000);
	if (!cmu) return -ENOMEM;
	old_user = readl(cmu + USER); old_aclk = readl(cmu + ACLK);
	old_sdclk = readl(cmu + SDCLK); old_qch = readl(cmu + QCH);
	ret = s9p_acpm_pmic_read(LDO31, &old_rail);
	if (ret) goto fail;
	ret = s9p_acpm_pmic_read(LDO2, &old_io_rail);
	if (ret) goto fail;
	pr_info("crown-sd: before user=%08x aclk=%08x sdclk=%08x qch=%08x vmmc=%02x\n",
		old_user, old_aclk, old_sdclk, old_qch, old_rail);
	pr_info("crown-sd: VQMMC snapshot=%02x\n", old_io_rail);
	if (!probe_controller) return 0;
	if (!request_mem_region(CONTROLLER, 0x2000, "crown-sd-probe")) { ret = -EBUSY; goto fail; }
	region_owned = true;
	rail_saved = true;
	ret = s9p_acpm_pmic_write(LDO31, VMMC_2P8_ON);
	if (ret) goto fail;
	ret = s9p_acpm_pmic_read(LDO31, &rail);
	if (ret || rail != VMMC_2P8_ON) { ret = ret ?: -EIO; goto fail; }
	io_rail_saved = true;
	ret = s9p_acpm_pmic_write(LDO2, VMMC_2P8_ON);
	if (ret) goto fail;
	ret = s9p_acpm_pmic_read(LDO2, &rail);
	if (ret || rail != VMMC_2P8_ON) { ret = ret ?: -EIO; goto fail; }
	clocks_saved = true;
	/* Two documented oscillator routes; neither reprograms a PLL. */
	if (use_top_osc) {
		top = ioremap(0x1a240000, 0x3000);
		if (!top) { ret = -ENOMEM; goto fail; }
		old_top_mux=readl(top+0x106c);old_top_div=readl(top+0x1864);old_top_gate=readl(top+0x2070);top_saved=true;
		top_update(0x106c,7,0);
		top_update(0x1864,0x1ff,0);
		top_update(0x2070,GATE_OWN,BIT(20)|BIT(21));
		ret=readl_poll_timeout(top+0x106c,value,!(value&BIT(16)),10,50000);
		if(ret)goto fail;
		ret=readl_poll_timeout(top+0x1864,value,!(value&BIT(16)),10,50000);
		if(ret)goto fail;
		update(USER,BIT(4),BIT(4));
	} else update(USER, BIT(4), 0);
	ret = readl_poll_timeout(cmu + USER, value, !(value & BIT(7)), 10, 50000);
	if (ret) goto fail;
	/* Manual enable on only the MMC gates; stop only MMC's Q-channel. */
	update(QCH, QCH_OWN, BIT(2));
	update(ACLK, GATE_OWN, BIT(20) | BIT(21));
	update(SDCLK, GATE_OWN, BIT(20) | BIT(21));
	msleep(10);
	if (!(readl(cmu + ACLK) & BIT(21))) { ret = -EIO; goto fail; }
	controller = ioremap(CONTROLLER, 0x2000);
	if (!controller) { ret = -ENOMEM; goto fail; }
	verid = readl(controller + 0x6c); hcon = readl(controller + 0x70);
	clksel64 = readl(controller + 0xa8);
	pr_info("crown-sd: controller verid=%08x hcon=%08x clksel64=%08x; board ready\n",
		verid, hcon, clksel64);
	if (!verid || verid == ~0U) { ret = -ENODEV; goto fail; }
	return 0;
fail:
	cleanup();
	return ret;
}


#include <linux/gpio/consumer.h>
#include <linux/gpio/machine.h>
#include <linux/irq.h>
#include <linux/irqdomain.h>
#include <linux/platform_device.h>
#include <linux/property.h>
#include <linux/mmc/host.h>
#include <linux/mmc/mmc.h>
#include "dw_mmc.h"
#include "dw_mmc-pltfm.h"

static int sd_pltfm_register(struct platform_device *pdev,const struct dw_mci_drv_data *data)
{
 struct dw_mci *host=dw_mci_alloc_host(&pdev->dev);
 struct resource *resource;
 if(IS_ERR(host))return PTR_ERR(host);
 host->irq=platform_get_irq(pdev,0);if(host->irq<0)return host->irq;
 host->drv_data=data;host->irq_flags=0;
 host->regs=devm_platform_get_and_ioremap_resource(pdev,0,&resource);
 if(IS_ERR(host->regs))return PTR_ERR(host->regs);
 host->phy_regs=resource->start;platform_set_drvdata(pdev,host);
 return dw_mci_probe(host);
}
static void sd_pltfm_remove(struct platform_device *pdev)
{
 dw_mci_remove(platform_get_drvdata(pdev));
}

static struct platform_device *sd_device;
static void __iomem *pins;
static u32 pin_con, pin_pud, pin_drv;
static bool pins_saved, driver_registered, lookups_registered;
static struct gpio_desc *signals[6];
static unsigned int sd_irq;
static struct mmc_host_ops sd_ops;
static u32 old_force_stop;
static u32 old_dqs;
static bool force_stop_saved;
static bool read_only = true;
module_param(read_only, bool, 0400);
MODULE_PARM_DESC(read_only, "Enforce read-only card access during initial validation");

static struct gpiod_lookup_table sd_gpio_table = {
 .dev_id = "crown-sd-host",
 .table = {
  GPIO_LOOKUP_IDX("gpf1",0,"bus",0,GPIO_ACTIVE_HIGH),
  GPIO_LOOKUP_IDX("gpf1",1,"bus",1,GPIO_ACTIVE_HIGH),
  GPIO_LOOKUP_IDX("gpf1",2,"bus",2,GPIO_ACTIVE_HIGH),
  GPIO_LOOKUP_IDX("gpf1",3,"bus",3,GPIO_ACTIVE_HIGH),
  GPIO_LOOKUP_IDX("gpf1",4,"bus",4,GPIO_ACTIVE_HIGH),
  GPIO_LOOKUP_IDX("gpf1",5,"bus",5,GPIO_ACTIVE_HIGH),
  GPIO_LOOKUP("gpa1",5,"cd",GPIO_ACTIVE_LOW),
  { }
 }
};
static const struct property_entry sd_properties[] = {
 PROPERTY_ENTRY_U32("clock-frequency",26000000),
 PROPERTY_ENTRY_U32("max-frequency",6500000),
 PROPERTY_ENTRY_U32("bus-width",4),
 PROPERTY_ENTRY_U32("fifo-depth",64),
 PROPERTY_ENTRY_U32("card-detect-delay",200),
 PROPERTY_ENTRY_U32("post-power-on-delay-ms",200),
 PROPERTY_ENTRY_BOOL("crown,force-pio"),
 { }
};

void crown_sd_restore_config(struct dw_mci *host);
void crown_sd_restore_config(struct dw_mci *host)
{
 writel(readl(host->regs+0xb0)&~BIT(4),host->regs+0xb0);
 u32 old=readl(host->regs+0xa8);
 /* Samsung 9810 uses divider[26:24], drive[18:16], sample[2:0]. */
 u32 mask=(7<<24)|(7<<16)|7;
 writel((old&~mask)|(3<<24)|(2<<16),host->regs+0xa8);
 /* Stock legacy configuration enables AXI non-blocking writes, no strobe. */
 writel((readl(host->regs+0x180)|BIT(7))&~BIT(0),host->regs+0x180);
 /* Exact stock non-SMU-device entry initialization, including the LUN mask.
  * Linux block protection and get_ro enforce bring-up read-only mode. */
 writel(0,host->regs+0x1200);writel(0xffffffff,host->regs+0x1204);
 writel(0xff,host->regs+0x1208);writel(0xf1,host->regs+0x120c);
}
static int sd_hw_init(struct dw_mci *host)
{
 old_force_stop=readl(host->regs+0xb0);old_dqs=readl(host->regs+0x180);force_stop_saved=true;
 host->bus_hz /= 4;
 host->mmc->ocr_avail = MMC_VDD_27_28 | MMC_VDD_28_29;
 crown_sd_restore_config(host);
 dev_info(host->dev,"Crown protector control=%08x lun=%08x\n",readl(host->regs+0x120c),readl(host->regs+0x1208));
 return 0;
}
static void sd_set_ios(struct dw_mci *host,struct mmc_ios *ios)
{
 crown_sd_restore_config(host);
}
bool crown_sd_is_read_only(void);
bool crown_sd_is_read_only(void) { return read_only; }
static int sd_read_only(struct mmc_host *host) { return read_only; }
static void crown_sd_set_data_timeout(struct dw_mci *host,
					   unsigned int timeout_ns)
{
	u32 clk_div, tmout;
	u64 tmp;
	unsigned int tmp2;

	clk_div = (mci_readl(host, CLKDIV) & 0xFF) * 2;
	if (clk_div == 0)
		clk_div = 1;

	tmp = DIV_ROUND_UP_ULL((u64)timeout_ns * host->bus_hz, NSEC_PER_SEC);
	tmp = DIV_ROUND_UP_ULL(tmp, clk_div);

	/* TMOUT[7:0] (RESPONSE_TIMEOUT) */
	tmout = 0xFF; /* Set maximum */

	/*
	 * Extended HW timer (max = 0x6FFFFF2):
	 * ((TMOUT[10:8] - 1) * 0xFFFFFF + TMOUT[31:11] * 8)
	 */
	if (!tmp || tmp > 0x6FFFFF2)
		tmout |= (0xFFFFFF << 8);
	else {
		/* TMOUT[10:8] */
		tmp2 = (((unsigned int)tmp / 0xFFFFFF) + 1) & 0x7;
		tmout |= tmp2 << 8;

		/* TMOUT[31:11] */
		tmp = tmp - ((tmp2 - 1) * 0xFFFFFF);
		tmout |= (tmp & 0xFFFFF8) << 8;
	}

	mci_writel(host, TMOUT, tmout);
	dev_dbg(host->dev, "timeout_ns: %u => TMOUT[31:8]: %#08x",
		timeout_ns, tmout >> 8);
}

static u32 crown_sd_get_drto_clks(struct dw_mci *host)
{
	u32 drto_clks;

	drto_clks = mci_readl(host, TMOUT) >> 8;

	return (((drto_clks & 0x7) - 1) * 0xFFFFFF) + ((drto_clks & 0xFFFFF8));
}


static const struct dw_mci_drv_data sd_data = {
 .common_caps=0,
 .init=sd_hw_init,
 .set_ios=sd_set_ios,
 .set_data_timeout=crown_sd_set_data_timeout,
 .get_drto_clks=crown_sd_get_drto_clks,
};
static int sd_probe(struct platform_device *pdev)
{
 int ret=sd_pltfm_register(pdev,&sd_data);
 if (!ret && read_only) {
  struct dw_mci *host=platform_get_drvdata(pdev);
  sd_ops=*host->mmc->ops;sd_ops.get_ro=sd_read_only;host->mmc->ops=&sd_ops;
 }
 return ret;
}
static struct platform_driver sd_driver = {
 .probe=sd_probe,
 .remove=sd_pltfm_remove,
 .driver={.name="crown-sd-host",.owner=THIS_MODULE,.probe_type=PROBE_FORCE_SYNCHRONOUS},
};

static void sd_cleanup(void)
{
 int i;
 if (driver_registered) { platform_driver_unregister(&sd_driver);driver_registered=false; }
 for(i=0;i<6;i++)if(signals[i]){gpiod_put(signals[i]);signals[i]=NULL;}
 if (sd_device) { platform_device_unregister(sd_device);sd_device=NULL; }
 if (pins_saved) {
  writel((readl(pins)&~0xffffff)|(pin_con&0xffffff),pins);
  writel((readl(pins+8)&~0xffffff)|(pin_pud&0xffffff),pins+8);
  writel((readl(pins+12)&~0xffffff)|(pin_drv&0xffffff),pins+12);
  pins_saved=false;
 }
 if (pins) { iounmap(pins);pins=NULL; }
 if (lookups_registered) { gpiod_remove_lookup_table(&sd_gpio_table);lookups_registered=false; }
 if (sd_irq) { irq_dispose_mapping(sd_irq);sd_irq=0; }
 if (force_stop_saved) {
  void __iomem *s=ioremap(CONTROLLER,0x2000);
  if(s){writel((readl(s+0xb0)&~BIT(4))|(old_force_stop&BIT(4)),s+0xb0);writel((readl(s+0x180)&~(BIT(0)|BIT(7)))|(old_dqs&(BIT(0)|BIT(7))),s+0x180);iounmap(s);}
  force_stop_saved=false;
 }
 cleanup();
}
static int __init sd_init(void)
{
 struct device_node *gic;
 struct irq_fwspec spec={.param_count=3,.param={0,249,IRQ_TYPE_LEVEL_HIGH}};
 struct resource resources[]={
  DEFINE_RES_MEM(0x11500000,0x2000),
  DEFINE_RES_IRQ(0),
 };
 int ret,i;
 probe_controller=true;use_top_osc=false;
 ret=crown_sd_probe_init();if(ret)return ret;
 iounmap(controller);controller=NULL;
 release_mem_region(CONTROLLER,0x2000);region_owned=false;
 gic=of_find_compatible_node(NULL,NULL,"arm,gic-400");
 if(!gic){ret=-ENODEV;goto fail;}
 spec.fwnode=of_fwnode_handle(gic);sd_irq=irq_create_fwspec_mapping(&spec);of_node_put(gic);
 if(!sd_irq){ret=-EINVAL;goto fail;}
 resources[1].start=resources[1].end=sd_irq;
 pins=ioremap(0x11430000,0x20);if(!pins){ret=-ENOMEM;goto fail;}
 pin_con=readl(pins);pin_pud=readl(pins+8);pin_drv=readl(pins+12);pins_saved=true;
 gpiod_add_lookup_table(&sd_gpio_table);lookups_registered=true;
 sd_device=platform_device_alloc("crown-sd-host",PLATFORM_DEVID_NONE);
 if(!sd_device){ret=-ENOMEM;goto fail;}
 ret=platform_device_add_resources(sd_device,resources,ARRAY_SIZE(resources));if(ret)goto put;
 ret=device_create_managed_software_node(&sd_device->dev,sd_properties,NULL);if(ret)goto put;
 ret=platform_device_add(sd_device);if(ret)goto put;
 for(i=0;i<6;i++) {
  signals[i]=gpiod_get_index(&sd_device->dev,"bus",i,GPIOD_ASIS);
  if(IS_ERR(signals[i])){ret=PTR_ERR(signals[i]);signals[i]=NULL;goto fail;}
 }
 writel((readl(pins)&~0xffffff)|0x222222,pins);
 writel(readl(pins+8)&~0xffffff,pins+8);
 writel((readl(pins+12)&~0xffffff)|0x333334,pins+12);
 ret=platform_driver_register(&sd_driver);if(ret)goto fail;driver_registered=true;
 if(!sd_device->dev.driver){ret=-ENODEV;goto fail;}
 pr_info("crown-sd: host registered, 6.5 MHz maximum, read_only=%d\n",read_only);
 return 0;
put:
 platform_device_put(sd_device);sd_device=NULL;
fail:
 sd_cleanup();return ret;
}
static void __exit sd_exit(void) { sd_cleanup(); }
module_init(sd_init);module_exit(sd_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Experimental Crown legacy-speed SD host with stock timing and a read-only bring-up mode");

/* Extended timer encoding: Linux v7.1 dw_mmc-exynos.c,
 * Copyright (C) 2012 Samsung Electronics Co., Ltd., GPL-2.0-or-later. */
