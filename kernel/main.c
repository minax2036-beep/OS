#include <stddef.h>
#include <stdint.h>
#include "limine.h"

__attribute__((used, section(".limine_requests")))
static volatile uint64_t base_revision[] = LIMINE_BASE_REVISION(6);
__attribute__((used, section(".limine_requests")))
static volatile struct limine_framebuffer_request framebuffer_request = {
    .id = LIMINE_FRAMEBUFFER_REQUEST_ID, .revision = 0
};
__attribute__((used, section(".limine_requests_start")))
static volatile uint64_t request_start[] = LIMINE_REQUESTS_START_MARKER;
__attribute__((used, section(".limine_requests_end")))
static volatile uint64_t request_end[] = LIMINE_REQUESTS_END_MARKER;

#define KEYBOARD_DATA 0x60
#define KEYBOARD_STATUS 0x64
#define KEYBOARD_OUTPUT_FULL 0x01
#define KEY_ESC 0x01
#define KEY_ENTER 0x1c
#define KEY_BACKSPACE 0x0e
#define KEY_F1 0x3b
#define KEY_F2 0x3c
#define KEY_F3 0x3d

typedef struct { uint8_t r, g, b; } colour_t;
static struct limine_framebuffer *screen;
static uint32_t colours[8];
static uint64_t screen_w, screen_h;
static int locked = 1;
static int start_open = 0;
static int active_app = 0; /* 0 desktop, 1 settings, 2 files, 3 notepad */
static char note[256];
static size_t note_len = 0;

