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
    int invalid, append_seen;
};
typedef void (*lk_config_emit)(void *, const struct lk_config_entry *);

static int lk_space(char c) { return c==' ' || c=='\t' || c=='\r'; }
static int lk_word(const char *a,const char *b)
{
    while (*a && *b) {
        char x=*a++,y=*b++;
        if(x>='A' && x<='Z') x+='a'-'A';
        if(y>='A' && y<='Z') y+='a'-'A';
        if(x!=y) return 0;
    }
    return !*a && !*b;
}
static int lk_copy(char *dst,unsigned int cap,const char *s)
{
    unsigned int n=0;
    while(s[n]) {
        unsigned char c=s[n];
        if(n>=cap-1 || (c<32 && c!='\t') || c==127) return -1;
        n++;
    }
    memcpy(dst,s,n+1);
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
static void lk_emit_entry(lk_config_emit emit,void *ctx,struct lk_config_entry *e)
{
    if(e->id[0] && !e->invalid && e->kernel[0] && e->initrd[0] &&
       e->args[0] && !(e->fdt[0] && e->fdtdir[0]))
        emit(ctx,e);
}
/* text is writable and terminated; reject embedded NUL at the caller. */
static int lk_parse(char *text,lk_config_emit emit,void *ctx,char *default_id)
{
    struct lk_config_entry e={0};
    char global_args[LK_ARGS_MAX]={0};
    int global_invalid=0;
    default_id[0]=0;
    while(*text) {
        char *line=text, *key,*v,*end;
        while(*text && *text!='\n') text++;
        if(*text) *text++=0;
        while(lk_space(*line)) line++;
        end=line+strlen(line);
        while(end>line && lk_space(end[-1])) *--end=0;
        if(!*line || *line=='#') continue;
        key=line;
        while(*line && !lk_space(*line)) line++;
        if(*line) *line++=0;
        while(lk_space(*line)) line++;
        v=line;
        if(lk_word(key,"label")) {
            lk_emit_entry(emit,ctx,&e);
            memset(&e,0,sizeof(e));
            e.invalid=global_invalid || !*v || lk_copy(e.id,sizeof(e.id),v);
            strcpy(e.args,global_args);
        } else if(lk_word(key,"default")) {
            if(lk_copy(default_id,64,v)) return -1;
        } else if(lk_word(key,"menu")) {
            char *sub=v;
            while(*v && !lk_space(*v)) v++;
            if(*v) *v++=0;
            while(lk_space(*v)) v++;
            if(e.id[0] && lk_word(sub,"label"))
                e.invalid |= lk_copy(e.title,sizeof(e.title),v)!=0;
            else if(e.id[0] && lk_word(sub,"default"))
                strcpy(default_id,e.id);
        } else if(lk_word(key,"append")) {
            if(e.id[0]) {
                if(e.append_seen || lk_copy(e.args,sizeof(e.args),v) || !strcmp(v,"-"))
                    e.invalid=1;
                e.append_seen=1;
            } else if(lk_copy(global_args,sizeof(global_args),v) || !strcmp(v,"-"))
                global_invalid=1;
        } else if(lk_word(key,"linux") || lk_word(key,"kernel") ||
                  lk_word(key,"initrd") || lk_word(key,"fdt") || lk_word(key,"devicetree") ||
                  lk_word(key,"fdtdir") || lk_word(key,"devicetreedir")) {
            char *dest;
            int dir=lk_word(key,"fdtdir") || lk_word(key,"devicetreedir");
            if(!e.id[0]) {global_invalid=1;continue;}
            if(lk_word(key,"linux") || lk_word(key,"kernel")) dest=e.kernel;
            else if(lk_word(key,"initrd")) dest=e.initrd;
            else if(dir) dest=e.fdtdir;
            else dest=e.fdt;
            if(dest[0] || lk_set_path(dest,v,dir)) e.invalid=1;
        } else if(lk_word(key,"timeout") || lk_word(key,"prompt")) {
            /* Interactive LVGL menu intentionally never auto-boots. */
        } else {
            /* Includes, overlays, localboot, etc. are not supported.
             * Reject their entry rather than boot with missing options. */
            if(e.id[0]) e.invalid=1; else global_invalid=1;
        }
    }
    lk_emit_entry(emit,ctx,&e);
    return global_invalid ? -1 : 0;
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
