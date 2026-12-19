/* SPDX-License-Identifier: Apache-2.0 */
#include "velocity.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned rgb(VPixel p) {return ((unsigned)p.r<<16)|((unsigned)p.g<<8)|p.b;}
static void write_ppm(const char *path,const VCanvas *c) {
    FILE *f=fopen(path,"wb");assert(f);
    fprintf(f,"P6\n%d %d\n255\n",c->width,c->height);
    for(int y=0;y<c->height;y++)for(int x=0;x<c->width;x++) {
        VPixel p=c->pixels[(size_t)y*c->stride+x];unsigned char b[]={p.r,p.g,p.b};assert(fwrite(b,1,3,f)==3);
    }
    assert(fclose(f)==0);
}
int main(int argc,char **argv) {
    const int sizes[][2]={{640,480},{800,600},{1024,768},{1920,1200}};
    for(size_t i=0;i<sizeof(sizes)/sizeof(sizes[0]);i++) {
        int w=sizes[i][0],h=sizes[i][1],stride=w+13;
        VPixel *pixels=calloc((size_t)stride*h,sizeof(*pixels));assert(pixels);
        VCanvas c={pixels,w,h,stride};VState state;velocity_init(&state,w,h,2,100,1);
        velocity_render(&c,&state);
        assert(rgb(pixels[20])==0x101923);
        for(int y=0;y<h;y++)for(int x=w;x<stride;x++)assert(rgb(pixels[(size_t)y*stride+x])==0);
        velocity_rect(&c,-7,-7,10,10,0x123456);assert(rgb(pixels[0])==0x123456);
        velocity_key(&state,V_NEXT);assert(state.page==V_SYSTEM);velocity_render(&c,&state);
        velocity_key(&state,V_NEXT);assert(state.page==V_APPEARANCE);velocity_key(&state,V_SELECT);assert(state.light);velocity_render(&c,&state);
        if(argc>1&&w==1024)write_ppm(argv[1],&c);
        velocity_key(&state,V_PREV);assert(state.page==V_SYSTEM);
        velocity_click(&state,w>=900?64:40,68+67+3*42+8);assert(state.page==V_SESSION);
        velocity_key(&state,V_SELECT);assert(state.leave);
        free(pixels);
    }
    puts("Velocity renderer, clipping and input state passed on four resolutions.");return 0;
}
