// SPDX-License-Identifier: GPL-2.0+
/* Read-only discovery; no GRUB interpreter, disk writes, or saved environment. */
#include <blk.h>
#include <part.h>
#include <fs.h>
#include <ext4fs.h>
#include <lmb.h>
#include <mapmem.h>
#include <gzip.h>
#include <malloc.h>
#include <linux/libfdt.h>
#include "lvgl-kernel-policy.h"

#define LK_MAX 48
#define LK_PARTS 128
#define LK_MIB (1024UL*1024)
#define LK_DTB "/dtb/qcom/sdm845-xiaomi-beryllium-ebbg.dtb"
#define LK_TIANMA "/dtb/qcom/sdm845-xiaomi-beryllium-tianma.dtb"
#define LK_GENERIC "/dtb/qcom/sdm845-xiaomi-beryllium.dtb"

struct lk_entry {
    struct blk_desc *disk;
    int part;
    char version[LK_VERSION_MAX], uuid[37];
};
static struct lk_entry lk_entries[LK_MAX];
static int lk_count;
void boot_menu_kernel_heading(const char *heading);

static int lk_select(const char *heading, const char *const *titles, int count)
{
    struct bootmenu_data menu = { .active=0, .count=count };
    int ret;
    boot_menu_kernel_heading(heading);
    ret=lvgl_choose(&menu,titles,1);
    boot_menu_kernel_heading(NULL);
    return ret;
}

static void lk_notice(const char *msg)
{
    shell_session_ex(SHELL_INFO,"Linux kernels",NULL,NULL,msg);
}

static int lk_fs(struct blk_desc *disk,int part,int type)
{
    if(fs_set_blk_dev_with_part(disk,part)) return -1;
    if(fs_get_type()!=type) { fs_close(); return -1; }
    return 0;
}

static int lk_size(struct blk_desc *disk,int part,int type,const char *path,loff_t *size)
{
    if(lk_fs(disk,part,type)) return -1;
    return fs_size(path,size);
}

static void lk_scan_part(struct blk_desc *disk,int part)
{
    struct fs_dir_stream *d;
    struct fs_dirent *e;
    char uuid[37]={0};
    int start=lk_count;
    if(lk_fs(disk,part,FS_TYPE_EXT)) return;
    if(ext4fs_uuid(uuid)) { fs_close(); return; }
    d=fs_opendir("/boot");
    if(!d) return;
    while(lk_count<LK_MAX && (e=fs_readdir(d))) {
        struct lk_entry *item=&lk_entries[lk_count];
        if(e->type!=FS_DT_REG || !lk_version(e->name)) continue;
        item->disk=disk; item->part=part;
        strcpy(item->version,e->name+8);
        strcpy(item->uuid,uuid);
        lk_count++;
    }
    fs_closedir(d);
    /* Only exact matching initrd pairs; do not combine versions. */
    for(int i=start;i<lk_count;) {
        char path[160];
        loff_t size;
        snprintf(path,sizeof(path),"/boot/initrd.img-%s",lk_entries[i].version);
        if(lk_size(disk,part,FS_TYPE_EXT,path,&size) || size<=0) {
            lk_entries[i]=lk_entries[--lk_count];
            continue;
        }
        i++;
    }
}

static void lk_scan(void)
{
    lk_count=0;
    /* The phone exposes UFS as SCSI disks. Scan existing partitions only. */
    for(int dev=0;dev<16 && lk_count<LK_MAX;dev++) {
        struct blk_desc *disk=blk_get_devnum_by_uclass_id(UCLASS_SCSI,dev);
        if(!disk) continue;
        for(int p=1;p<=LK_PARTS && lk_count<LK_MAX;p++) {
            struct disk_partition info;
            if(part_get_info(disk,p,&info)) break;
            lk_scan_part(disk,p);
            schedule();
        }
    }
    for(int i=0;i<lk_count;i++) for(int j=i+1;j<lk_count;j++)
        if(strcmp(lk_entries[i].version,lk_entries[j].version)<0) {
            struct lk_entry tmp=lk_entries[i];lk_entries[i]=lk_entries[j];lk_entries[j]=tmp;
        }
}

struct lk_buffer { phys_addr_t addr; unsigned long capacity,size; };
static int lk_alloc(struct lk_buffer *b,unsigned long size)
{
    if(!size || lmb_alloc_mem(LMB_MEM_ALLOC_ANY,4096,&b->addr,size,LMB_NONE)) return -1;
    b->capacity=size;b->size=size;return 0;
}
static void lk_free(struct lk_buffer *b)
{
    if(b->capacity) lmb_free(b->addr,b->capacity,LMB_NONE);
    memset(b,0,sizeof(*b));
}

static int lk_load(struct blk_desc *disk,int part,int type,const char *path,
                   unsigned long limit,struct lk_buffer *b)
{
    loff_t size,got;
    if(lk_size(disk,part,type,path,&size) || size<=0 || size>limit) return -1;
    if(lk_alloc(b,size)) return -1;
    if(lk_fs(disk,part,type) || fs_read(path,b->addr,0,size,&got) || got!=size) {
        lk_free(b);return -1;
    }
    return 0;
}

/* Exact EBBG file first, generic Beryllium only with explicit confirmation.
 * Never pick another panel's DTB, or an ambiguous ESP automatically. */
