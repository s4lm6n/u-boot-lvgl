# Poco F1 GRUB theme backup

AMOLED Noir, 1080 × 2246 portrait.

- `poco-lvgl-grub.zip`: original LVGL-style GRUB theme, source assets, DejaVu fonts and license, install/uninstall scripts.
- `amoled-noir-grub.zip`: black and white palette update, assets and apply script for the installed theme.

Both archives are the original saved packages, unchanged. Verify them with `sha256sum -c SHA256SUMS`.

For a fresh installation, extract the original archive and follow its README first. Then extract the AMOLED Noir update and follow its README. The palette update preserves an existing theme's fonts and layout. Keep your working boot method and backups available.

This is a package backup, not a snapshot of the theme currently installed on Mobian. Any font, kernel-label or other manual changes made on the phone after installation are not included. No U-Boot build workflow runs on this branch.
