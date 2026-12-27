// SPDX-License-Identifier: GPL-2.0+
/* Read-only discovery; no GRUB interpreter, disk writes, or saved environment. */
#include <blk.h>
#include <pxe_utils.h>
#include <image.h>
#include <part.h>
#include <fs.h>
#include <ext4fs.h>
#include <lmb.h>
#include <mapmem.h>
#include <gzip.h>
#include <malloc.h>
#include <asm/cache.h>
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
    char version[LK_VERSION_MAX], title[LK_LABEL_MAX], uuid[37];
    struct lk_config_entry config;
    int from_config;
};
static struct lk_entry lk_entries[LK_MAX];
static int lk_count,lk_bad_config;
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

struct lk_parse_context { struct blk_desc *disk; int part; };

static int lk_no_include(struct pxe_context *ctx,const char *path,char *addr,
                         enum bootflow_img_t type,ulong *size)
{
    return -EACCES; /* never fetch or execute config includes */
}

static void lk_add_config(void *opaque,const struct lk_config_entry *cfg)
{
    struct lk_parse_context *ctx=opaque;
    const char *basename=strrchr(cfg->kernel,'/');
    loff_t size;
    if(lk_count>=LK_MAX || !basename || !lk_version(basename+1) ||
       strlen(cfg->args)>=CONFIG_SYS_CBSIZE ||
       lk_size(ctx->disk,ctx->part,FS_TYPE_EXT,cfg->kernel,&size) || size<=0 ||
       lk_size(ctx->disk,ctx->part,FS_TYPE_EXT,cfg->initrd,&size) || size<=0)
        return;
    struct lk_entry *item=&lk_entries[lk_count++];
    memset(item,0,sizeof(*item));
    item->disk=ctx->disk;item->part=ctx->part;item->from_config=1;
    item->config=*cfg;
    strcpy(item->version,basename+9);
    /* Keep full kernel versions visible without the redundant distro prefix. */
    const char *suffix=strstr(cfg->title,"(rescue target)") ? " (Recovery)" : "";
    if(!*suffix && cfg->title[0] && !strstr(cfg->title,item->version))
        snprintf(item->title,sizeof(item->title),"%s",cfg->title);
    else snprintf(item->title,sizeof(item->title),"%s%s",item->version,suffix);
}

/* Return 0 only if no extlinux config exists. A broken config must not be
 * silently bypassed with invented boot arguments for that partition. */
static int lk_scan_config(struct blk_desc *disk,int part)
{
    const char *paths[]={"/boot/extlinux/extlinux.conf","/extlinux/extlinux.conf"};
    for(int i=0;i<2;i++) {
        loff_t size,got;
        if(lk_fs(disk,part,FS_TYPE_EXT)) return 0;
        if(!fs_exists(paths[i])) continue;
        int start=lk_count;
        char *text=NULL;
        struct pxe_menu *parsed=NULL;
        struct pxe_context pxe;
        struct lk_parse_context ctx={disk,part};
        if(lk_size(disk,part,FS_TYPE_EXT,paths[i],&size) || size<=0 ||
           size>LK_CONF_MAX || !(text=memalign(ARCH_DMA_MINALIGN,ALIGN(size+1,ARCH_DMA_MINALIGN)))) goto bad;
        if(lk_fs(disk,part,FS_TYPE_EXT) ||
           fs_read(paths[i],map_to_sysmem(text),0,size,&got) ||
           got!=size || memchr(text,0,size)) goto bad;
        text[size]=0;
        for(loff_t j=0;j<size;j++) if(text[j]=='\r' && j+1<size && text[j+1]=='\n')text[j]=' ';
        if(!lk_admit(text))goto bad;
        if(pxe_setup_ctx(&pxe,NULL,lk_no_include,NULL,true,paths[i],false,false))goto bad;
        parsed=parse_pxefile(&pxe,map_to_sysmem(text));
        pxe_destroy_ctx(&pxe);
        if(!parsed)goto bad;
        struct pxe_label *label;
        list_for_each_entry(label,&parsed->labels,list) {
            struct lk_config_entry config;
            if(label->localboot || label->config || label->fdtoverlays ||
               label->ipappend || label->kaslrseed ||
               lk_import(&config,label->name,label->menu,label->kernel,label->initrd,
                         label->fdt,label->fdtdir,label->append))continue;
            lk_add_config(&ctx,&config);
        }
        free(text);text=NULL;
        if(lk_count==start) {destroy_pxe_menu(parsed);lk_bad_config=1;return 1;}
        /* Default is highlighted by placing it first; do not auto-boot. */
        char default_id[sizeof(lk_entries[0].config.id)];
        int have_default=parsed->default_label && !lk_copy(default_id,sizeof(default_id),parsed->default_label);
        for(int j=start;j<lk_count;j++)
            if(have_default && !strcmp(lk_entries[j].config.id,default_id)) {
                struct lk_entry tmp=lk_entries[j];
                for(int k=j;k>start;k--) lk_entries[k]=lk_entries[k-1];
                lk_entries[start]=tmp;break;
            }
        destroy_pxe_menu(parsed);
        return 1;
bad:
        if(parsed)destroy_pxe_menu(parsed);
        free(text);lk_count=start;lk_bad_config=1;return 1;
    }
    return 0;
}

