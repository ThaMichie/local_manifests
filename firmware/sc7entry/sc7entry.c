// SPDX-License-Identifier: GPL-2.0-only
/*
 * Tegra210 SC7 (deep sleep) entry sequence, run on the BPMP (the SoC's ARM7
 * co-processor) from IRAM.
 *
 * On Tegra210 the CPU cannot put the SoC into SC7 by itself: PSCI
 * SYSTEM_SUSPEND only has the flow controller switch off the CPU rail. Code on
 * the BPMP then has to put the DRAM into self-refresh, put the memory pads into
 * deep power-down and set PMC_DPD_ENABLE, which makes the PMC drop the core
 * power request. Stock firmware did this in NVIDIA's closed bpmp.bin (later
 * sc7entry-firmware); this is an open replacement.
 *
 * The sequence follows Atmosphère's sc7fw (exosphere/sc7fw at 0.10.0),
 *   Copyright (c) 2018-2019 Atmosphère-NX, GPL version 2,
 * and the PWR I2C set-up follows coreboot's src/soc/nvidia/tegra210/lp0
 * (GPL-2.0-only), which undoes the same steps on resume.
 *
 * Differences from sc7fw: every wait has a timeout, a failure resets the SoC
 * instead of hanging, the progress is recorded for the next boot, the CPU
 * regulator is only switched off when PMC_SCRATCH201 says it is a MAX77621,
 * and the warm-boot flag is set here, right before the point of no return.
 */
#include <stdint.h>

#define rd(a)		(*(volatile uint32_t *)(a))
#define wr(a, v)	(*(volatile uint32_t *)(a) = (v))

/* BPMP cache controller */
#define AVP_CACHE_CONFIG	0x50040000

/* interrupt controllers: BPMP interrupt enable clear, one per controller */
#define ICTLR_BASE		0x60004000
#define ICTLR_VIRQ_CPU		0x00	/* pending and enabled for the CPU */
#define ICTLR_VFIQ_CPU		0x08
#define ICTLR_COP_IER_CLR	0x38
#define ICTLR_COUNT		6

#define TIMERUS_CNTR_1US	0x60005010

/* flow controller */
#define FLOW_HALT_CPU0_EVENTS	0x60007000
#define FLOW_HALT_COP_EVENTS	0x60007004
#define  FLOW_MODE_STOP		(2u << 29)	/* stop until an event */
#define  FLOW_EVENT_SCLK	(1u << 27)	/* the system clock: always there */

/* clock and reset controller */
#define CAR_BASE		0x60006000
#define CAR_CLK_SOURCE_I2C5	(CAR_BASE + 0x128)
#define  I2C5_SRC_PLLP_DIV	4		/* PLLP_OUT0, divisor as coreboot */
#define CAR_RST_DEV_H_SET	(CAR_BASE + 0x308)
#define CAR_RST_DEV_H_CLR	(CAR_BASE + 0x30c)
#define CAR_CLK_ENB_H_SET	(CAR_BASE + 0x328)
#define CAR_CLK_ENB_H_CLR	(CAR_BASE + 0x32c)
#define  CAR_H_I2C5		(1u << 15)

/* I2C5, the PWR I2C bus */
#define I2C5_BASE		0x7000d000
#define I2C_CNFG		(I2C5_BASE + 0x00)
#define  I2C_CNFG_DEBOUNCE_4T	(2u << 12)
#define  I2C_CNFG_NEW_FSM	(1u << 11)
#define  I2C_CNFG_SEND		(1u << 9)
#define  I2C_CNFG_2_BYTES	(1u << 1)
#define I2C_CMD_ADDR0		(I2C5_BASE + 0x04)
#define I2C_CMD_DATA1		(I2C5_BASE + 0x0c)
#define I2C_STATUS		(I2C5_BASE + 0x1c)
#define  I2C_STATUS_BUSY	(1u << 8)
#define  I2C_STATUS_CMD1_MASK	0xfu
#define I2C_CONFIG_LOAD		(I2C5_BASE + 0x8c)
#define  I2C_MSTR_CONFIG_LOAD	(1u << 0)

