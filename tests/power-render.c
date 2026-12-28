// SPDX-License-Identifier: MIT
#include <stdio.h>
#include <assert.h>
#include "../src/demo.h"
enum { W=1080,H=2246 };
static unsigned int fb[W*H];
static void pixel(void *ctx,int x,int y,unsigned int rgb)
{
    assert(x>=0 && x<W && y>=0 && y<H);
    fb[y*W+x]=rgb;
}
int main(int argc,char **argv){
    assert(argc==3);
    for(int i=0;i<2;i++){
        if(i==1){
            assert(!phone_panel(W,H,"Brightness","65%","Volume adjusts   |   Power returns",65,1,pixel,NULL));
            for(int j=0;j<3;j++){
                struct ui_rect r=phone_control(W,H,j);
                assert(ui_contains(r,r.x+r.w/2,r.y+r.h/2));
                assert(fb[(r.y+r.h/2)*W+r.x+r.w/8]!=0);
            }
        }else assert(!phone_power_render(W,H,"Poco F1","U-Boot","Starting boot manager",100,pixel,NULL));
        assert(fb[0]==0x000000);
        FILE *f=fopen(argv[i+1],"wb");assert(f);
        fprintf(f,"P6\n%d %d\n255\n",W,H);
        for(int j=0;j<W*H;j++){fputc(fb[j]>>16,f);fputc(fb[j]>>8,f);fputc(fb[j],f);}
        assert(!fclose(f));
    }
    puts("PASS: splash and brightness LVGL framebuffer rendering");
}
