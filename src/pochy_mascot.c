#include "pochy_core.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static inline float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static void blend_pixel(uint8_t *buf, int w, int h, int x, int y,
                        uint8_t r, uint8_t g, uint8_t b, float a) {
    if (x < 0 || y < 0 || x >= w || y >= h || a <= 0.001f) return;
    a = clampf(a, 0.0f, 1.0f);
    uint8_t *p = &buf[(y * w + x) * 4];
    float dst_a = p[3] / 255.0f;
    float out_a = a + dst_a * (1.0f - a);
    if (out_a <= 0.0001f) {
        p[0] = p[1] = p[2] = p[3] = 0;
        return;
    }
    float out_r = (r * a + p[0] * dst_a * (1.0f - a)) / out_a;
    float out_g = (g * a + p[1] * dst_a * (1.0f - a)) / out_a;
    float out_b = (b * a + p[2] * dst_a * (1.0f - a)) / out_a;
    p[0] = (uint8_t)clampf(out_r + 0.5f, 0.0f, 255.0f);
    p[1] = (uint8_t)clampf(out_g + 0.5f, 0.0f, 255.0f);
    p[2] = (uint8_t)clampf(out_b + 0.5f, 0.0f, 255.0f);
    p[3] = (uint8_t)clampf(out_a * 255.0f + 0.5f, 0.0f, 255.0f);
}

static float sd_round_box(float px, float py, float cx, float cy, float bx, float by, float r) {
    float qx = fabsf(px - cx) - bx + r;
    float qy = fabsf(py - cy) - by + r;
    float ox = qx > 0.0f ? qx : 0.0f;
    float oy = qy > 0.0f ? qy : 0.0f;
    float outside = sqrtf(ox * ox + oy * oy);
    float inside = fminf(fmaxf(qx, qy), 0.0f);
    return outside + inside - r;
}

static float sd_segment(float px, float py, float ax, float ay, float bx, float by) {
    float pax = px - ax, pay = py - ay;
    float bax = bx - ax, bay = by - ay;
    float denom = bax * bax + bay * bay;
    float h = denom > 1e-6f ? clampf((pax * bax + pay * bay) / denom, 0.0f, 1.0f) : 0.0f;
    float dx = pax - bax * h;
    float dy = pay - bay * h;
    return sqrtf(dx * dx + dy * dy);
}

static void draw_capsule(uint8_t *buf, int w, int h,
                         float ax, float ay, float bx, float by, float rad,
                         uint8_t r, uint8_t g, uint8_t b, float alpha) {
    float minx = (ax < bx ? ax : bx) - rad - 2.0f;
    float maxx = (ax > bx ? ax : bx) + rad + 2.0f;
    float miny = (ay < by ? ay : by) - rad - 2.0f;
    float maxy = (ay > by ? ay : by) + rad + 2.0f;
    for (int y = (int)floorf(miny); y <= (int)ceilf(maxy); y++) {
        for (int x = (int)floorf(minx); x <= (int)ceilf(maxx); x++) {
            float d = sd_segment(x + 0.5f, y + 0.5f, ax, ay, bx, by) - rad;
            float cov = clampf(0.5f - d, 0.0f, 1.0f);
            if (cov > 0.0f) {
                blend_pixel(buf, w, h, x, y, r, g, b, cov * alpha);
            }
        }
    }
}

static void draw_round_rect(uint8_t *buf, int w, int h, float cx, float cy,
                            float hw, float hh, float rad,
                            uint8_t r, uint8_t g, uint8_t b, float alpha) {
    int x0 = (int)floorf(cx - hw - 2.0f);
    int x1 = (int)ceilf(cx + hw + 2.0f);
    int y0 = (int)floorf(cy - hh - 2.0f);
    int y1 = (int)ceilf(cy + hh + 2.0f);
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            float d = sd_round_box(x + 0.5f, y + 0.5f, cx, cy, hw, hh, rad);
            float cov = clampf(0.5f - d, 0.0f, 1.0f);
            if (cov > 0.0f) {
                blend_pixel(buf, w, h, x, y, r, g, b, cov * alpha);
            }
        }
    }
}