/* MAX77621 CPU regulator: VOUT register 0, bit 7 enables the output */
#define MAX77621_ADDR		(0x1b << 1)
#define MAX77621_VOUT_OFF	(0x00 | 0x00 << 8)	/* register | value << 8 */
#define MAX77621_VOUT_ON	(0x00 | (0x80 | 0x27) << 8)	/* 0.85 V, as coreboot */

/* PMC */
#define PMC_BASE		0x7000e400
#define PMC_CNTRL		(PMC_BASE + 0x000)
#define  PMC_CNTRL_MAIN_RST	(1u << 4)
#define PMC_DPD_SAMPLE		(PMC_BASE + 0x020)
#define PMC_DPD_ENABLE		(PMC_BASE + 0x024)
#define  PMC_DPD_ENABLE_ON	(1u << 0)
#define PMC_CLAMP_STATUS	(PMC_BASE + 0x02c)
#define PMC_PWRGATE_TOGGLE	(PMC_BASE + 0x030)
#define  PMC_PWRGATE_TOGGLE_START (1u << 8)
#define PMC_REMOVE_CLAMPING_CMD	(PMC_BASE + 0x034)
#define PMC_PWRGATE_STATUS	(PMC_BASE + 0x038)
#define  PMC_CRAIL		(1u << 0)
#define  PMC_PARTITION_AUD	27		/* the audio (APE) partition */
#define PMC_SCRATCH0		(PMC_BASE + 0x050)
#define  PMC_SCRATCH0_WARM_BOOT	(1u << 0)	/* the boot ROM takes the warm-boot path */
#define PMC_SCRATCH12		(PMC_BASE + 0x080)
#define PMC_SCRATCH13		(PMC_BASE + 0x084)
#define PMC_SCRATCH18		(PMC_BASE + 0x098)
#define PMC_WEAK_BIAS		(PMC_BASE + 0x2c8)
#define PMC_IO_DPD3_REQ		(PMC_BASE + 0x45c)
#define PMC_IO_DPD3_STATUS	(PMC_BASE + 0x460)
#define PMC_IO_DPD4_REQ		(PMC_BASE + 0x464)
#define PMC_IO_DPD4_STATUS	(PMC_BASE + 0x468)
#define  PMC_IO_DPD_ON		0x8fffffffu	/* request code "on", all pads */
#define  PMC_IO_DPD3_DONE	0x0fffffffu
#define  PMC_IO_DPD4_DONE	0x0fff1fffu
#define PMC_SET_SW_CLAMP	(PMC_BASE + 0x47c)
#define PMC_DDR_CNTRL		(PMC_BASE + 0x4e4)
#define PMC_SCRATCH201		(PMC_BASE + 0x844)
#define  PMC_SCRATCH201_MAX77621 (1u << 1)	/* CPU rail from a MAX77621 */

/* EMC: the broadcast registers, and the per-channel copies EMC0 and EMC1 */
#define EMC_BASE		0x7001b000
#define EMC0_BASE		0x7001e000
#define EMC1_BASE		0x7001f000
#define EMC_CFG			0x00c
#define EMC_ADR_CFG		0x010
#define  EMC_ADR_CFG_2_DEVICES	(1u << 0)
#define EMC_TIMING_CONTROL	0x028
#define EMC_SELF_REF		0x0e0
#define EMC_MRW			0x0e8
#define  EMC_MRW_MR17_0_DEV0	0x88110000u	/* MR17 = 0 (ODT off), device 0 */
#define  EMC_MRW_MR17_0_DEV1	0x48110000u	/* the same for device 1 */
#define EMC_FBIO_CFG5		0x104
#define  EMC_DRAM_TYPE_MASK	3u
#define  EMC_DRAM_TYPE_LPDDR4	1u
#define EMC_MRW3		0x138
#define EMC_AUTO_CAL_CONFIG	0x2a4
#define  EMC_AUTO_CAL_STALL	0x600u		/* measure and update stall */
#define EMC_REQ_CTRL		0x2b0
#define  EMC_REQ_STALL_ALL	3u		/* stall all reads and writes */
#define EMC_STATUS		0x2b4
#define  EMC_STATUS_NO_TRANSACT	(1u << 2)
#define  EMC_STATUS_SELF_REF(v)	(((v) >> 8) & 3u)
#define  EMC_STATUS_UPDATE_STALL (1u << 23)
#define EMC_CFG_DIG_DLL		0x2bc
#define EMC_ZCAL_INTERVAL	0x2e0
#define EMC_PMC_SCRATCH3	0x448
#define EMC_FBIO_CFG7		0x584
#define  EMC_FBIO_CFG7_CH1	(1u << 2)