static int lk_dtb(struct lk_entry *e,struct lk_buffer *b)
{
    const char *panel="xiaomi,beryllium-ebbg";
    const char *path=LK_DTB;
    if (!fdt_node_check_compatible(gd->fdt_blob,0,"xiaomi,beryllium-tianma")) {
        panel="xiaomi,beryllium-tianma";path=LK_TIANMA;
    } else if (fdt_node_check_compatible(gd->fdt_blob,0,panel)) {
        return -1; /* unknown panel: do not guess */
    }
    const char *paths[]={path,LK_GENERIC};
    for(int k=0;k<2;k++) {
        int found=0;
        for(int p=1;p<=LK_PARTS;p++) {
            struct disk_partition info;
            loff_t size;
            if(part_get_info(e->disk,p,&info)) break;
            if(!lk_size(e->disk,p,FS_TYPE_FAT,paths[k],&size) && size>0) {
                if(found) return -1;
                found=p;
            }
        }
        if(!found) continue;
        if(k) {
            const char *const options[]={"Use generic Beryllium DTB","Back"};
            if(lk_select("Confirm generic DTB",options,2)!=0) return -1;
        }
        if(lk_load(e->disk,found,FS_TYPE_FAT,paths[k],4*LK_MIB,b)) return -1;
        void *dt=map_sysmem(b->addr,b->size);
        int bad=fdt_check_full(dt,b->size) ||
            fdt_node_check_compatible(dt,0,"xiaomi,beryllium") ||
            (!k && fdt_node_check_compatible(dt,0,panel)) ||
            (!fdt_node_check_compatible(dt,0,"xiaomi,beryllium-tianma") &&
             strcmp(panel,"xiaomi,beryllium-tianma")) ||
            (!fdt_node_check_compatible(dt,0,"xiaomi,beryllium-ebbg") &&
             strcmp(panel,"xiaomi,beryllium-ebbg"));
        unmap_sysmem(dt);
        return bad ? -1 : 0;
    }
    return -1;
}

static void lk_boot(struct lk_entry *e,const char *args)
{
    struct lk_buffer kernel={0},rd={0},dt={0},expanded={0};
    char path[160];
    const char *error="Could not load kernel";
    char *old=NULL;
    const char *prior=env_get("bootargs");
    int changed=0;
    if(prior && !(old=strdup(prior))) goto out;
    snprintf(path,sizeof(path),"/boot/vmlinuz-%s",e->version);
    if(lk_load(e->disk,e->part,FS_TYPE_EXT,path,128*LK_MIB,&kernel)) goto out;
    unsigned char *p=map_sysmem(kernel.addr,kernel.size);
    int compressed=kernel.size>=18 && p[0]==0x1f && p[1]==0x8b;
    int pe=lk_efi(p,kernel.size);
    if(compressed) {
        unsigned long n=kernel.size;
        unsigned int cap=lk_le(p+kernel.size-4,4);
        error="Invalid or oversized gzip kernel";
        if(!cap || cap>128*LK_MIB || lk_alloc(&expanded,cap)) {unmap_sysmem(p);goto out;}
        void *dst=map_sysmem(expanded.addr,cap);
        int bad=gunzip(dst,cap,p,&n) || n!=cap;
        pe=!bad && lk_efi(dst,n);
        unmap_sysmem(dst);
        unmap_sysmem(p);
        if(bad) goto out;
        lk_free(&kernel);kernel=expanded;memset(&expanded,0,sizeof(expanded));
    } else unmap_sysmem(p);
    error="Kernel is not an ARM64 EFI stub; use GRUB fallback";
    if(!pe) goto out;
    error="Could not load matching initrd";
    snprintf(path,sizeof(path),"/boot/initrd.img-%s",e->version);
    if(lk_load(e->disk,e->part,FS_TYPE_EXT,path,192*LK_MIB,&rd)) goto out;
    error="Missing, ambiguous or incompatible Beryllium DTB in /dtb/qcom";
    if(lk_dtb(e,&dt)) goto out;
    error="Could not set temporary boot arguments";
    if(env_set("bootargs",args)) goto out;
    changed=1;
    error="EFI kernel returned; use GRUB fallback if needed";
    run_commandf("bootefi %lx:%lx %lx:%lx %lx",(ulong)kernel.addr,kernel.size,
                 (ulong)rd.addr,rd.size,(ulong)dt.addr);
out:
    if(changed) env_set("bootargs",old);
    free(old);
    lk_free(&expanded);lk_free(&dt);lk_free(&rd);lk_free(&kernel);
    lk_notice(error);
}

static int do_lvgl_kernels(struct cmd_tbl *cmdtp,int flag,int argc,char *const argv[])
{
    const char *titles[LK_MAX+1];
    lk_scan();
    if(!lk_count) {lk_notice("No matching vmlinuz/initrd pairs found in /boot.");goto out;}
    for(int i=0;i<lk_count;i++) titles[i]=lk_entries[i].version;
    titles[lk_count]="Back";
    for(;;) {
        int selected=lk_select("Linux kernels",titles,lk_count+1);
        if(selected<0 || selected>=lk_count) break;
        struct lk_entry *e=&lk_entries[selected];
        char args[CONFIG_SYS_CBSIZE+1];
        snprintf(args,sizeof(args),"root=UUID=%s ro quiet splash logo.nologo",e->uuid);
        for(;;) {
            const char *const actions[]={"Boot kernel","Edit cmdline","Kernel details","Back"};
            int action=lk_select("Kernel options",actions,4);
            if(action<0 || action==3) break;
            if(action==0) lk_boot(e,args);
            if(action==1) shell_session_ex(SHELL_NORMAL,"Edit cmdline",NULL,args,NULL);
            if(action==2) {
                char info[CONFIG_SYS_CBSIZE+200];
                snprintf(info,sizeof(info),"Kernel: %s\nSCSI partition: %x:%x\nArguments: %s",
                         e->version,e->disk->devnum,e->part,args);
                lk_notice(info);
            }
        }
    }
out:
    shell_back_pending=1;
    return CMD_RET_SUCCESS;
}
U_BOOT_CMD(lvgl_kernels,1,0,do_lvgl_kernels,"Select installed Linux kernels", "");
