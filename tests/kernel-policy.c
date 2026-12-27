// SPDX-License-Identifier: GPL-2.0+
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/kernel-policy.h"
static struct lk_config_entry entries[8];
static int count;
static void emit(void *ctx,const struct lk_config_entry *entry)
{
    (void)ctx;
    assert(count<8);
    entries[count++]=*entry;
}
static void extlinux_tests(void)
{
    char config[]=
        "# generated config\r\n"
        "default l0\nmenu title U-Boot menu\nprompt 1\ntimeout 50\n"
        "label l0\n menu label Debian GNU/Linux 7.4-a\n"
        " linux /boot/vmlinuz-7.4-a\n initrd /boot/initrd.img-7.4-a\n"
        " fdtdir /usr/lib/linux-image-7.4-a/\n append root=UUID=example ro quiet\n"
        "label l0r\n menu label Debian GNU/Linux 7.4-a (rescue target)\n"
        " linux /boot/vmlinuz-7.4-a\n initrd /boot/initrd.img-7.4-a\n"
        " fdt /lib/linux-image-7.4-a/qcom/sdm845-xiaomi-beryllium-ebbg.dtb\n"
        " append root=UUID=example ro single\n"
        "label l1\n LINUX /boot/vmlinuz-7.4-b\n INITRD /boot/initrd.img-7.4-b\n"
        " append root=UUID=example ro debug";
    char def[64],path[LK_PATH_MAX];
    count=0;
    assert(!lk_parse(config,emit,NULL,def));
    assert(count==3 && !strcmp(def,"l0"));
    assert(!strcmp(entries[0].fdtdir,"/usr/lib/linux-image-7.4-a"));
    assert(!strcmp(entries[1].args,"root=UUID=example ro single"));
    assert(!strcmp(entries[2].kernel,"/boot/vmlinuz-7.4-b"));
    assert(!lk_version_dtb(path,sizeof(path),entries[0].fdtdir,"sdm845-xiaomi-beryllium-ebbg.dtb"));
    assert(!strcmp(path,"/usr/lib/linux-image-7.4-a/qcom/sdm845-xiaomi-beryllium-ebbg.dtb"));
    char malformed[]=
        "label bad\n linux /boot/../evil\n initrd /boot/initrd.img-a\n append root=x\n"
        "label overlays\n linux /boot/vmlinuz-a\n initrd /boot/initrd.img-a\n"
        " fdtoverlays /test.dtbo\n append root=x\n"
        "label multiple\n linux /boot/vmlinuz-a\n initrd /boot/a,/boot/b\n append root=x\n"
        "label conflict\n linux /boot/vmlinuz-a\n initrd /boot/initrd.img-a\n"
        " fdt /one.dtb\n fdtdir /dir\n append root=x\n"
        "label missing-args\n linux /boot/vmlinuz-a\n initrd /boot/initrd.img-a\n"
        "label script\n linux /boot/vmlinuz-a;reset\n initrd /boot/initrd.img-a\n append root=x\n";
    count=0;
    assert(!lk_parse(malformed,emit,NULL,def));
    assert(!count);
    char include[]="include /other.conf\nlabel l0\n linux /vmlinuz-1\n initrd /initrd.img-1\n append root=x\n";
    assert(lk_parse(include,emit,NULL,def)<0 && count==0);
    char inherited[]="append root=UUID=example ro\nlabel alternate\n menu default\n kernel /vmlinuz-a\n initrd /initrd.img-a\n";
    assert(!lk_parse(inherited,emit,NULL,def) && count==1);
    assert(!strcmp(entries[0].args,"root=UUID=example ro") && !strcmp(def,"alternate"));
    assert(!lk_path("relative/path") && !lk_path("/a//b") && !lk_path("/a/./b"));
    char oversized[800];
    snprintf(oversized,sizeof(oversized),"label huge\nlinux /vmlinuz-a\ninitrd /initrd.img-a\nappend %0600d",1);
    count=0;
    assert(!lk_parse(oversized,emit,NULL,def) && !count);
    puts("PASS: Debian extlinux normal/recovery, default, arguments, versioned FDT and malformed entries");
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
}