#define TIMEOUT_US		100000u

/*
 * Progress report. Stage numbers:
 *   1 started            5 DRAM entering self-refresh
 *   2 CPU rail is off    6 DRAM in self-refresh
 *   3 CPU rail clamped   7 memory pads in deep power-down
 *   4 CPU regulator off  8 PMC_DPD_ENABLE set: the SoC should be in SC7
 * With OPT_CPU_RAIL_ONLY, after stage 2 and 4:
 *   0x10 waiting for a wake interrupt   0x12 CPU regulator back on
 *   0x11 wake interrupt seen            0x13 CPU restarted, BPMP stops
 * Flags ORed in: FLAG_* below. A failure reports 0xe00 | the stage it was in.
 *
 * It goes to word 6 of the boot test's marker page, in RAM, so it survives a
 * restart; that stops at stage 5, when the DRAM goes into self-refresh. No PMC
 * scratch register is used for it: the boot ROM reads most of them on wake-up
 * (PMC_SCRATCH43, tried first, is its pointer to the saved security engine
 * context, and the warm boot failed).
 */
#define FLAG_I2C_FAILED		0x100u	/* the CPU regulator didn't acknowledge */
#define FLAG_DPD3_TIMEOUT	0x200u
#define FLAG_DPD4_TIMEOUT	0x400u
#define FLAG_AUD_TIMEOUT	0x800u	/* the audio partition didn't power up */
#define STAGE_FAILED		0xe00u

extern uint32_t sc7_marker_page;	/* start.S: set by the kernel, or 0 */
extern uint32_t sc7_options;	/* start.S: set by the kernel, normally 0 */

/* boot-test switches: leave a step of the sequence out */
#define OPT_NO_FSP		(1u << 0)	/* don't record the DRAM's FSP for the boot ROM */
#define OPT_NO_REGULATOR_OFF	(1u << 1)	/* leave the CPU regulator on */
#define OPT_NO_PAD_DPD		(1u << 2)	/* no DDR_CNTRL, WEAK_BIAS, IO_DPD3/4 */
#define OPT_NO_MR17		(1u << 3)	/* no MR17 write after self-refresh entry */
/*
 * Not SC7: only the CPU rail goes off, and this code brings the CPU back on a
 * wake interrupt. For boards whose boot ROM won't run an unsigned warm-boot
 * image, such as the Pixel C.
 */
#define OPT_CPU_RAIL_ONLY	(1u << 4)
/* SC7 without the software clamp on the CPU rail (see sc7_entry_main()) */
#define OPT_NO_SW_CLAMP		(1u << 5)
/* SC7 without powering the audio partition on first (see audio_partition_on()) */
#define OPT_NO_AUD_ON		(1u << 6)
void spin(uint32_t count);

/* both in .data: the kernel copies the image afresh for every suspend */
static uint32_t dram_usable = 1;
static uint32_t flags = 0;
static uint32_t stage = 0;

static void report(uint32_t n)
{
	stage = n;
	if (dram_usable && sc7_marker_page)
		wr(sc7_marker_page + 6 * 4, flags | n);
}

static void udelay(uint32_t us)
{
	uint32_t start = rd(TIMERUS_CNTR_1US);

	while (rd(TIMERUS_CNTR_1US) - start <= us)
		;
}

/* waits until (reg & mask) == want; returns 0, or -1 after TIMEOUT_US */
static int wait_for(uint32_t reg, uint32_t mask, uint32_t want)
{
	uint32_t start = rd(TIMERUS_CNTR_1US);

	while ((rd(reg) & mask) != want)
		if (rd(TIMERUS_CNTR_1US) - start > TIMEOUT_US)
			return -1;
	return 0;
}

