<!-- SPDX-License-Identifier: GPL-2.0-only -->
# Tegra210 deep sleep entry code for the BPMP (`tegra_sc7_entry.fw`)

On Tegra210 the CPU cannot take the system into deep sleep (SC7) on its own. Code on
the BPMP, the SoC's ARM7 co-processor, does the rest: it switches the CPU rail off,
puts the DRAM into self-refresh and lets the PMC drop the core power. The stock
Pixel C used NVIDIA's closed `bpmp.bin` for this; this directory is an open
replacement. The kernel loads it as `/vendor/firmware/nvidia/tegra210/tegra_sc7_entry.fw`,
copies it to IRAM right before the PSCI suspend call and starts the BPMP there.

Waking up from SC7 is the boot ROM's job, with Google's signed warm-boot image
`tegra_lp0_resume.fw`, a closed file from the stock system that is not in this repository.
Without that image the kernel uses a mode that only switches the CPU rail off.

## Files
- `start.S`, `sc7entry.c`, `sc7entry.ld`, `build.sh`: the source and its build.
- `tegra_sc7_entry.fw`: the image as it is in the release, built from these sources with arm-none-eabi-gcc 13.2.1 20231009
  (Debian 15:13.2.rel1-2). `tegra_sc7_entry.fw.sha256` holds its sha256.

## Rebuild and check
```sh
sudo apt install gcc-arm-none-eabi
bash build.sh                      # -> tegra_sc7_entry.fw.new
cmp tegra_sc7_entry.fw.new tegra_sc7_entry.fw
```
With the same toolchain the output is byte-identical.

## Use it in a build
Copy `tegra_sc7_entry.fw` to `vendor/tegra-x1-lineage/dragon-firmware/` in the source tree. The
makefile `dragon/dragon-firmware.mk` in `device/nvidia/foster` installs it from there.

## Origin and licence
GPL-2.0-only (see `LICENSE`). The SC7 sequence follows Atmosphère's `sc7fw`
(`exosphere/sc7fw` at 0.10.0, Copyright (c) 2018-2019 Atmosphère-NX, GPL version 2),
written for the same SoC in the Nintendo Switch. The PWR I2C set-up follows
coreboot's `src/soc/nvidia/tegra210/lp0` (GPL-2.0-only). Written for the
tegra-x1-lineage project.
