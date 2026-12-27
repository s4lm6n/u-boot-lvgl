// SPDX-License-Identifier: GPL-2.0+
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/kernel-policy.h"
int main(void)
{
    unsigned char p[256]={0};
    assert(lk_version("vmlinuz-6.18-sdm845"));
    assert(lk_version("vmlinuz-7.4.0-rc6-next-20261208-sdm845-fpc-50123648980-1"));
    assert(!lk_version("vmlinuz"));
    assert(!lk_version("vmlinuz-"));
    assert(!lk_version("vmlinuz/6.18"));
    assert(!lk_version("vmlinuz-../x"));
    assert(!lk_version("initrd.img-6.18"));
    assert(!lk_version("vmlinuz-foo;reset"));
    assert(!lk_efi(p,sizeof(p)));
    p[0]='M';p[1]='Z';p[60]=64;
    p[64]='P';p[65]='E';p[68]=0x64;p[69]=0xaa;
    p[84]=70;p[88]=0x0b;p[89]=2;p[156]=10;
    assert(lk_efi(p,sizeof(p)));
    assert(!lk_efi(p,100));
    p[69]=0x86;assert(!lk_efi(p,sizeof(p)));p[69]=0xaa;
    p[156]=3;assert(!lk_efi(p,sizeof(p)));
    puts("PASS: bounded kernel filename and AArch64 EFI image policy");
}
