#include <stddef.h>
#include <stdint.h>
#include "limine.h"

__attribute__((used, section(".limine_requests")))
static volatile uint64_t base_revision[] = LIMINE_BASE_REVISION(6);

__attribute__((used, section(".limine_requests")))
static volatile struct limine_framebuffer_request framebuffer_request = {
    .id = LIMINE_FRAMEBUFFER_REQUEST_ID,
    .revision = 0
};

__attribute__((used, section(".limine_requests_start")))
static volatile uint64_t request_start[] = LIMINE_REQUESTS_START_MARKER;

__attribute__((used, section(".limine_requests_end")))
static volatile uint64_t request_end[] = LIMINE_REQUESTS_END_MARKER;

static void halt_forever(void) {
    for (;;) __asm__ volatile ("cli; hlt" ::: "memory");
}

static uint32_t channel(uint8_t value, uint8_t bits, uint8_t shift) {
    if (bits == 0) return 0;
    uint64_t maximum = (1ULL << bits) - 1;
    return (uint32_t)(((uint64_t)value * maximum / 255) << shift);
}

static uint32_t rgb(struct limine_framebuffer *fb,
                    uint8_t red, uint8_t green, uint8_t blue) {
    return channel(red, fb->red_mask_size, fb->red_mask_shift)
         | channel(green, fb->green_mask_size, fb->green_mask_shift)
         | channel(blue, fb->blue_mask_size, fb->blue_mask_shift);
}

static void pixel(struct limine_framebuffer *fb, uint64_t x, uint64_t y,
                  uint32_t colour) {
    if (x >= fb->width || y >= fb->height) return;
    volatile uint32_t *buffer = (volatile uint32_t *)fb->address;
    buffer[y * (fb->pitch / 4) + x] = colour;
}

static void rect(struct limine_framebuffer *fb, uint64_t x, uint64_t y,
                 uint64_t width, uint64_t height, uint32_t colour) {
    for (uint64_t py = y; py < y + height && py < fb->height; ++py)
        for (uint64_t px = x; px < x + width && px < fb->width; ++px)
            pixel(fb, px, py, colour);
}

/* 5x7 bitmap glyphs used by the initial boot logo. */
static const uint8_t *glyph(char c) {
    static const uint8_t blank[7] = {0,0,0,0,0,0,0};
    static const uint8_t A[7] = {14,17,17,31,17,17,17};
    static const uint8_t D[7] = {30,17,17,17,17,17,30};
    static const uint8_t E[7] = {31,16,16,30,16,16,31};
    static const uint8_t I[7] = {31,4,4,4,4,4,31};
    static const uint8_t K[7] = {17,18,20,24,20,18,17};
    static const uint8_t L[7] = {16,16,16,16,16,16,31};
    static const uint8_t M[7] = {17,27,21,21,17,17,17};
    static const uint8_t N[7] = {17,25,21,19,17,17,17};
    static const uint8_t O[7] = {14,17,17,17,17,17,14};
    static const uint8_t R[7] = {30,17,17,30,20,18,17};
    static const uint8_t S[7] = {15,16,16,14,1,1,30};
    static const uint8_t X[7] = {17,17,10,4,10,17,17};
    static const uint8_t Y[7] = {17,17,10,4,4,4,4};
    static const uint8_t six[7] = {14,16,16,30,17,17,14};
    static const uint8_t four[7] = {2,6,10,18,31,2,2};
    static const uint8_t eight[7] = {14,17,17,14,17,17,14};
    switch (c) {
        case 'A': return A; case 'D': return D; case 'E': return E;
        case 'I': return I; case 'K': return K; case 'L': return L;
        case 'M': return M; case 'N': return N; case 'O': return O;
        case 'R': return R; case 'S': return S; case 'X': return X;
        case 'Y': return Y; case '6': return six; case '4': return four;
        case '8': return eight; default: return blank;
    }
}

static void draw_text(struct limine_framebuffer *fb, uint64_t x, uint64_t y,
                      const char *value, uint32_t colour, uint32_t scale) {
    for (size_t i = 0; value[i] != '\0'; ++i) {
        const uint8_t *rows = glyph(value[i]);
        for (uint32_t gy = 0; gy < 7; ++gy)
            for (uint32_t gx = 0; gx < 5; ++gx)
                if (rows[gy] & (1U << (4U - gx)))
                    rect(fb, x + gx * scale, y + gy * scale,
                         scale, scale, colour);
        x += 6 * scale;
    }
}

static void draw_boot_screen(struct limine_framebuffer *fb) {
    uint32_t white = rgb(fb, 235, 242, 255);
    uint32_t cyan = rgb(fb, 70, 220, 230);
    uint32_t muted = rgb(fb, 105, 145, 170);
    uint32_t panel = rgb(fb, 18, 31, 48);
    uint32_t background = rgb(fb, 7, 13, 24);

    rect(fb, 0, 0, fb->width, fb->height, background);
    for (uint64_t y = 0; y < fb->height; y += 4)
        rect(fb, 0, y, fb->width, 1, rgb(fb, 9, 18, 31));

    uint64_t panel_w = fb->width > 720 ? 620 : fb->width - 40;
    uint64_t panel_h = 230;
    uint64_t panel_x = (fb->width - panel_w) / 2;
    uint64_t panel_y = (fb->height - panel_h) / 2;
    rect(fb, panel_x, panel_y, panel_w, panel_h, panel);
    rect(fb, panel_x, panel_y, panel_w, 3, cyan);

    uint64_t scale = fb->width >= 800 ? 7 : 5;
    uint64_t title_width = 7 * 6 * scale;
    draw_text(fb, (fb->width - title_width) / 2, panel_y + 52,
              "MINA OS", white, (uint32_t)scale);
    draw_text(fb, panel_x + 42, panel_y + 145,
              "KERNEL READY", cyan, 2);

    uint64_t bar_x = panel_x + 42;
    uint64_t bar_y = panel_y + 184;
    uint64_t bar_w = panel_w - 84;
    rect(fb, bar_x, bar_y, bar_w, 2, muted);
    /* The current bootstrap checks have completed: show 100%, not a fake
       permanently-partial loading animation. */
    rect(fb, bar_x, bar_y, bar_w, 2, cyan);
}

void kmain(void) {
    /* Stage 1: confirm that the bootloader supports our requested protocol. */
    if (!LIMINE_BASE_REVISION_SUPPORTED(base_revision)) halt_forever();

    /* Stage 2: obtain and validate the framebuffer supplied by Limine. */
    if (framebuffer_request.response == NULL ||
        framebuffer_request.response->framebuffer_count == 0) halt_forever();

    struct limine_framebuffer *fb =
        framebuffer_request.response->framebuffers[0];

    if (fb == NULL || fb->address == NULL ||
        fb->memory_model != LIMINE_FRAMEBUFFER_RGB ||
        fb->bpp != 32 || fb->pitch < fb->width * 4) halt_forever();

    /* Stage 3: framebuffer output is available; finish the bootstrap UI. */
    draw_boot_screen(fb);

    /* This foundation kernel has no scheduler or desktop yet. */
    halt_forever();
}
