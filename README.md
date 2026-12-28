# U-Boot LVGL for Poco F1

![ARM64 build](https://github.com/s4lm6n/u-boot-lvgl/actions/workflows/u-boot-build.yml/badge.svg?branch=lite)

An experimental U-Boot boot manager with an LVGL touchscreen interface for the Xiaomi Pocophone F1 (beryllium, Snapdragon 845).

This repository builds U-Boot and LVGL from pinned upstream commits, applies the device-specific changes and packages an Android boot image. The current build targets the EBBG display (1080 × 2246) with the FT8719 touchscreen.

## Features

- AMOLED Noir boot menu with touch, volume and power button navigation, and a text menu fallback.
- EFI boot manager with GRUB fallback.
- U-Boot shell with an on-screen keyboard and scrollback.
- Fastboot, USB serial console and USB mass storage.
- EFI touchscreen support and display/touch tests.
- Battery status, screen blanking after 10 seconds and double-tap to wake.
- RTC clock with IST display and software brightness control.
- Separate experimental USB host-mode image.

## Branches

| Branch | Description |
| --- | --- |
| [main](https://github.com/s4lm6n/u-boot-lvgl/tree/main) | Based on the device-tested [Build #24](https://github.com/s4lm6n/kernel-build/actions/runs/52081637064), with standalone build packaging. |
| [development](https://github.com/s4lm6n/u-boot-lvgl/tree/development) | Native kernel selector, Extlinux and offline charging. |
| lite | EFI boot manager only; no custom kernel selector or offline charging mode. |
| [upstream](https://github.com/s4lm6n/u-boot-lvgl/tree/upstream) | Earlier LVGL port based on official U-Boot. |

Older branches, including `archive/kernel-build-main`, are kept for project history.

## Download and build

Download an image from a successful [GitHub Actions build](https://github.com/s4lm6n/u-boot-lvgl/actions/workflows/u-boot-build.yml). Select the branch you want to test and download the `u-boot-beryllium-ebbg-lvgl-lite-experimental` artifact.

To build locally on an ARM64 Linux machine, install the dependencies listed in the [build workflow](.github/workflows/u-boot-build.yml) and run:

```sh
bash scripts/build.sh
```

The images, DTBs, checksums, build information and test logs are saved in `output/`.

## Booting Linux

Select **Boot** to launch the normal U-Boot EFI boot manager (GRUB or another installed EFI loader). The LVGL kernel selector and offline charging screen are removed on this branch. Battery status remains read-only; firmware charging settings are unchanged.

## Test on a phone

Use an already-unlocked Poco F1 with a compatible panel and a working recovery method. Keep a backup of your current boot image. Do not unlock, erase or flash partitions for this test.

Extract the downloaded artifact and verify the checksums:

```sh
sha256sum -c SHA256SUMS
```

Enter bootloader fastboot mode and check the device from a computer:

```sh
fastboot devices
fastboot getvar product
```

If the product is `beryllium` and the bootloader supports temporary boot:

```sh
fastboot boot u-boot-xiaomi-beryllium-ebbg-lvgl-lite-EXPERIMENTAL.img
```

This is the normal peripheral-mode image. Do not use the host-only image for this test. If temporary boot fails, return to your working boot method rather than flashing the image.

## Known limitations

- Hardware testing of the original build covers one EBBG/FT8719 device. Tianma DTB selection does not mean a Tianma U-Boot image is provided or tested.
- Brightness adjustment is software-only. Hardware backlight sleep/wake still needs verification.
- The RTC may need UTC offset calibration. EFI runtime variables are RAM-backed until synced by the OS.
- The host-only USB image has no dynamic USB-C role switching or VBUS sourcing. Use a compatible powered OTG setup without backfeed.
- CI checks rendering, input handling, EFI-only boot configuration, DT and image packaging. A successful build does not establish hardware compatibility.

See [phone power notes](PHONE-POWER.md) and [EFI touchscreen notes](EFI-TOUCH.md) for more details.

## Credits

- [U-Boot](https://github.com/u-boot/u-boot/tree/904d52b8cc8ae5e7983fc2a328a1fde200702c93) and its contributors, including the Qualcomm and device maintainers.
- [LVGL](https://github.com/lvgl/lvgl/tree/74d0a816a440eea53e030c4f1af842a94f7ce3d3).
- QcomLT, [Pocketblue U-Boot builder](https://github.com/pocketblue/u-boot-builder), Linux device tree and driver contributors, and DejaVu fonts.
- [Original project history](https://github.com/s4lm6n/kernel-build/tree/u-boot-lvgl-phone-power) and [previous README](docs/PROJECT-HISTORY.md).

See [license notices](LICENSES/README.md) and the SPDX headers in the source files.