/* Something is wrong and there is no way back: reset the SoC. */
static void __attribute__((noreturn)) fail(void)
{
	uint32_t at = stage;

	report(STAGE_FAILED | at);
	/* a plain cold boot, not a wake-up from SC7 */
	wr(PMC_SCRATCH0, rd(PMC_SCRATCH0) & ~PMC_SCRATCH0_WARM_BOOT);
	wr(PMC_DPD_ENABLE, rd(PMC_DPD_ENABLE) & ~PMC_DPD_ENABLE_ON);
	wr(PMC_CNTRL, rd(PMC_CNTRL) | PMC_CNTRL_MAIN_RST);
	for (;;)
		;
}

static void need(int err)
{
	if (err)
		fail();
}

/* one register write on the PWR I2C bus, as coreboot's warm-boot code does it */
static void i2c_send(uint32_t addr, uint32_t data)
{
	wr(I2C_CMD_ADDR0, addr);
	wr(I2C_CMD_DATA1, data);
	wr(I2C_CNFG, I2C_CNFG_DEBOUNCE_4T | I2C_CNFG_NEW_FSM | I2C_CNFG_2_BYTES);
	wr(I2C_CONFIG_LOAD, I2C_MSTR_CONFIG_LOAD);
	if (wait_for(I2C_CONFIG_LOAD, I2C_MSTR_CONFIG_LOAD, 0))
		flags |= FLAG_I2C_FAILED;

	wr(I2C_CNFG, I2C_CNFG_DEBOUNCE_4T | I2C_CNFG_NEW_FSM | I2C_CNFG_SEND |
		     I2C_CNFG_2_BYTES);
	udelay(20);
	if (wait_for(I2C_STATUS, I2C_STATUS_BUSY, 0) ||
	    (rd(I2C_STATUS) & I2C_STATUS_CMD1_MASK))
		flags |= FLAG_I2C_FAILED;
}

/*
 * Switch the CPU regulator off. The warm-boot code switches it back on over
 * the same bus (PMC_SCRATCH201 tells it how). The kernel has suspended the I2C
 * controller, so set it up from reset first.
 */
static void cpu_regulator(uint32_t vout)
{
	if (!(rd(PMC_SCRATCH201) & PMC_SCRATCH201_MAX77621) ||
	    (sc7_options & OPT_NO_REGULATOR_OFF))
		return;

	wr(CAR_CLK_ENB_H_SET, CAR_H_I2C5);
	wr(CAR_RST_DEV_H_SET, CAR_H_I2C5);
	udelay(5);
	wr(CAR_CLK_SOURCE_I2C5, I2C5_SRC_PLLP_DIV);
	wr(CAR_RST_DEV_H_CLR, CAR_H_I2C5);
	udelay(5);

	i2c_send(MAX77621_ADDR, vout);

	wr(CAR_RST_DEV_H_SET, CAR_H_I2C5);
	wr(CAR_CLK_ENB_H_CLR, CAR_H_I2C5);
}

static int emc_timing_update(void)
{
	wr(EMC_BASE + EMC_TIMING_CONTROL, 1);
	return wait_for(EMC_BASE + EMC_STATUS, EMC_STATUS_UPDATE_STALL, 0);
}

static void dram_self_refresh(void)
{
	int ch1 = !!(rd(EMC_BASE + EMC_FBIO_CFG7) & EMC_FBIO_CFG7_CH1);
	uint32_t devices;

	/* no dynamic self-refresh or power-down while we do it by hand */
	wr(EMC_BASE + EMC_CFG, 0);
	need(emc_timing_update());
	udelay(5);

	/* stop the periodic calibrations */
	wr(EMC_BASE + EMC_ZCAL_INTERVAL, 0);
	wr(EMC_BASE + EMC_AUTO_CAL_CONFIG, EMC_AUTO_CAL_STALL);

	/* switch the digital DLL off, if it is on */
	if (rd(EMC0_BASE + EMC_CFG_DIG_DLL) & 1) {
		wr(EMC_BASE + EMC_CFG_DIG_DLL, rd(EMC_BASE + EMC_CFG_DIG_DLL) & ~1u);
		need(emc_timing_update());
		need(wait_for(EMC0_BASE + EMC_CFG_DIG_DLL, 1, 0));
		if (ch1)
			need(wait_for(EMC1_BASE + EMC_CFG_DIG_DLL, 1, 0));
	} else {
		need(emc_timing_update());
	}

	/* stall all transactions and wait for the outstanding ones */
	wr(EMC_BASE + EMC_REQ_CTRL, EMC_REQ_STALL_ALL);
	need(wait_for(EMC0_BASE + EMC_STATUS, EMC_STATUS_NO_TRANSACT,
		      EMC_STATUS_NO_TRANSACT));
	if (ch1)
		need(wait_for(EMC1_BASE + EMC_STATUS, EMC_STATUS_NO_TRANSACT,
			      EMC_STATUS_NO_TRANSACT));

	/* self-refresh, then wait until every populated device reports it */
	wr(EMC_BASE + EMC_SELF_REF, rd(EMC_BASE + EMC_SELF_REF) | 1);
	devices = (rd(EMC_BASE + EMC_ADR_CFG) & EMC_ADR_CFG_2_DEVICES) ? 3 : 1;
	need(wait_for(EMC0_BASE + EMC_STATUS, 3u << 8, devices << 8));
	if (ch1)
		need(wait_for(EMC1_BASE + EMC_STATUS, 3u << 8, devices << 8));
}