static void lk_scan_part(struct blk_desc *disk,int part)
{
    struct fs_dir_stream *d;
    struct fs_dirent *e;
    char uuid[37]={0};
    int start=lk_count;
    if(lk_scan_config(disk,part)) return;
    if(lk_fs(disk,part,FS_TYPE_EXT)) return;
    if(ext4fs_uuid(uuid)) { fs_close(); return; }
    d=fs_opendir("/boot");
    if(!d) return;
    while(lk_count<LK_MAX && (e=fs_readdir(d))) {
        struct lk_entry *item=&lk_entries[lk_count];
        if(e->type!=FS_DT_REG || !lk_version(e->name)) continue;
        memset(item,0,sizeof(*item));
        item->disk=disk; item->part=part;
        strcpy(item->version,e->name+8);
        strcpy(item->title,item->version);
        strcpy(item->uuid,uuid);
        snprintf(item->config.kernel,sizeof(item->config.kernel),"/boot/vmlinuz-%s",item->version);
        snprintf(item->config.initrd,sizeof(item->config.initrd),"/boot/initrd.img-%s",item->version);
        lk_count++;
    }
    fs_closedir(d);
    for(int i=start;i<lk_count;) {
        loff_t size;
        if(lk_size(disk,part,FS_TYPE_EXT,lk_entries[i].config.initrd,&size) || size<=0) {
            lk_entries[i]=lk_entries[--lk_count];
            continue;
        }
        i++;
    }
    for(int i=start;i<lk_count;i++) for(int j=i+1;j<lk_count;j++)
        if(strcmp(lk_entries[i].version,lk_entries[j].version)<0) {
            struct lk_entry tmp=lk_entries[i];lk_entries[i]=lk_entries[j];lk_entries[j]=tmp;
        }
}

