// SPDX-License-Identifier: GPL-2.0+
#ifndef LVGL_KERNEL_POLICY_H
#define LVGL_KERNEL_POLICY_H
#define LK_VERSION_MAX 112
static int lk_version(const char *name)
{
    const char *p = "vmlinuz-";
    unsigned int n = 0;
    while (*p) { if (*p++ != *name++) return 0; }
    while (*name) {
        char c = *name++;
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '.' || c == '+' ||
              c == '-' || c == '_')) return 0;
        if (++n >= LK_VERSION_MAX) return 0;
    }
    return n > 0;
}
static unsigned int lk_le(const unsigned char *p, unsigned int n)
{
    unsigned int v = 0;
    while (n) { --n; v = (v << 8) | p[n]; }
    return v;
}
static int lk_efi(const unsigned char *p, unsigned long n)
{
    unsigned int off;
    if (n < 64 || p[0] != 'M' || p[1] != 'Z') return 0;
    off = lk_le(p + 60, 4);
    if (off > n || n - off < 94) return 0;
    return lk_le(p+off,4)==0x4550 && lk_le(p+off+4,2)==0xaa64 &&
           lk_le(p+off+20,2)>=70 && lk_le(p+off+24,2)==0x20b &&
           lk_le(p+off+92,2)==10;
}
#endif
