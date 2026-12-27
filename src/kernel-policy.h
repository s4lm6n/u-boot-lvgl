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

/* Deliberately limited, read-only subset of Debian u-boot-menu output.
 * Absolute paths are on the filesystem containing extlinux.conf.
 * Do not expand variables, interpret scripts or silently ignore boot modifiers.
 */
#define LK_PATH_MAX 256
#define LK_ARGS_MAX 512
#define LK_LABEL_MAX 144
#define LK_CONF_MAX (64U*1024U)
struct lk_config_entry {
    char id[64], title[LK_LABEL_MAX];
    char kernel[LK_PATH_MAX], initrd[LK_PATH_MAX];
    char fdt[LK_PATH_MAX], fdtdir[LK_PATH_MAX];
    char args[LK_ARGS_MAX];
    
};

static int lk_copy(char *dst,unsigned int cap,const char *s)
{
    unsigned int n=0;
    while(s[n]) {
        unsigned char c=s[n];
        if(n>=cap-1 || (c<32 && c!='\t') || c==127) return -1;
        n++;
    }
    while(n && (s[n-1]==' ' || s[n-1]=='\t' || s[n-1]=='\r'))n--;
    memcpy(dst,s,n);dst[n]=0;
    return 0;
}
static int lk_path(const char *s)
{
    const char *p=s;
    if(*p!='/' || !p[1]) return 0;
    while(*p) {
        if(*p++!='/') return 0;
        const char *start=p;
        while(*p && *p!='/') {
            char c=*p++;
            if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||
                 (c>='0'&&c<='9')||c=='_'||c=='-'||c=='.'||c=='+'))
                return 0;
        }
        if(p==start || (p-start==1 && *start=='.') ||
           (p-start==2 && start[0]=='.' && start[1]=='.')) return 0;
    }
    return 1;
}
static int lk_set_path(char *out,const char *value,int dir)
{
    char tmp[LK_PATH_MAX];
    unsigned int n;
    if(lk_copy(tmp,sizeof(tmp),value)) return -1;
    n=strlen(tmp);
    if(dir && n>1 && tmp[n-1]=='/') tmp[n-1]=0;
    if(!lk_path(tmp)) return -1;
    return lk_copy(out,LK_PATH_MAX,tmp);
}
/* The upstream parser is authoritative. This is only an admission guard:
 * reject directives our local, interactive frontend cannot safely honour. */
static int lk_token(const char *s,unsigned int n,const char *word)
{
    unsigned int i;
    for(i=0;i<n && word[i];i++) {
        char a=s[i];if(a>='A' && a<='Z') a+='a'-'A';
        if(a!=word[i]) return 0;
    }
    return i==n && !word[i];
}
static int lk_ws(char c) {return c==' ' || c=='\t' || c=='\r';}
static int lk_admit(const char *p)
{
    const char *const keys[]={"default","timeout","prompt","label","linux","kernel",
        "initrd","fdt","devicetree","fdtdir","devicetreedir","append","title"};
    int in_label=0;
    while(*p) {
        const char *line=p,*end,*key;
        unsigned int n;
        while(*p && *p!='\n') p++;
        end=p;if(*p)p++;
        while(line<end && lk_ws(*line))line++;
        if(line==end || *line=='#')continue;
        key=line;while(line<end && !lk_ws(*line))line++;
        n=line-key;
        if(lk_token(key,n,"menu")) {
            while(line<end && lk_ws(*line))line++;
            key=line;while(line<end && !lk_ws(*line))line++;
            n=line-key;
            if(!lk_token(key,n,"title") && !lk_token(key,n,"label") &&
               !lk_token(key,n,"default"))return 0;
            continue;
        }
        unsigned int i;
        for(i=0;i<sizeof(keys)/sizeof(keys[0]);i++)
            if(lk_token(key,n,keys[i]))break;
        if(i==sizeof(keys)/sizeof(keys[0]))return 0;
        if(lk_token(key,n,"label"))in_label=1;
        if(lk_token(key,n,"append") && !in_label)return 0;
    }
    return 1;
}
static int lk_import(struct lk_config_entry *e,const char *id,const char *title,
                     const char *kernel,const char *initrd,const char *fdt,
                     const char *fdtdir,const char *args)
{
    memset(e,0,sizeof(*e));
    if(!id || !*id || !kernel || !initrd || !args || !*args || !strcmp(args,"-") ||
       (fdt && fdtdir) || lk_copy(e->id,sizeof(e->id),id) ||
       lk_copy(e->title,sizeof(e->title),title?title:"") ||
       lk_set_path(e->kernel,kernel,0) || lk_set_path(e->initrd,initrd,0) ||
       lk_copy(e->args,sizeof(e->args),args) ||
       (fdt && lk_set_path(e->fdt,fdt,0)) ||
       (fdtdir && lk_set_path(e->fdtdir,fdtdir,1)))return -1;
    return 0;
}
/* Modern relocatable little-endian Linux ARM64 Image header.
 * EFI zboot is classified separately before the raw path. */
static unsigned long long lk_le64(const unsigned char *p)
{
    return (unsigned long long)lk_le(p,4) | ((unsigned long long)lk_le(p+4,4)<<32);
}
static int lk_raw(const unsigned char *p,unsigned long n,
                  unsigned long *offset,unsigned long *runtime)
{
    unsigned long long off,size,flags;
    if(n<64 || lk_le(p+56,4)!=0x644d5241)return 0;
    off=lk_le64(p+8);size=lk_le64(p+16);flags=lk_le64(p+24);
    if((flags&1) || !(flags&8) || off>=2*1024*1024 ||
       size<n || size>128UL*1024*1024)return 0;
    *offset=off;*runtime=size;return 1;
}
static int lk_version_dtb(char *out,unsigned int cap,const char *dir,
                          const char *name)
{
    int n;
    if(dir && *dir) n=snprintf(out,cap,"%s/qcom/%s",dir,name);
    else return -1;
    return n<0 || (unsigned int)n>=cap ? -1 : 0;
}
#endif