static void lk_scan(void)
{
    lk_count=0;lk_bad_config=0;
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

static int lk_valid_dtb(struct lk_buffer *b,const char *panel,int generic)
{
    void *dt=map_sysmem(b->addr,b->size);
    int bad=fdt_check_full(dt,b->size) ||
        fdt_node_check_compatible(dt,0,"xiaomi,beryllium") ||
        (!generic && fdt_node_check_compatible(dt,0,panel)) ||
        (!fdt_node_check_compatible(dt,0,"xiaomi,beryllium-tianma") &&
         strcmp(panel,"xiaomi,beryllium-tianma")) ||
        (!fdt_node_check_compatible(dt,0,"xiaomi,beryllium-ebbg") &&
         strcmp(panel,"xiaomi,beryllium-ebbg"));
    unmap_sysmem(dt);
    return bad ? -1 : 0;
}

/* Return 1 for missing, -1 for present but invalid/unreadable, 0 for success. */
static int lk_try_dtb(struct lk_entry *e,const char *path,const char *panel,struct lk_buffer *b)
{
    if(lk_fs(e->disk,e->part,FS_TYPE_EXT)) return -1;
    if(!fs_exists(path)) return 1;
    if(lk_load(e->disk,e->part,FS_TYPE_EXT,path,4*LK_MIB,b)) return -1;
    return lk_valid_dtb(b,panel,0);
}
static int lk_dtb(struct lk_entry *e,struct lk_buffer *b)
{
    const char *panel="xiaomi,beryllium-ebbg";
    const char *path=LK_DTB;
    char candidate[LK_PATH_MAX],dir[LK_PATH_MAX];
    int r;
    if (!fdt_node_check_compatible(gd->fdt_blob,0,"xiaomi,beryllium-tianma")) {
        panel="xiaomi,beryllium-tianma";path=LK_TIANMA;
    } else if (fdt_node_check_compatible(gd->fdt_blob,0,panel)) return -1;
    const char *name=strrchr(path,'/')+1;

    /* An explicit fdt directive is authoritative. Do not replace it silently. */
    if(e->config.fdt[0]) return lk_try_dtb(e,e->config.fdt,panel,b);
    if(e->config.fdtdir[0]) {
        if(!lk_version_dtb(candidate,sizeof(candidate),e->config.fdtdir,name)) {
            r=lk_try_dtb(e,candidate,panel,b);
            if(r<=0) return r;
        }
        int n=snprintf(candidate,sizeof(candidate),"%s/%s",e->config.fdtdir,name);
        if(n<0 || (unsigned int)n>=sizeof(candidate)) return -1;
        r=lk_try_dtb(e,candidate,panel,b);
        return r==0 ? 0 : -1;
    }
    /* No FDT directive: try the selected kernel's installed DTB, not latest. */
    const char *stems[]={"/usr/lib/linux-image-","/lib/linux-image-"};
    for(int i=0;i<2;i++) {
        int n=snprintf(dir,sizeof(dir),"%s%s",stems[i],e->version);
        if(n<0 || (unsigned int)n>=sizeof(dir) || lk_version_dtb(candidate,sizeof(candidate),dir,name))
            return -1;
        r=lk_try_dtb(e,candidate,panel,b);
        if(r<=0) return r;
    }
    /* Shared ESP DTB is only an explicit fallback when no versioned DTB exists. */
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
        const char *const options[]={k?"Use generic ESP DTB":"Use shared ESP DTB","Back"};
        if(lk_select("Versioned DTB missing",options,2)!=0) return -1;
        if(lk_load(e->disk,found,FS_TYPE_FAT,paths[k],4*LK_MIB,b)) return -1;
        return lk_valid_dtb(b,panel,k);
    }
    return -1;
}

/* Raw Linux is deliberately experimental. Use the standard PXE label boot
 * dispatcher with a read-only callback for already validated/staged buffers.
 * No secondary disk reads, FDT fallback, network or arbitrary commands.
 */