static void draw_dashed_round_rect(uint8_t *buf, int w, int h, float cx, float cy,
                                   float hw, float hh, float rad, float stroke,
                                   uint8_t r, uint8_t g, uint8_t b, float alpha) {
    int x0 = (int)floorf(cx - hw - stroke - 2.0f);
    int x1 = (int)ceilf(cx + hw + stroke + 2.0f);
    int y0 = (int)floorf(cy - hh - stroke - 2.0f);
    int y1 = (int)ceilf(cy + hh + stroke + 2.0f);
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            float px = x + 0.5f;
            float py = y + 0.5f;
            float d = fabsf(sd_round_box(px, py, cx, cy, hw, hh, rad)) - stroke * 0.5f;
            float cov = clampf(0.5f - d, 0.0f, 1.0f);
            if (cov <= 0.0f) continue;

            /* Dash pattern using perimeter angle / coordinate */
            float dx = px - cx;
            float dy = py - cy;
            float ang = atan2f(dy, dx); /* -PI..PI */
            float dash_pos = fmodf((ang + (float)M_PI) * 18.0f / (2.0f * (float)M_PI), 1.0f);
            if (dash_pos < 0.58f) {
                blend_pixel(buf, w, h, x, y, r, g, b, cov * alpha);
            }
        }
    }
}

/* Minimal crisp vector glyph helper for "IMPORT" label */
static void draw_import_label(uint8_t *buf, int w, int h, float cx, float cy,
                              uint8_t r, uint8_t g, uint8_t b, float a) {
    const float lw = 1.45f;
    const float ch = 12.0f; /* letter height */
    const float cw = 8.0f;  /* letter width */
    const float gap = 5.5f;
    const float total_w = 6.0f * cw + 5.0f * gap;
    float x = cx - total_w * 0.5f;
    float top = cy - ch * 0.5f;
    float mid = cy;
    float bot = cy + ch * 0.5f;

    /* I */
    draw_capsule(buf, w, h, x + cw * 0.5f, top, x + cw * 0.5f, bot, lw, r, g, b, a);
    draw_capsule(buf, w, h, x + 1.5f, top, x + cw - 1.5f, top, lw, r, g, b, a);
    draw_capsule(buf, w, h, x + 1.5f, bot, x + cw - 1.5f, bot, lw, r, g, b, a);
    x += cw + gap;

    /* M */
    draw_capsule(buf, w, h, x, bot, x, top, lw, r, g, b, a);
    draw_capsule(buf, w, h, x, top, x + cw * 0.5f, mid + 1.5f, lw, r, g, b, a);
    draw_capsule(buf, w, h, x + cw * 0.5f, mid + 1.5f, x + cw, top, lw, r, g, b, a);
    draw_capsule(buf, w, h, x + cw, top, x + cw, bot, lw, r, g, b, a);
    x += cw + gap;

    /* P */
    draw_capsule(buf, w, h, x, bot, x, top, lw, r, g, b, a);
    draw_capsule(buf, w, h, x, top, x + cw * 0.72f, top, lw, r, g, b, a);
    draw_capsule(buf, w, h, x + cw * 0.72f, top, x + cw, top + 2.5f, lw, r, g, b, a);
    draw_capsule(buf, w, h, x + cw, top + 2.5f, x + cw, mid - 1.5f, lw, r, g, b, a);
    draw_capsule(buf, w, h, x + cw, mid - 1.5f, x + cw * 0.72f, mid + 0.5f, lw, r, g, b, a);
    draw_capsule(buf, w, h, x + cw * 0.72f, mid + 0.5f, x, mid + 0.5f, lw, r, g, b, a);
    x += cw + gap;

    /* O */
    draw_capsule(buf, w, h, x + 2.0f, top, x + cw - 2.0f, top, lw, r, g, b, a);
    draw_capsule(buf, w, h, x + cw - 2.0f, top, x + cw, top + 2.5f, lw, r, g, b, a);
    draw_capsule(buf, w, h, x + cw, top + 2.5f, x + cw, bot - 2.5f, lw, r, g, b, a);
    draw_capsule(buf, w, h, x + cw, bot - 2.5f, x + cw - 2.0f, bot, lw, r, g, b, a);
    draw_capsule(buf, w, h, x + cw - 2.0f, bot, x + 2.0f, bot, lw, r, g, b, a);
    draw_capsule(buf, w, h, x + 2.0f, bot, x, bot - 2.5f, lw, r, g, b, a);
    draw_capsule(buf, w, h, x, bot - 2.5f, x, top + 2.5f, lw, r, g, b, a);
    draw_capsule(buf, w, h, x, top + 2.5f, x + 2.0f, top, lw, r, g, b, a);
    x += cw + gap;

    /* R */
    draw_capsule(buf, w, h, x, bot, x, top, lw, r, g, b, a);
    draw_capsule(buf, w, h, x, top, x + cw * 0.72f, top, lw, r, g, b, a);
    draw_capsule(buf, w, h, x + cw * 0.72f, top, x + cw, top + 2.5f, lw, r, g, b, a);
    draw_capsule(buf, w, h, x + cw, top + 2.5f, x + cw, mid - 1.5f, lw, r, g, b, a);
    draw_capsule(buf, w, h, x + cw, mid - 1.5f, x + cw * 0.72f, mid + 0.5f, lw, r, g, b, a);
    draw_capsule(buf, w, h, x + cw * 0.72f, mid + 0.5f, x, mid + 0.5f, lw, r, g, b, a);
    draw_capsule(buf, w, h, x + cw * 0.45f, mid + 0.5f, x + cw, bot, lw, r, g, b, a);
    x += cw + gap;

    /* T */
    draw_capsule(buf, w, h, x, top, x + cw, top, lw, r, g, b, a);
    draw_capsule(buf, w, h, x + cw * 0.5f, top, x + cw * 0.5f, bot, lw, r, g, b, a);
}

