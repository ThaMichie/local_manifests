# Local manifest for the Google Pixel C (dragon)

The forks and the device tree for building LineageOS 24.0 for the Pixel C. Every
project is pinned to a reviewed commit (`revision`); `upstream` names the branch it
follows, `dest-branch` LineageOS's branch for `repo upload`.

```
repo init -u https://github.com/LineageOS/android.git -b lineage-24.0 --git-lfs
git clone https://github.com/ThaMichie/local_manifests -b lineage-24.0 .repo/local_manifests
repo sync
source build/envsetup.sh && breakfast dragon && mka bacon
```

`breakfast` fetches the remaining dependencies (roomservice skips the paths this
manifest names). Proprietary files: `device/google/dragon/extract-files.py` with
Google's ryu-opm8.190605.005 factory image.

Developed in the [tegra-x1-lineage](https://github.com/ThaMichie/tegra-x1-lineage)
project.