struct lk_staged {
    ulong addr[3], size[3];
};
static int lk_staged_file(struct pxe_context *ctx,const char *path,char *addr,
                          enum bootflow_img_t type,ulong *size)
{
    struct lk_staged *stage=ctx->userdata;
    int i;
    if(!strcmp(path,"/kernel") && type==(enum bootflow_img_t)IH_TYPE_KERNEL)i=0;
    else if(!strcmp(path,"/initrd") && type==(enum bootflow_img_t)IH_TYPE_RAMDISK)i=1;
    else if(!strcmp(path,"/dtb") && type==(enum bootflow_img_t)IH_TYPE_FLATDT)i=2;
    else return -EACCES;
    if(hextoul(addr,NULL)!=stage->addr[i])return -EINVAL;
    *size=stage->size[i];return 0;
}
static int lk_native(struct cmd_tbl *cmdtp,struct lk_buffer *kernel,
                      struct lk_buffer *rd,struct lk_buffer *dt,const char *args)
{
    const char *vars[]={"kernel_addr_r","ramdisk_addr_r","fdt_addr_r","bootargs"};
    char *old[4]={0};
    struct lk_buffer raw={0};
    struct pxe_context ctx;
    struct pxe_label label={0};
    struct lk_staged stage={0};
    ulong offset,runtime,reloc,imagesize;
    int ret=-1,changed=0;
    void *p=map_sysmem(kernel->addr,kernel->size);
    int valid=lk_raw(p,kernel->size,&offset,&runtime);
    unmap_sysmem(p);
    if(!valid)return -1;
    const char *const options[]={"Try native (restart on failure)","Back"};
    if(lk_select("Experimental non-EFI boot",options,2)!=0)return -1;
    /* A modern relocatable Image must already be at an aligned base plus
     * text_offset. Reserve the complete runtime footprint, including BSS.
     * Refuse any upstream relocation outside this region. */
    if(lmb_alloc_mem(LMB_MEM_ALLOC_ANY,2*LK_MIB,&raw.addr,runtime+offset,LMB_NONE))return -1;
    raw.capacity=runtime+offset;
    raw.size=runtime;
    stage.addr[0]=raw.addr+offset;stage.size[0]=kernel->size;
    stage.addr[1]=rd->addr;stage.size[1]=rd->size;
    stage.addr[2]=dt->addr;stage.size[2]=dt->size;
    void *dest=map_sysmem(stage.addr[0],runtime);
    p=map_sysmem(kernel->addr,kernel->size);
    memset(dest,0,runtime);memcpy(dest,p,kernel->size);
    unmap_sysmem(p);unmap_sysmem(dest);
    if(booti_setup(stage.addr[0],&reloc,&imagesize,false) ||
       reloc!=stage.addr[0] || imagesize!=runtime)goto out;
    for(int i=0;i<4;i++) {
        const char *value=env_get(vars[i]);
        if(value && !(old[i]=strdup(value)))goto out;
    }
    changed=1;
    for(int i=0;i<3;i++)if(env_set_hex(vars[i],stage.addr[i]))goto out;
    if(env_set("bootargs",args))goto out;
    if(pxe_setup_ctx(&ctx,cmdtp,lk_staged_file,&stage,true,NULL,false,false))goto out;
    label.name="LVGL native ARM64";
    label.kernel=label.kernel_label="/kernel";
    label.initrd="/initrd";label.fdt="/dtb";
    /* Preserve literal edited bootargs; upstream only macro-expands append
     * when label.append is non-NULL. */
    ret=label_boot(&ctx,&label);
    pxe_destroy_ctx(&ctx);
    /* booti may have disabled interrupts and changed the memory map. Never
     * continue booting in that state. The confirmation above explains reset. */
    puts("Native boot returned; restarting U-Boot.\n");
    mdelay(1000);
    run_command("reset",0);
out:
    if(changed)for(int i=0;i<4;i++)env_set(vars[i],old[i]);
    for(int i=0;i<4;i++)free(old[i]);
    lk_free(&raw);
    return ret;
}