static inline uint8_t inb(uint16_t port) {
    uint8_t value;
    __asm__ volatile ("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}
static inline void outb(uint16_t port, uint8_t value) {
    __asm__ volatile ("outb %0, %1" : : "a"(value), "Nd"(port));
}
static void halt_forever(void) {
    for (;;) __asm__ volatile ("cli; hlt" ::: "memory");
}
static uint32_t channel(uint8_t v, uint8_t bits, uint8_t shift) {
    if (!bits) return 0;
    uint64_t max = (1ULL << bits) - 1;
    return (uint32_t)(((uint64_t)v * max / 255) << shift);
}
static uint32_t rgb(uint8_t r, uint8_t g, uint8_t b) {
    return channel(r, screen->red_mask_size, screen->red_mask_shift)
         | channel(g, screen->green_mask_size, screen->green_mask_shift)
         | channel(b, screen->blue_mask_size, screen->blue_mask_shift);
}
static void pixel(uint64_t x, uint64_t y, uint32_t c) {
    if (x >= screen_w || y >= screen_h) return;
    volatile uint32_t *p = (volatile uint32_t *)screen->address;
    p[y * (screen->pitch / 4) + x] = c;
}
static void rect(uint64_t x, uint64_t y, uint64_t w, uint64_t h, uint32_t c) {
    if (x >= screen_w || y >= screen_h) return;
    if (w > screen_w - x) w = screen_w - x;
    if (h > screen_h - y) h = screen_h - y;
    for (uint64_t yy = y; yy < y + h; ++yy)
        for (uint64_t xx = x; xx < x + w; ++xx) pixel(xx, yy, c);
}

/* Compact 5x7 font. Lowercase is rendered as uppercase for this first GUI. */
static const uint8_t *glyph(char c) {
    static const uint8_t blank[7]={0,0,0,0,0,0,0};
    static const uint8_t A[7]={14,17,17,31,17,17,17}, B[7]={30,17,17,30,17,17,30};
    static const uint8_t C[7]={14,17,16,16,16,17,14}, D[7]={30,17,17,17,17,17,30};
    static const uint8_t E[7]={31,16,16,30,16,16,31}, F[7]={31,16,16,30,16,16,16};
    static const uint8_t G[7]={14,17,16,23,17,17,15}, H[7]={17,17,17,31,17,17,17};
    static const uint8_t I[7]={31,4,4,4,4,4,31}, J[7]={7,2,2,2,18,18,12};
    static const uint8_t K[7]={17,18,20,24,20,18,17}, L[7]={16,16,16,16,16,16,31};
    static const uint8_t M[7]={17,27,21,21,17,17,17}, N[7]={17,25,21,19,17,17,17};
    static const uint8_t O[7]={14,17,17,17,17,17,14}, P[7]={30,17,17,30,16,16,16};
    static const uint8_t Q[7]={14,17,17,17,21,18,13}, R[7]={30,17,17,30,20,18,17};
    static const uint8_t S[7]={15,16,16,14,1,1,30}, T[7]={31,4,4,4,4,4,4};
    static const uint8_t U[7]={17,17,17,17,17,17,14}, V[7]={17,17,17,17,17,10,4};
    static const uint8_t W[7]={17,17,17,21,21,21,10}, X[7]={17,17,10,4,10,17,17};
    static const uint8_t Y[7]={17,17,10,4,4,4,4}, Z[7]={31,1,2,4,8,16,31};
    static const uint8_t n0[7]={14,17,19,21,25,17,14}, n1[7]={4,12,4,4,4,4,14};
    static const uint8_t n2[7]={14,17,1,2,4,8,31}, n3[7]={30,1,1,14,1,1,30};
    static const uint8_t n4[7]={2,6,10,18,31,2,2}, n5[7]={31,16,16,30,1,1,30};
    static const uint8_t n6[7]={14,16,16,30,17,17,14}, n7[7]={31,1,2,4,8,8,8};
    static const uint8_t n8[7]={14,17,17,14,17,17,14}, n9[7]={14,17,17,15,1,1,14};
    static const uint8_t dash[7]={0,0,0,31,0,0,0}, dot[7]={0,0,0,0,0,12,12};
    static const uint8_t colon[7]={0,12,12,0,12,12,0}, slash[7]={1,2,2,4,8,8,16};
    static const uint8_t question[7]={14,17,1,2,4,0,4}, exclaim[7]={4,4,4,4,4,0,4};
    static const uint8_t equal[7]={0,31,0,31,0,0,0}, plus[7]={0,4,4,31,4,4,0};
    static const uint8_t underscore[7]={0,0,0,0,0,0,31};
    switch (c) {
        case 'A':case 'a':return A;case 'B':case 'b':return B;case 'C':case 'c':return C;
        case 'D':case 'd':return D;case 'E':case 'e':return E;case 'F':case 'f':return F;
        case 'G':case 'g':return G;case 'H':case 'h':return H;case 'I':case 'i':return I;
        case 'J':case 'j':return J;case 'K':case 'k':return K;case 'L':case 'l':return L;
        case 'M':case 'm':return M;case 'N':case 'n':return N;case 'O':case 'o':return O;
        case 'P':case 'p':return P;case 'Q':case 'q':return Q;case 'R':case 'r':return R;
        case 'S':case 's':return S;case 'T':case 't':return T;case 'U':case 'u':return U;
        case 'V':case 'v':return V;case 'W':case 'w':return W;case 'X':case 'x':return X;
        case 'Y':case 'y':return Y;case 'Z':case 'z':return Z;
        case '0':return n0;case '1':return n1;case '2':return n2;case '3':return n3;
        case '4':return n4;case '5':return n5;case '6':return n6;case '7':return n7;
        case '8':return n8;case '9':return n9;case '-':return dash;case '.':return dot;
        case ':':return colon;case '/':return slash;case '?':return question;
        case '!':return exclaim;case '=':return equal;case '+':return plus;case '_':return underscore;
        default:return blank;
    }
}
static void text_draw(int x, int y, const char *s, uint32_t c, int scale) {
    for (; *s; ++s) {
        const uint8_t *g = glyph(*s);
        for (int yy=0; yy<7; ++yy)
            for (int xx=0; xx<5; ++xx)
                if (g[yy] & (1U << (4-xx)))
                    rect((uint64_t)(x+xx*scale),(uint64_t)(y+yy*scale),
                         (uint64_t)scale,(uint64_t)scale,c);
        x += 6*scale;
    }
}
static void panel(uint64_t x,uint64_t y,uint64_t w,uint64_t h) {
    rect(x+5,y+5,w,h,rgb(3,7,14));
    rect(x,y,w,h,rgb(25,39,59));
    rect(x,y,w,2,rgb(75,205,220));
}
static void draw_lock(void) {
    rect(0,0,screen_w,screen_h,rgb(9,18,34));
    rect(0,0,screen_w,screen_h/2,rgb(15,35,58));
    text_draw((int)(screen_w/2-105), (int)(screen_h/3), "MINA OS", rgb(239,245,255), 7);
    text_draw((int)(screen_w/2-108), (int)(screen_h/2+25), "WELCOME BACK", rgb(100,220,230), 3);
    rect(screen_w/2-110,screen_h/2+75,220,42,rgb(30,52,75));
    text_draw((int)(screen_w/2-88),(int)(screen_h/2+88),"PRESS ENTER",rgb(240,245,255),2);
    text_draw((int)(screen_w/2-78),(int)(screen_h-48),"MINA OS  /  LOCK SCREEN",rgb(130,160,185),1);
}
static void draw_taskbar(void) {
    rect(0,screen_h-48,screen_w,48,rgb(13,22,36));
    rect(0,screen_h-48,screen_w,1,rgb(65,100,130));
    rect(12,screen_h-39,34,30,rgb(34,111,145));
    text_draw(22,(int)screen_h-32,"M",rgb(255,255,255),2);
    text_draw(62,(int)screen_h-31,"START",rgb(225,235,248),2);
    if (active_app) {
        rect(150,screen_h-39,120,30,rgb(31,58,78));
        const char *name = active_app==1?"SETTINGS":active_app==2?"FILES":"NOTEPAD";
        text_draw(160,(int)screen_h-31,name,rgb(110,225,235),2);
    }
    text_draw((int)screen_w-115,(int)screen_h-31,"MINA OS",rgb(180,200,220),1);
}
static void draw_start(void) {
    uint64_t y=screen_h-48-260;
    panel(18,y,300,248);
    text_draw(38,(int)y+20,"MINA OS",rgb(240,245,255),3);
    text_draw(38,(int)y+72,"F1  SETTINGS",rgb(110,225,235),2);
    text_draw(38,(int)y+112,"F2  FILES",rgb(110,225,235),2);
    text_draw(38,(int)y+152,"F3  NOTEPAD",rgb(110,225,235),2);
    text_draw(38,(int)y+205,"ESC  CLOSE",rgb(180,195,215),1);
}
static void draw_window(void) {
    uint64_t x=screen_w/2-220, y=screen_h/2-145;
    panel(x,y,440,270);
    rect(x,y+34,440,1,rgb(55,83,110));
    if (active_app==1) {
        text_draw((int)x+20,(int)y+15,"SETTINGS",rgb(245,248,255),2);
        text_draw((int)x+24,(int)y+70,"PERSONALIZATION",rgb(105,225,235),2);
        text_draw((int)x+24,(int)y+110,"THEME  DARK",rgb(230,238,248),2);
        text_draw((int)x+24,(int)y+150,"DISPLAY  AUTO",rgb(230,238,248),2);
        text_draw((int)x+24,(int)y+205,"ESC  BACK TO DESKTOP",rgb(160,185,210),1);
    } else if (active_app==2) {
        text_draw((int)x+20,(int)y+15,"FILE EXPLORER",rgb(245,248,255),2);
        text_draw((int)x+24,(int)y+70,"THIS PC",rgb(105,225,235),2);
        text_draw((int)x+24,(int)y+110,"SYSTEM DRIVE  /",rgb(230,238,248),2);
        text_draw((int)x+24,(int)y+150,"NO DISK VOLUME FOUND",rgb(180,195,215),1);
        text_draw((int)x+24,(int)y+205,"ESC  CLOSE WINDOW",rgb(160,185,210),1);
    } else if (active_app==3) {
        text_draw((int)x+20,(int)y+15,"NOTEPAD",rgb(245,248,255),2);
        text_draw((int)x+24,(int)y+62,"TYPE TO WRITE",rgb(105,225,235),1);
        for (size_t i=0;i<note_len;i+=48) {
            char line[49]; size_t n=note_len-i; if(n>48)n=48;
            for(size_t j=0;j<n;j++) line[j]=note[i+j]; line[n]=0;
            text_draw((int)x+24,(int)y+88+(int)(i/48)*18,line,rgb(235,242,252),1);
            if (i/48>=7) break;
        }
        text_draw((int)x+24,(int)y+238,"ESC  CLOSE",rgb(160,185,210),1);
    }
}
static void draw_desktop(void) {
    rect(0,0,screen_w,screen_h,rgb(9,22,39));
    /* Abstract MinaOS wallpaper */
    for (uint64_t y=0;y<screen_h-48;y+=1) {
        uint8_t t=(uint8_t)(y*28/(screen_h?screen_h:1));
        rect(0,y,screen_w,1,rgb(9+t/3,22+t/2,39+t));
    }
    rect(screen_w/2-190,screen_h/2-110,380,150,rgb(18,49,72));
    rect(screen_w/2-190,screen_h/2-110,380,3,rgb(65,205,220));
    text_draw((int)(screen_w/2-120),(int)(screen_h/2-65),"MINA OS",rgb(239,245,255),5);
    text_draw((int)(screen_w/2-80),(int)(screen_h/2+3),"YOUR SPACE",rgb(100,225,235),2);
    text_draw(24,28,"THIS PC",rgb(235,242,252),2);
    text_draw(24,80,"SETTINGS",rgb(235,242,252),2);
    draw_taskbar();
    if(start_open) draw_start();
    if(active_app) draw_window();
}
static void redraw(void) { if(locked) draw_lock(); else draw_desktop(); }

/* Poll the legacy PS/2 keyboard controller; no UART or serial device is used. */
static int keyboard_read(void) {
    if (!(inb(KEYBOARD_STATUS) & KEYBOARD_OUTPUT_FULL)) return -1;
    uint8_t sc=inb(KEYBOARD_DATA);
    if (sc & 0x80) return -1;
    return sc;
}
static char scancode_char(int sc) {
    static const char map[58] = {
        0,27,'1','2','3','4','5','6','7','8','9','0','-','=','\b','\t',
        'q','w','e','r','t','y','u','i','o','p','[',']','\n',0,'a','s',
        'd','f','g','h','j','k','l',';','\'','`',0,'\\','z','x','c','v',
        'b','n','m',',','.','/',0,'*',0,' '
    };
    if(sc<0 || sc>=58) return 0;
    char c=map[sc];
    if(c>='a'&&c<='z') c=(char)(c-'a'+'A');
    return c;
}
void kmain(void) {
    if (!LIMINE_BASE_REVISION_SUPPORTED(base_revision)) halt_forever();
    if (!framebuffer_request.response || !framebuffer_request.response->framebuffer_count) halt_forever();
    screen=framebuffer_request.response->framebuffers[0];
    if (!screen || !screen->address || screen->memory_model!=LIMINE_FRAMEBUFFER_RGB ||
        screen->bpp!=32 || screen->pitch<screen->width*4) halt_forever();
    screen_w=screen->width; screen_h=screen->height;
    redraw();

    for (;;) {
        int sc=keyboard_read();
        if(sc<0) { __asm__ volatile ("pause"); continue; }
        if(locked) {
            if(sc==KEY_ENTER) { locked=0; redraw(); }
            continue;
        }
        if(sc==KEY_ESC) {
            if(active_app) active_app=0; else start_open=0;
            redraw(); continue;
        }
        if(sc==KEY_F1) { active_app=1; start_open=0; redraw(); continue; }
        if(sc==KEY_F2) { active_app=2; start_open=0; redraw(); continue; }
        if(sc==KEY_F3) { active_app=3; start_open=0; redraw(); continue; }
        if(sc==KEY_ENTER && !active_app) { start_open=!start_open; redraw(); continue; }
        if(sc==KEY_BACKSPACE && active_app==3) {
            if(note_len) note[--note_len]=0;
            redraw(); continue;
        }
        if(active_app==3) {
            char c=scancode_char(sc);
            if(c && c!='\b' && c!='\t' && note_len<sizeof(note)-1) {
                note[note_len++]=c; note[note_len]=0; redraw();
            }
        }
    }
}