static void memory_pads_dpd(void)
{
	uint32_t v = rd(EMC_BASE + EMC_PMC_SCRATCH3);

	if (sc7_options & OPT_NO_PAD_DPD)
		return;

	wr(PMC_DDR_CNTRL, v & 0x7ffff);
	if (v & 0x40000000)
		wr(PMC_WEAK_BIAS, 0x7fff0000);

	/*
	 * The status values are the ones the Tegra210 in the Nintendo Switch
	 * reports. If another board's differ, go on after the timeout rather
	 * than give up: the request itself has been made.
	 */
	wr(PMC_IO_DPD3_REQ, PMC_IO_DPD_ON);
	if (wait_for(PMC_IO_DPD3_STATUS, ~0u, PMC_IO_DPD3_DONE))
		flags |= FLAG_DPD3_TIMEOUT;
	spin(32);
	wr(PMC_IO_DPD4_REQ, PMC_IO_DPD_ON);
	if (wait_for(PMC_IO_DPD4_STATUS, ~0u, PMC_IO_DPD4_DONE))
		flags |= FLAG_DPD4_TIMEOUT;
	spin(32);
}

/*
 * The warm-boot code's MBIST workaround writes to the I2S registers, which are in
 * the audio partition, and the PMC keeps the partitions' state across SC7. The
 * kernel powers that partition down before suspend, so power it on again here:
 * otherwise the warm-boot code stalls on an unpowered block and the SoC never
 * comes back.
 */
static void audio_partition_on(void)
{
	const uint32_t bit = 1u << PMC_PARTITION_AUD;

	if ((sc7_options & OPT_NO_AUD_ON) || (rd(PMC_PWRGATE_STATUS) & bit))
		return;

	wr(PMC_PWRGATE_TOGGLE, PMC_PWRGATE_TOGGLE_START | PMC_PARTITION_AUD);
	if (wait_for(PMC_PWRGATE_STATUS, bit, bit))
		flags |= FLAG_AUD_TIMEOUT;
	udelay(10);
	wr(PMC_REMOVE_CLAMPING_CMD, bit);
	if (wait_for(PMC_CLAMP_STATUS, bit, 0))
		flags |= FLAG_AUD_TIMEOUT;
	udelay(10);
}

static int wake_pending(void)
{
	uint32_t i, pending = 0;

	for (i = 0; i < ICTLR_COUNT; i++)
		pending |= rd(ICTLR_BASE + i * 0x100 + ICTLR_VIRQ_CPU) |
			   rd(ICTLR_BASE + i * 0x100 + ICTLR_VFIQ_CPU);
	return pending != 0;
}

/*
 * Sleep with only the CPU rail off. The trusted firmware has halted CPU0 with
 * no wake event selected and the flow controller has powered the CPU partitions
 * and the rail request down. The kernel left only its wake-up interrupts
 * enabled for the CPU in the interrupt controllers, so wait for one of those,
 * switch the regulator back on and give the flow controller an event: it powers
 * the CPU up again and the CPU restarts in the trusted firmware, which resets
 * the BPMP into the halt stub.
 */
