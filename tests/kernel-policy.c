// SPDX-License-Identifier: GPL-2.0+
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/kernel-policy.h"
static void extlinux_tests(void)
{
    struct lk_config_entry e;
    char path[LK_PATH_MAX],oversized[600];
    const char *config="default l0\nmenu title U-Boot menu\nprompt 1\ntimeout 10\n"
        "label l0\n menu label Mobian 7.4-a\n linux /boot/vmlinuz-7.4-a\n"
        " initrd /boot/initrd.img-7.4-a\n fdtdir /usr/lib/linux-image-7.4-a/\n"
        " append root=UUID=example ro quiet\n";
    assert(lk_admit(config));
    assert(!lk_admit("include /other.conf\n"));
    assert(!lk_admit("menu include /other.conf\n"));
    assert(!lk_admit("label x\n fdtoverlays /overlay.dtbo\n"));
    assert(!lk_admit("label x\n localboot 0\n"));
    assert(!lk_admit("append root=x\nlabel x\n"));
    assert(!lk_import(&e,"l0","Mobian 7.4-a","/boot/vmlinuz-7.4-a ",
                      "/boot/initrd.img-7.4-a",NULL,"/usr/lib/linux-image-7.4-a/",
                      "root=UUID=example ro quiet"));
    assert(!strcmp(e.kernel,"/boot/vmlinuz-7.4-a"));
    assert(!lk_version_dtb(path,sizeof(path),e.fdtdir,"sdm845-xiaomi-beryllium-ebbg.dtb"));
    assert(!strcmp(path,"/usr/lib/linux-image-7.4-a/qcom/sdm845-xiaomi-beryllium-ebbg.dtb"));
    assert(!strcmp(e.args,"root=UUID=example ro quiet"));
    assert(lk_import(&e,"x",NULL,"/boot/../evil","/initrd",NULL,NULL,"root=x"));
    assert(lk_import(&e,"x",NULL,"/vmlinuz","/one,/two",NULL,NULL,"root=x"));
    assert(lk_import(&e,"x",NULL,"/vmlinuz","/initrd","/one.dtb","/dir","root=x"));
    assert(lk_import(&e,"x",NULL,"/vmlinuz","/initrd",NULL,NULL,NULL));
    memset(oversized,'x',sizeof(oversized)-1);oversized[sizeof(oversized)-1]=0;
    assert(lk_import(&e,"x",NULL,"/vmlinuz","/initrd",NULL,NULL,oversized));
    assert(!lk_path("relative/path") && !lk_path("/a//b") && !lk_path("/a/./b"));
    puts("PASS: PXE adapter admission, label fields, cmdline and versioned DTB policy");
}
static void raw_tests(void)
{
    unsigned char p[256]={0};
    unsigned long offset,runtime;
    p[56]='A';p[57]='R';p[58]='M';p[59]=0x64;
    p[10]=8; /* text offset 0x80000 */
    p[17]=1; /* runtime size 256 */
    p[24]=8; /* relocatable */
    assert(lk_raw(p,sizeof(p),&offset,&runtime));
    assert(offset==0x80000 && runtime==256);
    p[24]=0;assert(!lk_raw(p,sizeof(p),&offset,&runtime));
    p[24]=9;assert(!lk_raw(p,sizeof(p),&offset,&runtime));
    p[24]=8;p[17]=0;assert(!lk_raw(p,sizeof(p),&offset,&runtime));
    p[17]=1;p[10]=32;assert(!lk_raw(p,sizeof(p),&offset,&runtime));
    assert(!lk_raw(p,20,&offset,&runtime));
    puts("PASS: relocatable ARM64 Image header and bounded runtime memory");
}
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
    extlinux_tests();
    raw_tests();
}

