/* E2 pure C11 assertions. No Win32, file access, GUI or user-profile IO. */
#include "../contrast.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned checks;
#define CHECK(x) do { ++checks; if(!(x)){fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#x);exit(1);} } while(0)
static bool pix(E2Premul p,unsigned r,unsigned g,unsigned b,unsigned a) {
    return p.r==r&&p.g==g&&p.b==b&&p.a==a;
}
static bool rgb(E2Rgb p,unsigned r,unsigned g,unsigned b){return p.r==r&&p.g==g&&p.b==b;}
static bool near(double a,double b,double e){return fabs(a-b)<=e;}
static void records(void) {
    E2Record status=E2_KNOWN;E2Background x=e2_decode(NULL,0,&status);
    CHECK(status==E2_MISSING && x.darkness==50 && x.opacity==100);
    uint8_t buf[8];memset(buf,0xCA,sizeof buf);
    CHECK(e2_encode((E2Background){25,70},E2_MISSING,buf,sizeof buf));
    x=e2_decode(buf,sizeof buf,&status);CHECK(status==E2_KNOWN&&x.darkness==25&&x.opacity==70);
    uint8_t saved[8];memcpy(saved,buf,8);
    CHECK(!e2_encode((E2Background){101,0},E2_KNOWN,buf,8));CHECK(!memcmp(saved,buf,8));
    CHECK(!e2_encode((E2Background){0,101},E2_KNOWN,buf,8));CHECK(!memcmp(saved,buf,8));
    CHECK(!e2_encode((E2Background){0,0},E2_OPAQUE,buf,8));CHECK(!memcmp(saved,buf,8));
    CHECK(!e2_encode((E2Background){0,0},(E2Record)99,buf,8));CHECK(!memcmp(saved,buf,8));
    CHECK(!e2_encode((E2Background){0,0},E2_KNOWN,buf,7));CHECK(!memcmp(saved,buf,8));
    x=e2_decode(buf,7,&status);CHECK(status==E2_OPAQUE&&x.darkness==50&&x.opacity==100);
    buf[3]='2';x=e2_decode(buf,8,&status);CHECK(status==E2_OPAQUE);
    uint8_t future[8];memcpy(future,buf,8);
    CHECK(!e2_encode(x,status,buf,8));CHECK(!memcmp(future,buf,8));
    buf[3]='1';buf[6]=2;x=e2_decode(buf,8,&status);CHECK(status==E2_OPAQUE);
    buf[6]=0;buf[5]=255;x=e2_decode(buf,8,&status);CHECK(status==E2_OPAQUE);
    x=e2_decode(NULL,8,&status);CHECK(status==E2_OPAQUE);
    for(unsigned d=0;d<=100;d+=10)for(unsigned o=0;o<=100;o+=10){
        E2Background orig={d,o};
        CHECK(e2_encode(orig,E2_KNOWN,buf,sizeof buf));
        x=e2_decode(buf,8,&status);CHECK(status==E2_KNOWN&&x.darkness==d&&x.opacity==o);
    }
}
static void compositing(void) {
    E2Premul p,q,x;
    E2Straight s={255,128,64,128}, white={255,255,255,255},red={255,0,0,255};
    p=e2_premultiply(s);CHECK(pix(p,128,64,32,128));CHECK(e2_premul_valid(p));
    CHECK(e2_media_straight(s,(E2Background){50,50},&q));CHECK(pix(q,32,16,8,64));
    CHECK(e2_media_premul(p,(E2Background){50,50},&x));CHECK(pix(x,32,16,8,64));
    /* BGRA layout in native DIB byte order */
    CHECK(sizeof(E2Premul)==4 && ((const uint8_t*)&x)[0]==8 && ((const uint8_t*)&x)[2]==32 && ((const uint8_t*)&x)[3]==64);
    CHECK(e2_over(x,e2_opaque((E2Rgb){20,40,80}),&q));CHECK(pix(q,47,46,68,255));
    CHECK(e2_media_straight(white,e2_defaults(),&q));CHECK(pix(q,128,128,128,255));
    CHECK(e2_media_straight(white,(E2Background){0,50},&q));CHECK(pix(q,128,128,128,128));
    CHECK(e2_media_straight(white,(E2Background){50,50},&q));CHECK(pix(q,64,64,64,128));
    CHECK(e2_media_straight(white,(E2Background){100,50},&q));CHECK(pix(q,0,0,0,128));
    CHECK(e2_media_straight(white,(E2Background){100,100},&q));CHECK(pix(q,0,0,0,255));
    CHECK(e2_media_straight(white,(E2Background){0,0},&q));CHECK(pix(q,0,0,0,0));
    CHECK(e2_media_straight((E2Straight){250,150,70,0},e2_defaults(),&q));CHECK(pix(q,0,0,0,0));
    CHECK(e2_media_straight(red,e2_defaults(),&q));CHECK(pix(q,128,0,0,255));
    CHECK(e2_over(e2_opaque((E2Rgb){11,22,33}),q,&p));CHECK(pix(p,11,22,33,255));
    CHECK(e2_over((E2Premul){0},q,&x));CHECK(pix(x,q.r,q.g,q.b,q.a));
    CHECK(!e2_media_premul((E2Premul){100,20,0,10},e2_defaults(),&q));
    CHECK(pix(q,128,0,0,255));CHECK(!e2_media_straight(s,(E2Background){101,100},&q));
    CHECK(pix(q,128,0,0,255));CHECK(!e2_over((E2Premul){1,0,0,0},p,&q));CHECK(pix(q,128,0,0,255));
    E2Rgb actual={1,2,3};
    CHECK(!e2_display_rgb((E2Premul){0,0,0,128},&actual));CHECK(rgb(actual,1,2,3));
    CHECK(e2_display_rgb(q,&actual));CHECK(rgb(actual,128,0,0));
    const unsigned a[]={0,1,32,128,192,254,255};
    /* Invariants across actual source-alpha/9 settings/base/foreground.
       Foreground is composited afterwards and never darkened by E2. */
    for(size_t i=0;i<sizeof(a)/sizeof(a[0]);i++){
        E2Straight src={221,173,45,(uint8_t)a[i]};
        E2Premul orig=e2_premultiply(src);
        for(unsigned d=0;d<=100;d+=50)for(unsigned o=0;o<=100;o+=50){
            E2Background cf={d,o}; E2Premul media,y;
            CHECK(e2_media_straight(src,cf,&media));CHECK(e2_premul_valid(media));
            CHECK(e2_media_premul(orig,cf,&y));CHECK(pix(y,media.r,media.g,media.b,media.a));
            CHECK(media.a==(unsigned)round(src.a*o/100.));
            CHECK(media.r<=media.a&&media.g<=media.a&&media.b<=media.a);
            const E2Rgb bg[]={ {0,0,0},{255,255,255},{32,128,255} };
            for(unsigned j=0;j<3;j++){
                CHECK(e2_over(media,e2_opaque(bg[j]),&x));CHECK(x.a==255&&e2_premul_valid(x));
                E2Premul fg=e2_opaque((E2Rgb){9,231,110});
                CHECK(e2_over(fg,x,&p));CHECK(pix(p,9,231,110,255));
                if(o==0||src.a==0) CHECK(pix(x,bg[j].r,bg[j].g,bg[j].b,255));
                if(d==100) CHECK(media.r==0&&media.g==0&&media.b==0);
            }
        }
        unsigned lasta=0,lastr=0;
        for(unsigned o=0;o<=100;o++){
            CHECK(e2_media_premul(orig,(E2Background){40,o},&p));
            CHECK(p.a>=lasta&&p.r>=lastr);lasta=p.a;lastr=p.r;
        }
        unsigned prior=255;for(unsigned d=0;d<=100;d++){
            CHECK(e2_media_premul(orig,(E2Background){d,70},&p));
            CHECK(p.r<=prior&&p.a==(unsigned)round(src.a*.7));prior=p.r;
        }
    }
}
static void contrast(void) {
    E2Luma t;e2_init_luma(&t);E2Memo m={0};
    E2Rgb b=e2_black(),w=e2_white(),dark={40,46,61},bright={228,233,222},gray={128,128,128};
    CHECK(near(e2_y(&t,b),0,1e-10));CHECK(near(e2_y(&t,w),1,1e-10));
    CHECK(near(e2_y(&t,gray),.2158605,1e-6));
    CHECK(near(e2_y(&t,(E2Rgb){255,0,0}),.2126,1e-10));
    CHECK(near(e2_ratio(&t,b,w),21,1e-9));CHECK(near(e2_ratio(&t,b,b),1,1e-10));
    CHECK(near(e2_actual_ratio(&t,w,0,b),1,1e-10));
    CHECK(near(e2_actual_ratio(&t,w,255,b),21,1e-9));
    CHECK(near(e2_actual_ratio(&t,w,128,b),5.3172,.001));
    E2Choice c=e2_choose(&t,E2_SAMPLE_KNOWN,false,&dark,1,255,1,&m);
    CHECK(c.known&&!c.black&&!c.draw_halo&&rgb(c.core,255,255,255));
    CHECK(near(c.best_solid,13.56,.03));
    c=e2_choose(&t,E2_SAMPLE_KNOWN,false,&bright,1,255,1,&m);
    CHECK(c.black&&!c.draw_halo&&rgb(c.core,0,0,0));CHECK(near(c.best_solid,17.01,.03));
    /* A faint trail never turns into an opaque outline. */
    c=e2_choose(&t,E2_SAMPLE_KNOWN,true,&gray,1,128,2,&m);
    CHECK(c.black&&c.worst_actual<3&&c.draw_halo);CHECK(e2_halo_pixel(c,128));
    CHECK(!e2_halo_pixel(c,127));CHECK(!e2_halo_pixel(c,0));
    c=e2_choose(&t,E2_SAMPLE_KNOWN,true,&gray,1,0,2,&m);
    CHECK(!c.draw_halo&&near(c.worst_actual,1,1e-10));
    E2Rgb mixed[]={b,gray,w};
    c=e2_choose(&t,E2_SAMPLE_KNOWN,true,mixed,3,255,3,&m);
    CHECK(c.known&&c.black&&c.draw_halo&&near(c.worst_solid,1,1e-10));
    CHECK(c.worst_dual_actual>=4.5);CHECK(rgb(c.halo,255,255,255));
    c=e2_choose(&t,E2_UNKNOWN,false,NULL,0,255,4,&m);
    CHECK(!c.known&&!c.black&&c.draw_halo&&c.worst_solid==0&&c.worst_actual==0&&!m.valid);
    c=e2_choose(&t,E2_UNKNOWN,true,NULL,0,255,5,&m);
    CHECK(!c.known&&c.black&&rgb(c.halo,255,255,255)&&c.draw_halo);
    c=e2_choose(&t,E2_UNKNOWN,true,NULL,0,64,5,&m);CHECK(!c.draw_halo);
    c=e2_choose(&t,E2_SAMPLE_KNOWN,false,NULL,0,255,5,&m);CHECK(!c.known&&c.draw_halo);
    c=e2_choose(&t,E2_SAMPLE_KNOWN,true,&gray,E2_MAX_SAMPLES+1,255,5,&m);CHECK(!c.known);
    c=e2_choose(&t,E2_THEME_ONLY,false,NULL,0,255,6,&m);
    CHECK(c.known&&!c.black&&!c.draw_halo&&rgb(c.core,239,241,246));
    c=e2_choose(&t,E2_THEME_ONLY,true,NULL,0,255,7,&m);
    CHECK(c.known&&c.black&&!c.draw_halo&&rgb(c.core,26,32,44));
    /* Hysteresis at near-equal contrast; immediate strong change, reset on epoch. */
    E2Rgb lo={117,117,117},hi={118,118,118};
    c=e2_choose(&t,E2_SAMPLE_KNOWN,false,&lo,1,255,8,&m);CHECK(!c.black&&!c.held);
    c=e2_choose(&t,E2_SAMPLE_KNOWN,false,&hi,1,255,8,&m);CHECK(!c.black&&c.held);
    c=e2_choose(&t,E2_SAMPLE_KNOWN,false,&hi,1,255,9,&m);CHECK(c.black&&!c.held);
    c=e2_choose(&t,E2_SAMPLE_KNOWN,false,&lo,1,255,9,&m);CHECK(c.black&&c.held);
    c=e2_choose(&t,E2_SAMPLE_KNOWN,false,&dark,1,255,9,&m);CHECK(!c.black&&!c.held);
    c=e2_choose(&t,E2_SAMPLE_KNOWN,false,&bright,1,255,9,&m);CHECK(c.black&&!c.held);
    /* Real computed composite, rather than original decoded pixel. */
    E2Premul p,q;E2Rgb display;
    CHECK(e2_media_straight((E2Straight){255,255,255,255},(E2Background){75,100},&p));
    CHECK(e2_over(p,e2_opaque(w),&q));CHECK(e2_display_rgb(q,&display)&&rgb(display,64,64,64));
    c=e2_choose(&t,E2_SAMPLE_KNOWN,true,&display,1,255,10,&m);CHECK(!c.black);
    CHECK(e2_media_straight((E2Straight){255,255,255,255},(E2Background){75,0},&p));
    CHECK(e2_over(p,e2_opaque(w),&q));CHECK(e2_display_rgb(q,&display)&&rgb(display,255,255,255));
    c=e2_choose(&t,E2_SAMPLE_KNOWN,true,&display,1,255,11,&m);CHECK(c.black);
    for(unsigned v=0;v<256;v++){
        E2Rgb col={(uint8_t)v,(uint8_t)v,(uint8_t)v};m.valid=false;
        c=e2_choose(&t,E2_SAMPLE_KNOWN,false,&col,1,255,12,&m);
        double expect=fmax(e2_ratio(&t,b,col),e2_ratio(&t,w,col));
        CHECK(near(c.worst_solid,expect,1e-9));CHECK(c.worst_solid>=4.5);
        CHECK(!c.held&&!c.draw_halo);
    }
    printf("examples: dark=%.3f:1, bright=%.3f:1, 50%% encoded white Y=%.6f; mid transition held then reset\n",
       e2_ratio(&t,w,dark),e2_ratio(&t,b,bright),e2_y(&t,gray));
}
int main(void){ records();compositing();contrast();printf("E2 pure background/Mono checks: %u PASS\n",checks);return 0; }
