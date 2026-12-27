# U-Boot LVGL — Pocophone F1 (beryllium)

![ARM64 build](https://github.com/s4lm6n/u-boot-lvgl/actions/workflows/u-boot-build.yml/badge.svg?branch=main)

An experimental touchscreen-enabled U-Boot boot manager for the Xiaomi Pocophone F1 (Poco F1), codename **beryllium**, Qualcomm Snapdragon 845 (SDM845). Target: EBBG display, 1080 × 2246, FT8719 touchscreen.

This independent build/overlay repository preserves the device-tested [Build #24](https://github.com/s4lm6n/kernel-build/actions/runs/52081637064) source and commit history. It downloads pinned upstream U-Boot and LVGL, applies the project integration scripts, and packages an Android boot image. It is not a full vendored U-Boot source tree.

## Features

- AMOLED Noir graphical boot manager, native boot entries, and text menu fallback.
- FT8719 touch, volume/power navigation, native U-Boot shell with on-screen keyboard, scrollback and firmware information.
- USB serial console, fastboot, mass storage, EFI touch bridge and display/touch diagnostics.
- Battery percentage, charging indicator, voltage, temperature and signed net battery current.
- Offline charging auto-detection on tested Beryllium hardware; hold Power and release to return to the menu without launching GRUB.
- Centered IST clock with explicit RTC offset persistence, 10-second screen blanking and double-tap wake.
- Software brightness submenu and separate experimental USB host-mode artifact.

## Build and download

Open [Actions](https://github.com/s4lm6n/u-boot-lvgl/actions/workflows/u-boot-build.yml), select a successful run on `main`, and download the EBBG artifact. It includes images, DTBs, configuration, SHA256 checksums, license notices and test/render evidence. The normal image is the peripheral-mode image, not the optional host-only image.

The standalone workflow uses Ubuntu 24.04 ARM64, and runs on pushes to `main` and `development`, or manual dispatch on those branches. To reproduce locally on a separate ARM64 Linux build machine, install the dependencies listed in the workflow and run:

```sh
bash scripts/build.sh
```

No build on the phone is required.

## Temporary device test (not flashing)

Only for an already-unlocked Pocophone F1 (beryllium) with a compatible panel and a known working recovery route. Keep your current boot image and backups available. Do not unlock, erase or flash partitions for this test. Extract the artifact and check it:

```sh
sha256sum -c SHA256SUMS
```

From a separate computer with Android platform-tools, put the phone in its bootloader fastboot mode and check:

```sh
fastboot devices
fastboot getvar product
```

Confirm the product is beryllium. If the bootloader supports temporary boot, use the normal image:

```sh
fastboot boot u-boot-xiaomi-beryllium-ebbg-lvgl-phone-power-EXPERIMENTAL.img
```

If temporary boot is unsupported or fails, stop and use the known working boot path. **Do not substitute a flash command.** No host or device changes are performed by the GitHub workflow.

## Known limitations

- Tested on one Beryllium EBBG/FT8719 configuration; other panel/touch combinations are not verified.
- Offline charging uses observed device-specific PON signatures, not a universal Qualcomm policy. Charging is monitored with existing firmware regulation; no charger safety settings are changed. Net current can be low; a power-saving charge mode is not implemented.
- Brightness is software-only, not real WLED brightness regulation. Hardware backlight off/wake and actual charging behavior require device verification.
- RTC may require explicit valid UTC offset calibration; read [phone power notes](PHONE-POWER.md). EFI runtime variables are RAM-backed until OS sync.
- USB host-only image is experimental; does not implement dynamic USB-C role or VBUS sourcing. Use a compatible powered OTG arrangement with no backfeed. Do not use host image for normal gadget/fastboot.
- CI tests software, DT and packaging, not physical hardware. This is experimental firmware; the newest standalone build has not automatically been tested on a phone.

## Branches

- `main`: device-tested Build #24 code, with standalone packaging/docs changes.
- `development`: future work, initially same commit as main.
- `upstream`: historical official-U-Boot-based LVGL port from the original `u-boot-lvgl-upstream` branch; not a pristine upstream U-Boot mirror.
- Imported historical refs are retained for provenance; `archive/kernel-build-main` preserves the original imported kernel-build main. They are not maintained build targets in this repository.

## Sources and credits

- [U-Boot](https://github.com/u-boot/u-boot/tree/904d52b8cc8ae5e7983fc2a328a1fde200702c93), Wolfgang Denk and upstream contributors, including Qualcomm and device maintainers.
- [LVGL](https://github.com/lvgl/lvgl/tree/74d0a816a440eea53e030c4f1af842a94f7ce3d3), LVGL Kft and contributors.
- Original QcomLT based experiments and [Pocketblue U-Boot builder](https://github.com/pocketblue/u-boot-builder) workflow reference; Linux device tree and drivers; DejaVu fonts.
- [Original project history](https://github.com/s4lm6n/kernel-build/tree/u-boot-lvgl-phone-power), [previous README](docs/PROJECT-HISTORY.md), [EFI touch notes](EFI-TOUCH.md), [phone power notes](PHONE-POWER.md).

See [license notices](LICENSES/README.md) and original per-file SPDX headers. No upstream ownership or endorsement is implied.


### Development: native Linux kernel selector (experimental)

Choose **Boot** under Boot Manager to open the LVGL Linux kernel selector.
**EFI Boot** retains the original EFI boot manager/GRUB fallback. On each UFS/SCSI ext filesystem,
the selector first reads `/boot/extlinux/extlinux.conf` (or
`/extlinux/extlinux.conf` for a separate boot filesystem). Debian's
`u-boot-menu` generates these files on kernel package changes. Supported
directives are parsed by upstream U-Boot PXE utilities (`parse_pxefile()`):
`label`, `menu label`, `default`, `menu default`,
`linux`/`kernel`, `initrd`, `fdt`/`devicetree`,
`fdtdir`/`devicetreedir` and per-label `append`. Global append is not
supported by this upstream parser and is rejected rather than silently ignored.
Normal and recovery entries are separate; the configured default is placed
first. Timeout and prompt are deliberately not used: selection is interactive.
Paths must be absolute on the filesystem containing the config; no includes,
variables, relative paths, overlays, multiple initrds or arbitrary commands are
interpreted. Unsupported label fields are skipped; configs containing unsupported directives
are rejected. A broken/empty config is
not silently replaced by guessed boot arguments on that partition. Maximum
config size is 64 KiB, maximum entries 48, command line at most 511 bytes.

Without an extlinux config, the existing read-only scan matches
`/boot/vmlinuz-<version>` and `/boot/initrd.img-<version>` on the same
filesystem, with `root=UUID=<detected ext4 UUID> ro quiet splash logo.nologo`.
Edit cmdline uses the existing touchscreen keyboard; Enter applies and Back
cancels. Changes are temporary, not written to config files or saved environment.

DTB selection follows an explicit `fdt` file or `fdtdir` directory, using the
running Beryllium EBBG/Tianma panel identity. With no FDT directive, it tries
`/usr/lib/linux-image-<version>/qcom/` and
`/lib/linux-image-<version>/qcom/` for the selected kernel. For a missing
versioned DTB only, fallback to a shared `/dtb/qcom/` DTB on the FAT partition
on the same disk requires confirmation. A present but invalid/mismatched DTB
or missing explicitly configured path fails rather than trying a different
kernel's DTB. No DTB is copied or overwritten.

Both AArch64 EFI zboot and gzip-wrapped EFI-stub kernels retain the
device-tested U-Boot `bootefi` handoff. The pinned upstream PXE `label_boot()`
does not dispatch EFI PE images, so forcing that path for zboot would be a
regression. For a non-EFI Image or Image.gz, the selector now offers an
**experimental** confirmation-gated native boot using upstream `label_boot()`
and `booti`. Only bounded, modern little-endian relocatable ARM64 Image
headers are accepted; the full runtime memory footprint is reserved before
handoff. Other image formats remain unsupported. A returned native handoff
requests a restart; keep EFI Boot available. Native raw boot has not been
validated on a phone.

The adapter uses upstream parser/backend APIs without patching PXE core.
Host policy tests run during CI; `lvgl_kernels test` in the U-Boot shell
runs an additional read-only upstream parser smoke test without booting.

To use Debian-generated Extlinux entries on Mobian, install `u-boot-menu` and
run `sudo u-boot-update` if needed. Inspect `/boot/extlinux/extlinux.conf`
before testing; its `append` and `fdtdir` paths should match the installed
system. Keep existing GRUB and `u-boot-efi-dtb` installed while testing.

