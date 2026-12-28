# Local manifest for the Google Pixel C (dragon)

The sources of Beta 2 (build 34) of LineageOS 24.0 for the Pixel C. Every project in `dragon.xml` is
pinned to a reviewed commit (`revision`); `upstream` names the branch it follows, `dest-branch`
LineageOS's branch for `repo upload`. The changes to shared repositories that have no fork here
are patch files in [`patches/`](patches/README.md), which also says how to build and what is
missing. [`firmware/sc7entry`](firmware/sc7entry/README.md) holds the source of this project's own
program for deep sleep (`tegra_sc7_entry.fw`, GPL-2.0).

Beta 2 was built as the product `lineage_foster_tab`. The separate Pixel C projects
([android_device_google_dragon](https://github.com/ThaMichie/android_device_google_dragon) and
[proprietary_vendor_google_dragon](https://github.com/ThaMichie/proprietary_vendor_google_dragon))
are an older state and not part of this release.

## Bases

- `kernel/platform/kernel-6.18/vendor/nvidia/kernel`: Based on LineageOS lineage-24.0_6.18 at 968430b09ef7 ("Update Lineage tegra symbols", 2026-12-03). LineageOS has since re-cut that branch; the move to its new history is planned for a later build.