static void __attribute__((noreturn)) cpu_rail_sleep(void)
{
	cpu_regulator(MAX77621_VOUT_OFF);
	udelay(700);
	report(4);

	report(0x10);
	while (!wake_pending())
		;
	report(0x11);

	cpu_regulator(MAX77621_VOUT_ON);
	udelay(2000);
	report(0x12);

	wr(FLOW_HALT_CPU0_EVENTS, FLOW_MODE_STOP | FLOW_EVENT_SCLK);
	report(0x13);

	for (;;)
		wr(FLOW_HALT_COP_EVENTS, FLOW_MODE_STOP);
}

void sc7_entry_main(void)
{
	uint32_t fsp, i;

	/* no write or read buffering in the BPMP cache */
	wr(AVP_CACHE_CONFIG, rd(AVP_CACHE_CONFIG) | 0xc00);
	report(1);

	/*
	 * The kernel starts us before it calls PSCI SYSTEM_SUSPEND. Wait for
	 * the trusted firmware to switch the CPU rail off; if the suspend is
	 * aborted instead, the kernel stops us here.
	 */
	while (rd(PMC_PWRGATE_STATUS) & PMC_CRAIL)
		;
	report(2);

	if (sc7_options & OPT_CPU_RAIL_ONLY)
		cpu_rail_sleep();

	/*
	 * sc7fw sets a software clamp on the CPU rail here. coreboot's warm-boot
	 * code powers the rail's partition on and waits for its clamp to clear
	 * before it removes the software clamp.
	 */
	if (!(sc7_options & OPT_NO_SW_CLAMP)) {
		wr(PMC_SET_SW_CLAMP, rd(PMC_SET_SW_CLAMP) | PMC_CRAIL);
		need(wait_for(PMC_CLAMP_STATUS, PMC_CRAIL, PMC_CRAIL));
		spin(10);
	}
	report(3);

	cpu_regulator(MAX77621_VOUT_OFF);
	udelay(700);
	audio_partition_on();
	report(4);

	/* nothing may interrupt the BPMP any more */
	for (i = 0; i < ICTLR_COUNT; i++)
		wr(ICTLR_BASE + i * 0x100 + ICTLR_COP_IER_CLR, ~0u);

	if ((rd(EMC_BASE + EMC_FBIO_CFG5) & EMC_DRAM_TYPE_MASK) != EMC_DRAM_TYPE_LPDDR4)
		fail();

	/*
	 * LPDDR4: tell the boot ROM which frequency set point the DRAM is in.
	 * It restores the DRAM from the parameters the bootloader saved in the
	 * PMC scratch registers; bits 7:6 of the MR13 value are FSP-WR/FSP-OP.
	 */
	fsp = rd(EMC_BASE + EMC_MRW3) & 0xc0;
	if (!(sc7_options & OPT_NO_FSP)) {
		wr(PMC_SCRATCH18, (rd(PMC_SCRATCH18) & ~0xc0u) | fsp);
		wr(PMC_SCRATCH12, (rd(PMC_SCRATCH12) & ~0xc0c0u) | fsp << 8 | fsp);
		wr(PMC_SCRATCH13, (rd(PMC_SCRATCH13) & ~0xc0c0u) | fsp << 8 | fsp);
	}

	report(5);
	dram_usable = 0;
	dram_self_refresh();
	report(6);

	if (!(sc7_options & OPT_NO_MR17)) {
		wr(EMC_BASE + EMC_MRW, EMC_MRW_MR17_0_DEV0);
		if (rd(EMC_BASE + EMC_ADR_CFG) & EMC_ADR_CFG_2_DEVICES)
			wr(EMC_BASE + EMC_MRW, EMC_MRW_MR17_0_DEV1);
	}

	memory_pads_dpd();
	report(7);

	/* sample the pads' state for deep sleep */
	wr(PMC_DPD_SAMPLE, rd(PMC_DPD_SAMPLE) | 1);
	spin(0x128);

	/* from here the next thing the boot ROM sees is a wake-up from SC7 */
	wr(PMC_SCRATCH0, rd(PMC_SCRATCH0) | PMC_SCRATCH0_WARM_BOOT);
	report(8);
	wr(PMC_DPD_ENABLE, rd(PMC_DPD_ENABLE) | PMC_DPD_ENABLE_ON);

	/* the power should go away now; if it is still there, give up */
	for (i = 0; i < 20; i++)
		udelay(100000);
	fail();
}
