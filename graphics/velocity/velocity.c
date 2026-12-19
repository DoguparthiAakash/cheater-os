/* SPDX-License-Identifier: Apache-2.0 */
#include "velocity.h"

typedef struct { int w, h; const unsigned char *pixels, *advance; } Font;
#include "font-atlas.h"

typedef struct { int x, y, w, h; } Rect;
typedef struct { uint32_t panel, sidebar, card, text, muted, line, accent, accent_text, selected; } Theme;
static int min(int a,int b) { return a < b ? a : b; }
static int max(int a,int b) { return a > b ? a : b; }
static int clamp(int a,int lo,int hi) { return min(max(a,lo),hi); }
static VPixel pixel(uint32_t rgb) { return (VPixel){rgb & 255, (rgb >> 8) & 255, (rgb >> 16) & 255, 0}; }
static int valid(const VCanvas *c) { return c && c->pixels && c->width > 0 && c->height > 0 && c->width <= 4096 && c->height <= 2160 && c->stride >= c->width; }

void velocity_rect(VCanvas *c, int x, int y, int w, int h, uint32_t rgb) {
    if (!valid(c) || w <= 0 || h <= 0) return;
    int l = clamp(x,0,c->width), t = clamp(y,0,c->height);
    int r = (int) ((int64_t)x+w > c->width ? c->width : max(0, (int)((int64_t)x+w)));
    int b = (int) ((int64_t)y+h > c->height ? c->height : max(0, (int)((int64_t)y+h)));
    VPixel p = pixel(rgb);
    for (int j=t;j<b;j++) for (int i=l;i<r;i++) c->pixels[(size_t)j*c->stride+i]=p;
}
static void blend(VCanvas *c,int x,int y,uint32_t rgb,unsigned a) {
    if ((unsigned)x >= (unsigned)c->width || (unsigned)y >= (unsigned)c->height || !a) return;
    VPixel *d=&c->pixels[(size_t)y*c->stride+x], p=pixel(rgb);
    d->r=(uint8_t)((p.r*a+d->r*(255-a)+127)/255);
    d->g=(uint8_t)((p.g*a+d->g*(255-a)+127)/255);
    d->b=(uint8_t)((p.b*a+d->b*(255-a)+127)/255);
}
static void rounded(VCanvas *c,Rect r,int radius,uint32_t color) {
    radius=min(radius,min(r.w,r.h)/2);
    if (radius <= 0) { velocity_rect(c,r.x,r.y,r.w,r.h,color); return; }
    for (int y=0;y<r.h;y++) {
        int inset=0, dy=y<radius?radius-y-1:y>=r.h-radius?y-(r.h-radius):0;
        while (inset<radius && (radius-inset-1)*(radius-inset-1)+dy*dy>radius*radius) inset++;
        velocity_rect(c,r.x+inset,r.y+y,r.w-2*inset,1,color);
    }
}
static int text_width(const Font *f,const char *s) {
    int n=0; while (*s) { unsigned a=(unsigned char)*s++; if (a<32 || a>126) a='?'; n+=f->advance[a-32]; } return n;
}
static void text(VCanvas *c,int x,int y,const Font *f,uint32_t color,const char *s) {
    while (*s) {
        unsigned a=(unsigned char)*s++; if (a<32 || a>126) a='?'; a-=32;
        const unsigned char *p=f->pixels+(size_t)a*f->w*f->h;
        for(int j=0;j<f->h;j++) for(int i=0;i<f->w;i++) blend(c,x+i,y+j,color,p[j*f->w+i]);
        x+=f->advance[a];
    }
}
static void right_text(VCanvas *c,int x,int y,const Font *f,uint32_t color,const char *s) { text(c,x-text_width(f,s),y,f,color,s); }
static void append(char *out, size_t cap, size_t *n, const char *s) {
    while (*s && *n+1<cap) out[(*n)++]=*s++;
    out[*n]=0;
}
static void number(char *out,size_t cap,size_t *n,unsigned value) {
    char buf[10];int i=0;do {buf[i++]=(char)('0'+value%10);value/=10;}while(value&&i<10);
    while(i&&*n+1<cap)out[(*n)++]=buf[--i];
    out[*n]=0;
}
static Rect window(int w,int h) {
    int margin=w>=900?40:16; return (Rect){margin,68,w-2*margin,h-116};
}
static int rail_width(int width) { return width>=900?218:158; }
static Rect nav_rect(Rect w,int rail,int index) { return (Rect){w.x+12,w.y+67+index*42,rail-24,36}; }
static Rect action_rect(Rect w,int rail) { return (Rect){w.x+rail+24,w.y+w.h-64,w.w-rail-48,38}; }
static int hit(Rect r,int x,int y) {return x>=r.x&&y>=r.y&&x<r.x+r.w&&y<r.y+r.h;}
static const char *const names[]={"Overview", "System", "Appearance", "Session"};
static const char *const shortcuts[]={"1", "2", "3", "4"};
static const Theme dark={0x151f2a,0x101923,0x202e3b,0xf3f6fb,0xb1c1d0,0x344557,0xf6aa73,0x1b2027,0x334658};
static const Theme light={0xf7f9fc,0xe5edf4,0xffffff,0x172a3c,0x50667b,0xcbd8e3,0xa84919,0xffffff,0xd4e1ed};

