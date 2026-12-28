# Changes to shared repositories

These sources are built and tested for the Pixel C only. Do not install a build of them on an
NVIDIA Shield or any other device: some of our kernel changes also act on other Tegra X1 devices,
have never been tested there and could damage data.

The Pixel C (dragon) build changes a few LineageOS and AOSP repositories that have no fork in
this account. Those changes are here as patch files, one folder per repository.

## Apply

The patches fit the exact sources of a release only. `release-manifest.xml` comes with the
release's download and names them. In an empty folder, for example for `dragon-beta-2`:

```
repo init -u https://github.com/LineageOS/android.git -b lineage-24.0 --git-lfs
git clone https://github.com/ThaMichie/local_manifests -b dragon-beta-2 .repo/local_manifests
cp ~/Downloads/release-manifest.xml .repo/manifests/
repo init -m release-manifest.xml
repo sync
.repo/local_manifests/patches/apply.sh
source build/envsetup.sh
lunch lineage_foster_tab-cp2a-userdebug
m bacon
```

`lineage_foster_tab` is the product this release was built as. Use `lunch`, not `breakfast`:
`breakfast` fetches repositories of its own choice, not the release's.

The script checks that each repository is at the expected commit, applies its patches and
compares the result with the tree id in `series.txt`. It stops at the first difference.
`apply.sh --check` only compares.

Run it again after every `repo sync`; repositories that already have the result are left alone.

We have not yet tested a full build from these public sources.

## What is missing

A few closed files are not in these repositories: the Wi-Fi firmware and its calibration data,
the Bluetooth firmware, the image the tablet wakes from deep sleep with, and Widevine. Our build
takes them, with the build rules that install them, from the folder `vendor/tegra-x1-lineage`,
which is not public. Without that folder they are left out. Wi-Fi, Bluetooth, deep sleep and
protected videos need them.

One file in that folder is open: `tegra_sc7_entry.fw`, this project's own program that puts the
tablet into deep sleep. Its source (GPL-2.0), its build script and the built file are in
[`firmware/sc7entry`](../firmware/sc7entry/README.md). To have it installed, copy it before the
build:

```
mkdir -p vendor/tegra-x1-lineage/dragon-firmware
cp .repo/local_manifests/firmware/sc7entry/tegra_sc7_entry.fw vendor/tegra-x1-lineage/dragon-firmware/
```

Deep sleep also needs the closed wake-up image. Without it the tablet only switches its main
processor off while it sleeps.

## Files

- `series.txt`: repository path, base commit, number of patches, tree id of the result
- `<repository path>/*.patch`: the changes, in order, with their authors

## Licence

Each patch is under the licence of the files it changes; see those files and the licence
files of the repository. `apply.sh` is under Apache-2.0.