static void lk_boot(struct cmd_tbl *cmdtp,struct lk_entry *e,const char *args)
{
    struct lk_buffer kernel={0},rd={0},dt={0},expanded={0};
    const char *error="Could not load kernel";
    char *old=NULL;
    const char *prior=env_get("bootargs");
    int changed=0;
    if(prior && !(old=strdup(prior))) goto out;
    if(lk_load(e->disk,e->part,FS_TYPE_EXT,e->config.kernel,128*LK_MIB,&kernel)) goto out;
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
    if(!pe) {
        ulong offset,runtime;
        void *raw=map_sysmem(kernel.addr,kernel.size);
        int ok=lk_raw(raw,kernel.size,&offset,&runtime);
        unmap_sysmem(raw);
        error="Unsupported image: expected ARM64 EFI or modern relocatable Linux Image";
        if(!ok)goto out;
    }
    error="Could not load matching initrd";
    if(lk_load(e->disk,e->part,FS_TYPE_EXT,e->config.initrd,192*LK_MIB,&rd)) goto out;
    error="Missing, ambiguous or incompatible versioned Beryllium DTB";
    if(lk_dtb(e,&dt)) goto out;
    if(!pe) {
        lk_native(cmdtp,&kernel,&rd,&dt,args);
        error="Native boot cancelled or returned; restart before retrying if boot was attempted.";
        goto out;
    }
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

static int lk_pxe_test(void)
{
    char fixture[]="default l0\nmenu title U-Boot menu\nlabel l0\n"
        "menu label Mobian test\nlinux /boot/vmlinuz-test\n"
        "initrd /boot/initrd.img-test\nfdtdir /usr/lib/linux-image-test/\n"
        "append root=UUID=test ro quiet\nlabel l1\nlinux /boot/vmlinuz-other\n"
        "initrd /boot/initrd.img-other\nappend root=UUID=test ro single\n";
    struct pxe_context ctx;
    struct pxe_menu *menu;
    struct pxe_label *label;
    struct lk_config_entry parsed;
    int count=0,ok=1;
    if(!lk_admit(fixture) || pxe_setup_ctx(&ctx,NULL,lk_no_include,NULL,true,NULL,false,false))
        return CMD_RET_FAILURE;
    menu=parse_pxefile(&ctx,map_to_sysmem(fixture));
    pxe_destroy_ctx(&ctx);
    if(!menu)return CMD_RET_FAILURE;
    if(!menu->default_label || strcmp(menu->default_label,"l0"))ok=0;
    list_for_each_entry(label,&menu->labels,list) {
        if(lk_import(&parsed,label->name,label->menu,label->kernel,label->initrd,
                     label->fdt,label->fdtdir,label->append))ok=0;
        else if(count==0 && (strcmp(parsed.fdtdir,"/usr/lib/linux-image-test") ||
                            strcmp(parsed.args,"root=UUID=test ro quiet")))ok=0;
        else if(count==1 && strcmp(parsed.args,"root=UUID=test ro single"))ok=0;
        count++;
    }
    destroy_pxe_menu(menu);
    printf("PXE parser self-test: %s (%d entries)\n",ok && count==2?"PASS":"FAIL",count);
    return ok && count==2 ? CMD_RET_SUCCESS : CMD_RET_FAILURE;
}

static int do_lvgl_kernels(struct cmd_tbl *cmdtp,int flag,int argc,char *const argv[])
{
    const char *titles[LK_MAX+1];
    if(argc==2)return !strcmp(argv[1],"test")?lk_pxe_test():CMD_RET_USAGE;
    lk_scan();
    if(!lk_count) {lk_notice(lk_bad_config?"No supported entries in extlinux.conf. Check kernel/initrd/append and unsupported directives.":"No matching vmlinuz/initrd pairs found in /boot.");goto out;}
    for(int i=0;i<lk_count;i++) titles[i]=lk_entries[i].title;
    titles[lk_count]="Back";
    for(;;) {
        int selected=lk_select("Linux kernels",titles,lk_count+1);
        if(selected<0 || selected>=lk_count) break;
        struct lk_entry *e=&lk_entries[selected];
        char args[CONFIG_SYS_CBSIZE+1];
        if(e->from_config) snprintf(args,sizeof(args),"%s",e->config.args);
        else snprintf(args,sizeof(args),"root=UUID=%s ro quiet splash logo.nologo",e->uuid);
        for(;;) {
            const char *const actions[]={"Boot kernel","Edit cmdline","Kernel details","Back"};
            int action=lk_select("Kernel options",actions,4);
            if(action<0 || action==3) break;
            if(action==0) lk_boot(cmdtp,e,args);
            if(action==1) shell_session_ex(SHELL_NORMAL,"Edit cmdline",NULL,args,NULL);
            if(action==2) {
                char info[CONFIG_SYS_CBSIZE+3*LK_PATH_MAX+200];
                snprintf(info,sizeof(info),"Kernel: %s\nSource: %s, SCSI %x:%x\nInitrd: %s\nDTB: %s\nArguments: %s",
                         e->config.kernel,e->from_config?"extlinux":"scan",e->disk->devnum,e->part,
                         e->config.initrd,e->config.fdt[0]?e->config.fdt:e->config.fdtdir[0]?e->config.fdtdir:"auto version-specific",args);
                lk_notice(info);
            }
        }
    }
out:
    shell_back_pending=1;
    return CMD_RET_SUCCESS;
}
U_BOOT_CMD(lvgl_kernels,2,0,do_lvgl_kernels,"Select Linux kernels or test PXE parser", "[test]");