void pochy_generate_mascot_frames(PochyRawFrame **out_frames, int *out_count, int *out_w, int *out_h) {
    const int W = 160;
    const int H = 160;
    const int N = 12;

    PochyRawFrame *frames = (PochyRawFrame *)calloc((size_t)N, sizeof(PochyRawFrame));
    for (int i = 0; i < N; i++) {
        uint8_t *buf = (uint8_t *)calloc((size_t)(W * H * 4), 1);
        float phase = (float)i / (float)N * 2.0f * (float)M_PI;
        float bob = sinf(phase) * 3.5f;

        /* Soft outer drop-border for visibility on light & dark desktops */
        draw_round_rect(buf, W, H, 80.0f, 80.0f, 68.0f, 68.0f, 24.0f, 255, 255, 255, 0.22f);
        /* Main translucent dark-slate card */
        draw_round_rect(buf, W, H, 80.0f, 80.0f, 66.0f, 66.0f, 22.0f, 26, 30, 42, 0.88f);
        /* Dashed inner dropzone border */
        draw_dashed_round_rect(buf, W, H, 80.0f, 80.0f, 56.0f, 56.0f, 16.0f, 2.4f, 130, 195, 255, 0.65f);

        /* Import tray (U-shape at bottom) */
        const uint8_t tr_r = 238, tr_g = 244, tr_b = 255;
        draw_capsule(buf, W, H, 52.0f, 80.0f, 52.0f, 96.0f, 3.4f, tr_r, tr_g, tr_b, 0.95f);
        draw_capsule(buf, W, H, 52.0f, 96.0f, 108.0f, 96.0f, 3.4f, tr_r, tr_g, tr_b, 0.95f);
        draw_capsule(buf, W, H, 108.0f, 96.0f, 108.0f, 80.0f, 3.4f, tr_r, tr_g, tr_b, 0.95f);

        /* Gently animated import arrow (pointing into tray) */
        const uint8_t ar_r = 92, ar_g = 214, ar_b = 255;
        float ay_top = 42.0f + bob;
        float ay_tip = 79.0f + bob;
        draw_capsule(buf, W, H, 80.0f, ay_top, 80.0f, ay_tip, 3.6f, ar_r, ar_g, ar_b, 1.0f);
        draw_capsule(buf, W, H, 65.0f, ay_tip - 14.0f, 80.0f, ay_tip, 3.6f, ar_r, ar_g, ar_b, 1.0f);
        draw_capsule(buf, W, H, 95.0f, ay_tip - 14.0f, 80.0f, ay_tip, 3.6f, ar_r, ar_g, ar_b, 1.0f);

        /* Crisp "IMPORT" label underneath */
        draw_import_label(buf, W, H, 80.0f, 117.0f, 224, 234, 250, 0.92f);

        frames[i].rgba = buf;
        frames[i].delay_ms = 90;
    }

    *out_frames = frames;
    *out_count = N;
    *out_w = W;
    *out_h = H;
}