void velocity_init(VState *s,int width,int height,unsigned major,unsigned minor,int pointer) {
    *s=(VState){.page=V_HOME,.cursor_x=width/2,.cursor_y=height/2,.pointer_present=pointer,
        .display_width=width,.display_height=height,.firmware_major=major,.firmware_minor=minor};
}
void velocity_key(VState *s,VKey key) {
    if(key==V_PREV)s->page=(VPage)((s->page+V_PAGE_COUNT-1)%V_PAGE_COUNT);
    else if(key==V_NEXT)s->page=(VPage)((s->page+1)%V_PAGE_COUNT);
    else if(key==V_THEME)s->light=!s->light;
    else if(key==V_EXIT)s->leave=1;
    else if(key==V_SELECT) { if(s->page==V_APPEARANCE)s->light=!s->light; else if(s->page==V_SESSION)s->leave=1; }
}
void velocity_click(VState *s,int x,int y) {
    Rect w=window(s->display_width,s->display_height); int rail=rail_width(s->display_width);
    for(int i=0;i<V_PAGE_COUNT;i++) if(hit(nav_rect(w,rail,i),x,y)) {s->page=(VPage)i;return;}
    if(hit(action_rect(w,rail),x,y))velocity_key(s,V_SELECT);
}
static void line(VCanvas *c,int x,int y,int width,uint32_t col) { velocity_rect(c,x,y,width,1,col); }
static void badge(VCanvas *c,int x,int y,const char *label,Theme t) {
    int w=text_width(&font_14,label)+24;
    rounded(c,(Rect){x,y,w,27},13,t.selected);text(c,x+12,y+3,&font_14,t.text,label);
}
static void info_row(VCanvas *c,int x,int y,int w,const char *label,const char *value,Theme t) {
    text(c,x,y,&font_14,t.muted,label);
    right_text(c,x+w,y,&font_14,t.text,value);
    line(c,x,y+26,w,t.line);
}
static void cursor(VCanvas *c,int x,int y) {
    for(int j=0;j<17;j++) for(int i=0;i<=j/2 && i<10;i++) blend(c,x+i,y+j,(i==0||i==j/2||j==16)?0x182635:0xffffff,255);
    velocity_rect(c,x+4,y+11,3,8,0xffffff);
}
void velocity_render(VCanvas *c,const VState *s) {
    if (!valid(c)||c->width<640||c->height<480) return;
    Theme t=s->light?light:dark;
    /* Original, low-frequency wallpaper: software gradient and copper horizon. */
    for(int y=0;y<c->height;y++) {
        unsigned q=(unsigned)y*255u/(unsigned)c->height;
        uint32_t col=s->light?((0xc8-q/10)<<16)|((0xe0-q/12)<<8)|(0xec-q/14):((0x0c+q/16)<<16)|((0x19+q/11)<<8)|(0x29+q/9);
        velocity_rect(c,0,y,c->width,1,col);
    }
    int horizon=c->height-44;
    for(int y=0;y<22;y++) velocity_rect(c,c->width/2-y*9,horizon+y,c->width/2+y*9,1,0x895a46);
    velocity_rect(c,0,0,c->width,46,0x101923);
    rounded(c,(Rect){18,11,25,25},6,0xf6aa73);
    velocity_rect(c,24,18,12,3,0x172535);velocity_rect(c,26,23,9,3,0x172535);velocity_rect(c,28,28,5,2,0x172535);
    text(c,52,9,&font_18,0xf3f6fb,"Velocity");
    text(c,154,13,&font_14,0xb1c1d0,"Cheater OS");
    right_text(c,c->width-20,12,&font_14,0xf6aa73,"UEFI WORKSPACE");

    Rect w=window(c->width,c->height);int rail=rail_width(c->width);
    rounded(c,(Rect){w.x+3,w.y+7,w.w,w.h},17,0x0a1119);
    rounded(c,w,17,t.panel);
    rounded(c,(Rect){w.x,w.y,rail,w.h},17,t.sidebar);
    velocity_rect(c,w.x+rail-16,w.y,16,w.h,t.sidebar);
    velocity_rect(c,w.x+rail,w.y+14,1,w.h-28,t.line);
    text(c,w.x+20,w.y+16,&font_18,t.text,"Workspace");
    for(int i=0;i<V_PAGE_COUNT;i++) {
        Rect n=nav_rect(w,rail,i);
        if(i==(int)s->page)rounded(c,n,7,t.selected);
        rounded(c,(Rect){n.x+8,n.y+10,15,15},4,i==(int)s->page?t.accent:t.line);
        text(c,n.x+32,n.y+7,&font_14,t.text,names[i]);
        right_text(c,n.x+n.w-8,n.y+7,&font_14,t.muted,shortcuts[i]);
    }
    text(c,w.x+20,w.y+w.h-42,&font_14,t.muted,"Firmware preview");
    int x=w.x+rail+24,y=w.y+20,width=w.w-rail-48;
    char value[48];size_t n=0;
    text(c,x,y,&font_30,t.text,names[s->page]);
    switch(s->page) {
    case V_HOME:
        text(c,x,y+45,&font_14,t.muted,"Native graphics before kernel startup.");
        badge(c,x,y+80,"GOP display active",t);
        rounded(c,(Rect){x,y+122,width,114},12,t.card);
        text(c,x+15,y+135,&font_18,t.text,"Welcome to Velocity");
        text(c,x+15,y+169,&font_14,t.muted,"Explore your display and switch themes.");
        text(c,x+15,y+192,&font_14,t.muted,"No disks or network are accessed.");
        break;
    case V_SYSTEM:
        text(c,x,y+45,&font_14,t.muted,"Live firmware and display information.");
        rounded(c,(Rect){x,y+80,width,166},12,t.card);
        number(value,sizeof(value),&n,(unsigned)s->display_width);append(value,sizeof(value),&n," x ");number(value,sizeof(value),&n,(unsigned)s->display_height);
        info_row(c,x+14,y+92,width-28,"Display",value,t);
        n=0;number(value,sizeof(value),&n,s->firmware_major);append(value,sizeof(value),&n,".");number(value,sizeof(value),&n,s->firmware_minor);
        info_row(c,x+14,y+127,width-28,"UEFI revision",value,t);
        info_row(c,x+14,y+162,width-28,"Pointer",s->pointer_present?"Detected":"Keyboard only",t);
        info_row(c,x+14,y+197,width-28,"Kernel", "Not loaded",t);
        break;
    case V_APPEARANCE:
        text(c,x,y+45,&font_14,t.muted,"Choose a comfortable workspace theme.");
        rounded(c,(Rect){x,y+80,width,113},12,t.card);
        text(c,x+14,y+95,&font_18,t.text,s->light?"Daylight":"Midnight");
        for(int i=0;i<3;i++)rounded(c,(Rect){x+14+i*64,y+132,54,42},8,i==0?t.sidebar:i==1?t.selected:t.accent);
        break;
    case V_SESSION:
        text(c,x,y+45,&font_14,t.muted,"Return control to your firmware.");
        rounded(c,(Rect){x,y+80,width,113},12,t.card);
        text(c,x+14,y+95,&font_18,t.text,"End preview");
        text(c,x+14,y+127,&font_14,t.muted,"No system changes are saved.");
        break;
    default:break;
    }
    if(s->page==V_APPEARANCE||s->page==V_SESSION) {
        Rect a=action_rect(w,rail); rounded(c,a,8,t.accent);
        text(c,a.x+14,a.y+7,&font_14,t.accent_text,s->page==V_APPEARANCE?"Switch theme  [Enter]":"Return to firmware  [Enter]");
    }
    velocity_rect(c,0,c->height-38,c->width,38,0x101923);
    text(c,18,c->height-32,&font_14,0xf3f6fb,"1-4 Navigate    Tab Next    T Theme    Esc Exit");
    right_text(c,c->width-18,c->height-32,&font_14,0xb1c1d0,"Development build");
    if(s->pointer_present)cursor(c,s->cursor_x,s->cursor_y);
}
