#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_NO_PIC
#define STBI_NO_PNM
#include "../third_party/stb_image.h"

#include "pochy_core.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>
#else
#include <sys/stat.h>
#include <sys/types.h>
#include <dirent.h>
#include <signal.h>
#include <unistd.h>
#include <errno.h>
#endif

static inline int clampi(int v, int lo, int hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static uint8_t *read_entire_file(const char *utf8_path, size_t *out_len) {
    FILE *fp = NULL;
#ifdef _WIN32
    int wlen = MultiByteToWideChar(CP_UTF8, 0, utf8_path, -1, NULL, 0);
    if (wlen <= 0) return NULL;
    wchar_t *wpath = (wchar_t *)malloc((size_t)wlen * sizeof(wchar_t));
    if (!wpath) return NULL;
    MultiByteToWideChar(CP_UTF8, 0, utf8_path, -1, wpath, wlen);
    fp = _wfopen(wpath, L"rb");
    free(wpath);
#else
    fp = fopen(utf8_path, "rb");
#endif
    if (!fp) return NULL;

    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return NULL;
    }
    long fsize = ftell(fp);
    if (fsize <= 0 || fsize > 128L * 1024L * 1024L) {
        fclose(fp);
        return NULL;
    }
    rewind(fp);

    uint8_t *buf = (uint8_t *)malloc((size_t)fsize);
    if (!buf) {
        fclose(fp);
        return NULL;
    }
    size_t nread = fread(buf, 1, (size_t)fsize, fp);
    fclose(fp);
    if (nread != (size_t)fsize) {
        free(buf);
        return NULL;
    }
    *out_len = (size_t)fsize;
    return buf;
}

static void free_raw_frames(PochyApp *app) {
    if (app->raw_frames) {
        for (int i = 0; i < app->frame_count; i++) {
            free(app->raw_frames[i].rgba);
        }
        free(app->raw_frames);
        app->raw_frames = NULL;
    }
    app->frame_count = 0;
    app->raw_w = 0;
    app->raw_h = 0;
}

static void free_crop_frames(PochyApp *app) {
    if (app->crop_frames) {
        for (int i = 0; i < app->frame_count; i++) {
            free(app->crop_frames[i]);
        }
        free(app->crop_frames);
        app->crop_frames = NULL;
    }
    app->crop_w = 0;
    app->crop_h = 0;
}

static void free_disp_frames(PochyApp *app) {
    if (app->disp_frames) {
        for (int i = 0; i < app->frame_count; i++) {
            free(app->disp_frames[i].bgra);
        }
        free(app->disp_frames);
        app->disp_frames = NULL;
    }
    free(app->hit_mask);
    app->hit_mask = NULL;
    app->disp_w = 0;
    app->disp_h = 0;
}

void pochy_init(PochyApp *app) {
    memset(app, 0, sizeof(*app));
    app->bg_mode = POCHY_BG_SMART;
    app->white_threshold = 36;
    app->bg_r = 255;
    app->bg_g = 255;
    app->bg_b = 255;
    app->bg_color_explicit = false;
    app->target_size = 200;
}

void pochy_destroy(PochyApp *app) {
    free_disp_frames(app);
    free_crop_frames(app);
    free_raw_frames(app);
}

static bool detect_border_transparency(const uint8_t *rgba, int w, int h) {
    if (w <= 0 || h <= 0) return false;
    int total = 0;
    int transp = 0;
    for (int x = 0; x < w; x++) {
        total++;
        if (rgba[(0 * w + x) * 4 + 3] < 24) transp++;
        if (h > 1) {
            total++;
            if (rgba[((h - 1) * w + x) * 4 + 3] < 24) transp++;
        }
    }
    for (int y = 1; y < h - 1; y++) {
        total++;
        if (rgba[(y * w + 0) * 4 + 3] < 24) transp++;
        if (w > 1) {
            total++;
            if (rgba[(y * w + (w - 1)) * 4 + 3] < 24) transp++;
        }
    }
    return total > 0 && (transp * 100 >= total * 70);
}

bool pochy_load_file(PochyApp *app, const char *utf8_path) {
    if (!utf8_path || !utf8_path[0]) return false;

    size_t len = 0;
    uint8_t *data = read_entire_file(utf8_path, &len);
    if (!data) return false;

    PochyRawFrame *new_frames = NULL;
    int new_count = 0;
    int w = 0, h = 0;

    bool is_gif = (len >= 6 && (memcmp(data, "GIF87a", 6) == 0 || memcmp(data, "GIF89a", 6) == 0));

    if (is_gif) {
        int *delays = NULL;
        int z = 0, comp = 0;
        stbi_uc *pixels = stbi_load_gif_from_memory(data, (int)len, &delays, &w, &h, &z, &comp, 4);
        if (pixels && z > 0 && w > 0 && h > 0) {
            size_t frame_bytes = (size_t)w * (size_t)h * 4;
            new_frames = (PochyRawFrame *)calloc((size_t)z, sizeof(PochyRawFrame));
            if (new_frames) {
                new_count = z;
                for (int i = 0; i < z; i++) {
                    new_frames[i].rgba = (uint8_t *)malloc(frame_bytes);
                    if (new_frames[i].rgba) {
                        memcpy(new_frames[i].rgba, pixels + (size_t)i * frame_bytes, frame_bytes);
                    }
                    int d = delays ? delays[i] : 100;
                    if (d <= 10) d = 100;
                    if (d > 5000) d = 5000;
                    new_frames[i].delay_ms = d;
                }
            }
            stbi_image_free(pixels);
            if (delays) stbi_image_free(delays);
        } else {
            if (pixels) stbi_image_free(pixels);
            if (delays) stbi_image_free(delays);
        }
    }

    if (!new_frames) {
        int comp = 0;
        stbi_uc *pixels = stbi_load_from_memory(data, (int)len, &w, &h, &comp, 4);
        if (pixels && w > 0 && h > 0) {
            size_t frame_bytes = (size_t)w * (size_t)h * 4;
            new_frames = (PochyRawFrame *)calloc(1, sizeof(PochyRawFrame));
            if (new_frames) {
                new_frames[0].rgba = (uint8_t *)malloc(frame_bytes);
                if (new_frames[0].rgba) {
                    memcpy(new_frames[0].rgba, pixels, frame_bytes);
                }
                new_frames[0].delay_ms = 100;
                new_count = 1;
            }
            stbi_image_free(pixels);
        }
    }

    free(data);

    if (!new_frames || new_count <= 0) {
        return false;
    }

    free_disp_frames(app);
    free_crop_frames(app);
    free_raw_frames(app);

    app->raw_frames = new_frames;
    app->frame_count = new_count;
    app->raw_w = w;
    app->raw_h = h;
    app->is_pixel_art = (w <= 64 && h <= 64);
    app->has_native_alpha = detect_border_transparency(new_frames[0].rgba, w, h);

    strncpy(app->current_path, utf8_path, sizeof(app->current_path) - 1);
    app->current_path[sizeof(app->current_path) - 1] = '\0';

    return pochy_rebuild_display(app);
}

void pochy_load_builtin_mascot(PochyApp *app) {
    free_disp_frames(app);
    free_crop_frames(app);
    free_raw_frames(app);

    pochy_generate_mascot_frames(&app->raw_frames, &app->frame_count, &app->raw_w, &app->raw_h);
    app->is_pixel_art = false;
    app->has_native_alpha = true;
    app->bg_color_explicit = false;
    app->current_path[0] = '\0';

    pochy_rebuild_display(app);
}

void pochy_detect_border_color(const PochyApp *app, uint8_t *out_r, uint8_t *out_g, uint8_t *out_b) {
    *out_r = 255;
    *out_g = 255;
    *out_b = 255;
    if (!app->raw_frames || app->frame_count <= 0 || !app->raw_frames[0].rgba) return;

    const uint8_t *rgba = app->raw_frames[0].rgba;
    int w = app->raw_w;
    int h = app->raw_h;
    if (w <= 0 || h <= 0) return;

    /* 16x16x16 quantized histogram (4096 buckets) of opaque border pixels */
    typedef struct { uint32_t count; uint64_t sr, sg, sb; } Bucket;
    Bucket *hist = (Bucket *)calloc(4096, sizeof(Bucket));
    if (!hist) return;

    for (int x = 0; x < w; x++) {
        const uint8_t *pt = &rgba[(0 * w + x) * 4];
        if (pt[3] >= 128) {
            int bi = ((pt[0] >> 4) << 8) | ((pt[1] >> 4) << 4) | (pt[2] >> 4);
            hist[bi].count++; hist[bi].sr += pt[0]; hist[bi].sg += pt[1]; hist[bi].sb += pt[2];
        }
        if (h > 1) {
            const uint8_t *pb = &rgba[((h - 1) * w + x) * 4];
            if (pb[3] >= 128) {
                int bi = ((pb[0] >> 4) << 8) | ((pb[1] >> 4) << 4) | (pb[2] >> 4);
                hist[bi].count++; hist[bi].sr += pb[0]; hist[bi].sg += pb[1]; hist[bi].sb += pb[2];
            }
        }
    }
    for (int y = 1; y < h - 1; y++) {
        const uint8_t *pl = &rgba[(y * w + 0) * 4];
        if (pl[3] >= 128) {
            int bi = ((pl[0] >> 4) << 8) | ((pl[1] >> 4) << 4) | (pl[2] >> 4);
            hist[bi].count++; hist[bi].sr += pl[0]; hist[bi].sg += pl[1]; hist[bi].sb += pl[2];
        }
        if (w > 1) {
            const uint8_t *pr = &rgba[(y * w + (w - 1)) * 4];
            if (pr[3] >= 128) {
                int bi = ((pr[0] >> 4) << 8) | ((pr[1] >> 4) << 4) | (pr[2] >> 4);
                hist[bi].count++; hist[bi].sr += pr[0]; hist[bi].sg += pr[1]; hist[bi].sb += pr[2];
            }
        }
    }

    int best = -1;
    uint32_t best_count = 0;
    for (int i = 0; i < 4096; i++) {
        if (hist[i].count > best_count) {
            best_count = hist[i].count;
            best = i;
        }
    }
    if (best >= 0 && best_count > 0) {
        *out_r = (uint8_t)(hist[best].sr / best_count);
        *out_g = (uint8_t)(hist[best].sg / best_count);
        *out_b = (uint8_t)(hist[best].sb / best_count);
    }
    free(hist);
}

static inline float color_dist_bg(uint8_t r, uint8_t g, uint8_t b,
                                  uint8_t bg_r, uint8_t bg_g, uint8_t bg_b,
                                  int *out_max_diff) {
    int dr = (int)r - (int)bg_r;
    int dg = (int)g - (int)bg_g;
    int db = (int)b - (int)bg_b;
    int adr = dr < 0 ? -dr : dr;
    int adg = dg < 0 ? -dg : dg;
    int adb = db < 0 ? -db : db;
    int md = adr > adg ? (adr > adb ? adr : adb) : (adg > adb ? adg : adb);
    if (out_max_diff) *out_max_diff = md;
    return sqrtf((float)(dr * dr + dg * dg + db * db)) * 0.57735027f;
}

static inline bool is_near_bg_color(uint8_t r, uint8_t g, uint8_t b,
                                    uint8_t bg_r, uint8_t bg_g, uint8_t bg_b, int thr) {
    int md = 0;
    float d = color_dist_bg(r, g, b, bg_r, bg_g, bg_b, &md);
    return (d <= (float)thr) && (md <= (thr * 13) / 10 + 4);
}

/* Process a single raw RGBA frame into a newly allocated straight-RGBA buffer with bg removed */
static uint8_t *process_single_frame_bg(const uint8_t *src, int w, int h,
                                        PochyBgMode mode, int thr,
                                        uint8_t bg_r, uint8_t bg_g, uint8_t bg_b,
                                        bool skip_smart) {
    size_t npix = (size_t)w * (size_t)h;
    uint8_t *dst = (uint8_t *)malloc(npix * 4);
    if (!dst) return NULL;
    memcpy(dst, src, npix * 4);

    if (mode == POCHY_BG_OFF || (mode == POCHY_BG_SMART && skip_smart)) {
        return dst;
    }

    uint8_t *bg = (uint8_t *)calloc(npix, 1);
    if (!bg) return dst;

    if (mode == POCHY_BG_SMART) {
        int *queue = (int *)malloc(npix * sizeof(int));
        if (queue) {
            int qhead = 0, qtail = 0;

            /* Seed from all 4 image borders */
            for (int x = 0; x < w; x++) {
                int idx_top = x;
                const uint8_t *pt = &src[idx_top * 4];
                if (!bg[idx_top] && (pt[3] < 16 || is_near_bg_color(pt[0], pt[1], pt[2], bg_r, bg_g, bg_b, thr))) {
                    bg[idx_top] = 1;
                    queue[qtail++] = idx_top;
                }
                if (h > 1) {
                    int idx_bot = (h - 1) * w + x;
                    const uint8_t *pb = &src[idx_bot * 4];
                    if (!bg[idx_bot] && (pb[3] < 16 || is_near_bg_color(pb[0], pb[1], pb[2], bg_r, bg_g, bg_b, thr))) {
                        bg[idx_bot] = 1;
                        queue[qtail++] = idx_bot;
                    }
                }
            }
            for (int y = 1; y < h - 1; y++) {
                int idx_l = y * w;
                const uint8_t *pl = &src[idx_l * 4];
                if (!bg[idx_l] && (pl[3] < 16 || is_near_bg_color(pl[0], pl[1], pl[2], bg_r, bg_g, bg_b, thr))) {
                    bg[idx_l] = 1;
                    queue[qtail++] = idx_l;
                }
                if (w > 1) {
                    int idx_r = y * w + (w - 1);
                    const uint8_t *pr = &src[idx_r * 4];
                    if (!bg[idx_r] && (pr[3] < 16 || is_near_bg_color(pr[0], pr[1], pr[2], bg_r, bg_g, bg_b, thr))) {
                        bg[idx_r] = 1;
                        queue[qtail++] = idx_r;
                    }
                }
            }

            /* 4-connected BFS flood fill */
            while (qhead < qtail) {
                int cur = queue[qhead++];
                int cx = cur % w;
                int cy = cur / w;

                const int dx[4] = { -1, 1, 0, 0 };
                const int dy[4] = { 0, 0, -1, 1 };
                for (int d = 0; d < 4; d++) {
                    int nx = cx + dx[d];
                    int ny = cy + dy[d];
                    if (nx < 0 || nx >= w || ny < 0 || ny >= h) continue;
                    int nidx = ny * w + nx;
                    if (bg[nidx]) continue;
                    const uint8_t *np = &src[nidx * 4];
                    if (np[3] < 16 || is_near_bg_color(np[0], np[1], np[2], bg_r, bg_g, bg_b, thr)) {
                        bg[nidx] = 1;
                        queue[qtail++] = nidx;
                    }
                }
            }
            free(queue);
        }
    } else if (mode == POCHY_BG_GLOBAL) {
        for (size_t i = 0; i < npix; i++) {
            const uint8_t *p = &src[i * 4];
            if (p[3] < 16 || is_near_bg_color(p[0], p[1], p[2], bg_r, bg_g, bg_b, thr)) {
                bg[i] = 1;
            }
        }
    }

    /* Apply background mask */
    for (size_t i = 0; i < npix; i++) {
        if (bg[i]) {
            dst[i * 4 + 3] = 0;
        }
    }

    /* Anti-aliased edge feathering + target-color halo decontamination */
    const float feather = 52.0f;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            int idx = y * w + x;
            if (bg[idx]) continue;
            uint8_t *p = &dst[idx * 4];
            if (p[3] == 0) continue;

            bool touches_bg = false;
            for (int oy = -1; oy <= 1 && !touches_bg; oy++) {
                int ny = y + oy;
                if (ny < 0 || ny >= h) continue;
                for (int ox = -1; ox <= 1; ox++) {
                    if (ox == 0 && oy == 0) continue;
                    int nx = x + ox;
                    if (nx < 0 || nx >= w) continue;
                    if (bg[ny * w + nx]) {
                        touches_bg = true;
                        break;
                    }
                }
            }
            if (!touches_bg) continue;

            int md = 0;
            float dist = color_dist_bg(p[0], p[1], p[2], bg_r, bg_g, bg_b, &md);
            if (dist < (float)thr + feather) {
                float new_a = clampf((dist - (float)thr) / feather, 0.0f, 1.0f);
                if (new_a < 0.99f) {
                    float denom = new_a > 0.15f ? new_a : 0.15f;
                    float ur = (p[0] - (1.0f - new_a) * (float)bg_r) / denom;
                    float ug = (p[1] - (1.0f - new_a) * (float)bg_g) / denom;
                    float ub = (p[2] - (1.0f - new_a) * (float)bg_b) / denom;
                    p[0] = (uint8_t)clampf(ur + 0.5f, 0.0f, 255.0f);
                    p[1] = (uint8_t)clampf(ug + 0.5f, 0.0f, 255.0f);
                    p[2] = (uint8_t)clampf(ub + 0.5f, 0.0f, 255.0f);
                    p[3] = (uint8_t)clampf(p[3] * new_a + 0.5f, 0.0f, 255.0f);
                }
            }
        }
    }

    free(bg);
    return dst;
}

/* Scale already-cropped premultiplied BGRA buffer to dst_w x dst_h */
static uint8_t *scale_premul_bgra(const uint8_t *crop_p, int crop_w, int crop_h,
                                  int dst_w, int dst_h, bool nearest) {
    uint8_t *out = (uint8_t *)calloc((size_t)dst_w * (size_t)dst_h * 4, 1);
    if (!out) return NULL;

    if (crop_w == dst_w && crop_h == dst_h) {
        memcpy(out, crop_p, (size_t)dst_w * (size_t)dst_h * 4);
        return out;
    }

    if (nearest) {
        for (int dy = 0; dy < dst_h; dy++) {
            int sy = (dy * crop_h) / dst_h;
            const uint8_t *srow = &crop_p[(size_t)sy * (size_t)crop_w * 4];
            uint8_t *drow = &out[(size_t)dy * (size_t)dst_w * 4];
            for (int dx = 0; dx < dst_w; dx++) {
                int sx = (dx * crop_w) / dst_w;
                memcpy(&drow[dx * 4], &srow[sx * 4], 4);
            }
        }
        return out;
    }

    float scale_x = (float)crop_w / (float)dst_w;
    float scale_y = (float)crop_h / (float)dst_h;
    bool area_box = (scale_x > 1.8f || scale_y > 1.8f);

    if (area_box) {
        for (int dy = 0; dy < dst_h; dy++) {
            float sy0 = dy * scale_y;
            float sy1 = (dy + 1) * scale_y;
            int iy0 = clampi((int)floorf(sy0), 0, crop_h - 1);
            int iy1 = clampi((int)ceilf(sy1) - 1, iy0, crop_h - 1);

            for (int dx = 0; dx < dst_w; dx++) {
                float sx0 = dx * scale_x;
                float sx1 = (dx + 1) * scale_x;
                int ix0 = clampi((int)floorf(sx0), 0, crop_w - 1);
                int ix1 = clampi((int)ceilf(sx1) - 1, ix0, crop_w - 1);

                float acc[4] = { 0, 0, 0, 0 };
                float wsum = 0.0f;
                for (int sy = iy0; sy <= iy1; sy++) {
                    float wy = fminf(sy1, (float)(sy + 1)) - fmaxf(sy0, (float)sy);
                    if (wy <= 0.0f) continue;
                    const uint8_t *row = &crop_p[(size_t)sy * (size_t)crop_w * 4];
                    for (int sx = ix0; sx <= ix1; sx++) {
                        float wx = fminf(sx1, (float)(sx + 1)) - fmaxf(sx0, (float)sx);
                        if (wx <= 0.0f) continue;
                        float wt = wx * wy;
                        acc[0] += row[sx * 4 + 0] * wt;
                        acc[1] += row[sx * 4 + 1] * wt;
                        acc[2] += row[sx * 4 + 2] * wt;
                        acc[3] += row[sx * 4 + 3] * wt;
                        wsum += wt;
                    }
                }
                uint8_t *dp = &out[(dy * dst_w + dx) * 4];
                if (wsum > 1e-6f) {
                    dp[0] = (uint8_t)clampf(acc[0] / wsum + 0.5f, 0.0f, 255.0f);
                    dp[1] = (uint8_t)clampf(acc[1] / wsum + 0.5f, 0.0f, 255.0f);
                    dp[2] = (uint8_t)clampf(acc[2] / wsum + 0.5f, 0.0f, 255.0f);
                    dp[3] = (uint8_t)clampf(acc[3] / wsum + 0.5f, 0.0f, 255.0f);
                }
            }
        }
    } else {
        for (int dy = 0; dy < dst_h; dy++) {
            float fy = ((dy + 0.5f) * scale_y) - 0.5f;
            int y0 = clampi((int)floorf(fy), 0, crop_h - 1);
            int y1 = clampi(y0 + 1, 0, crop_h - 1);
            float ty = clampf(fy - y0, 0.0f, 1.0f);

            const uint8_t *r0 = &crop_p[(size_t)y0 * (size_t)crop_w * 4];
            const uint8_t *r1 = &crop_p[(size_t)y1 * (size_t)crop_w * 4];

            for (int dx = 0; dx < dst_w; dx++) {
                float fx = ((dx + 0.5f) * scale_x) - 0.5f;
                int x0 = clampi((int)floorf(fx), 0, crop_w - 1);
                int x1 = clampi(x0 + 1, 0, crop_w - 1);
                float tx = clampf(fx - x0, 0.0f, 1.0f);

                const uint8_t *p00 = &r0[x0 * 4];
                const uint8_t *p10 = &r0[x1 * 4];
                const uint8_t *p01 = &r1[x0 * 4];
                const uint8_t *p11 = &r1[x1 * 4];

                uint8_t *dp = &out[(dy * dst_w + dx) * 4];
                for (int c = 0; c < 4; c++) {
                    float top = p00[c] + (p10[c] - p00[c]) * tx;
                    float bot = p01[c] + (p11[c] - p01[c]) * tx;
                    float val = top + (bot - top) * ty;
                    dp[c] = (uint8_t)clampf(val + 0.5f, 0.0f, 255.0f);
                }
            }
        }
    }

    return out;
}

static bool rebuild_scaled_from_crop(PochyApp *app) {
    if (!app->crop_frames || app->frame_count <= 0 || app->crop_w <= 0 || app->crop_h <= 0) {
        return false;
    }

    free_disp_frames(app);

    int n = app->frame_count;
    int crop_w = app->crop_w;
    int crop_h = app->crop_h;

    int target = clampi(app->target_size, 48, 900);
    int disp_w, disp_h;
    if (crop_w >= crop_h) {
        disp_w = target;
        disp_h = clampi((int)lround((double)target * crop_h / crop_w), 16, 900);
    } else {
        disp_h = target;
        disp_w = clampi((int)lround((double)target * crop_w / crop_h), 16, 900);
    }

    bool use_nearest = app->is_pixel_art || (crop_w <= 64 && crop_h <= 64);

    app->disp_frames = (PochyDispFrame *)calloc((size_t)n, sizeof(PochyDispFrame));
    app->hit_mask = (uint8_t *)calloc((size_t)disp_w * (size_t)disp_h, 1);
    app->disp_w = disp_w;
    app->disp_h = disp_h;

    bool any_opaque = false;
    for (int i = 0; i < n; i++) {
        app->disp_frames[i].delay_ms = app->raw_frames[i].delay_ms;
        if (app->crop_frames[i]) {
            app->disp_frames[i].bgra = scale_premul_bgra(
                app->crop_frames[i], crop_w, crop_h, disp_w, disp_h, use_nearest
            );
        }
        if (app->disp_frames[i].bgra && app->hit_mask) {
            const uint8_t *bgra = app->disp_frames[i].bgra;
            size_t total = (size_t)disp_w * (size_t)disp_h;
            for (size_t k = 0; k < total; k++) {
                if (bgra[k * 4 + 3] >= 16) {
                    app->hit_mask[k] = 1;
                    any_opaque = true;
                }
            }
        }
    }

    if (!any_opaque && app->hit_mask) {
        memset(app->hit_mask, 1, (size_t)disp_w * (size_t)disp_h);
    }

    return true;
}

bool pochy_rebuild_display(PochyApp *app) {
    if (!app->raw_frames || app->frame_count <= 0 || app->raw_w <= 0 || app->raw_h <= 0) {
        return false;
    }

    free_disp_frames(app);
    free_crop_frames(app);

    int n = app->frame_count;
    int w = app->raw_w;
    int h = app->raw_h;

    uint8_t **proc = (uint8_t **)calloc((size_t)n, sizeof(uint8_t *));
    if (!proc) return false;

    int min_x = w, min_y = h, max_x = -1, max_y = -1;

    bool skip_smart = app->has_native_alpha && !app->bg_color_explicit;
    for (int i = 0; i < n; i++) {
        proc[i] = process_single_frame_bg(app->raw_frames[i].rgba, w, h,
                                          app->bg_mode, app->white_threshold,
                                          app->bg_r, app->bg_g, app->bg_b,
                                          skip_smart);
        if (!proc[i]) continue;

        /* Accumulate union non-transparent bounding box */
        for (int y = 0; y < h; y++) {
            const uint8_t *row = &proc[i][(size_t)y * (size_t)w * 4];
            for (int x = 0; x < w; x++) {
                if (row[x * 4 + 3] > 10) {
                    if (x < min_x) min_x = x;
                    if (x > max_x) max_x = x;
                    if (y < min_y) min_y = y;
                    if (y > max_y) max_y = y;
                }
            }
        }
    }

    int crop_x = 0, crop_y = 0, crop_w = w, crop_h = h;
    if (max_x >= min_x && max_y >= min_y) {
        crop_x = clampi(min_x - 2, 0, w - 1);
        crop_y = clampi(min_y - 2, 0, h - 1);
        int ex = clampi(max_x + 2, crop_x, w - 1);
        int ey = clampi(max_y + 2, crop_y, h - 1);
        crop_w = ex - crop_x + 1;
        crop_h = ey - crop_y + 1;
    }

    app->crop_frames = (uint8_t **)calloc((size_t)n, sizeof(uint8_t *));
    app->crop_w = crop_w;
    app->crop_h = crop_h;

    for (int i = 0; i < n; i++) {
        if (!proc[i]) continue;
        uint8_t *cp = (uint8_t *)malloc((size_t)crop_w * (size_t)crop_h * 4);
        if (cp) {
            for (int y = 0; y < crop_h; y++) {
                const uint8_t *srow = &proc[i][((size_t)(crop_y + y) * (size_t)w + (size_t)crop_x) * 4];
                uint8_t *drow = &cp[(size_t)y * (size_t)crop_w * 4];
                for (int x = 0; x < crop_w; x++) {
                    uint32_t a = srow[x * 4 + 3];
                    drow[x * 4 + 0] = (uint8_t)((srow[x * 4 + 2] * a + 127) / 255);
                    drow[x * 4 + 1] = (uint8_t)((srow[x * 4 + 1] * a + 127) / 255);
                    drow[x * 4 + 2] = (uint8_t)((srow[x * 4 + 0] * a + 127) / 255);
                    drow[x * 4 + 3] = (uint8_t)a;
                }
            }
            app->crop_frames[i] = cp;
        }
        free(proc[i]);
    }
    free(proc);

    return rebuild_scaled_from_crop(app);
}

void pochy_set_bg_color(PochyApp *app, uint8_t r, uint8_t g, uint8_t b,
                        PochyBgMode mode, bool explicit_choice) {
    app->bg_r = r;
    app->bg_g = g;
    app->bg_b = b;
    app->bg_mode = mode;
    app->bg_color_explicit = explicit_choice;
    pochy_rebuild_display(app);
}

void pochy_cycle_bg_mode(PochyApp *app) {
    app->bg_mode = (PochyBgMode)((app->bg_mode + 1) % 3);
    pochy_rebuild_display(app);
}

void pochy_adjust_threshold(PochyApp *app, int delta) {
    app->white_threshold = clampi(app->white_threshold + delta, 8, 110);
    pochy_rebuild_display(app);
}

void pochy_adjust_size(PochyApp *app, int delta_percent) {
    int next = (int)lround((double)app->target_size * (100.0 + delta_percent) / 100.0);
    if (delta_percent > 0 && next <= app->target_size) next = app->target_size + 12;
    if (delta_percent < 0 && next >= app->target_size) next = app->target_size - 12;
    pochy_set_size(app, next);
}

void pochy_set_size(PochyApp *app, int new_size) {
    int clamped = clampi(new_size, 48, 900);
    if (clamped == app->target_size && app->disp_frames) return;
    app->target_size = clamped;
    if (app->crop_frames) {
        rebuild_scaled_from_crop(app);
    } else {
        pochy_rebuild_display(app);
    }
}

bool pochy_render_live_resize(const PochyApp *app, int frame_idx, int new_size,
                              uint8_t **out_bgra, int *out_w, int *out_h) {
    if (!app->crop_frames || app->frame_count <= 0 || app->crop_w <= 0 || app->crop_h <= 0) {
        return false;
    }
    int idx = frame_idx % app->frame_count;
    if (idx < 0) idx = 0;
    if (!app->crop_frames[idx]) return false;

    int target = clampi(new_size, 48, 900);
    int crop_w = app->crop_w;
    int crop_h = app->crop_h;
    int disp_w, disp_h;
    if (crop_w >= crop_h) {
        disp_w = target;
        disp_h = clampi((int)lround((double)target * crop_h / crop_w), 16, 900);
    } else {
        disp_h = target;
        disp_w = clampi((int)lround((double)target * crop_w / crop_h), 16, 900);
    }

    bool use_nearest = app->is_pixel_art || (crop_w <= 64 && crop_h <= 64);
    uint8_t *scaled = scale_premul_bgra(app->crop_frames[idx], crop_w, crop_h, disp_w, disp_h, use_nearest);
    if (!scaled) return false;

    uint8_t *ov = (uint8_t *)malloc((size_t)disp_w * (size_t)disp_h * 4);
    if (!ov) {
        free(scaled);
        return false;
    }
    pochy_render_edit_overlay(scaled, ov, disp_w, disp_h);
    free(scaled);

    *out_bgra = ov;
    *out_w = disp_w;
    *out_h = disp_h;
    return true;
}

static inline void over_premul_bgra(uint8_t *dst, uint8_t b, uint8_t g, uint8_t r, uint8_t a) {
    uint32_t inv = 255 - a;
    uint32_t pb = (b * a + 127) / 255;
    uint32_t pg = (g * a + 127) / 255;
    uint32_t pr = (r * a + 127) / 255;
    dst[0] = (uint8_t)clampi((int)(pb + (dst[0] * inv + 127) / 255), 0, 255);
    dst[1] = (uint8_t)clampi((int)(pg + (dst[1] * inv + 127) / 255), 0, 255);
    dst[2] = (uint8_t)clampi((int)(pr + (dst[2] * inv + 127) / 255), 0, 255);
    dst[3] = 255;
}

void pochy_render_edit_overlay(const uint8_t *src_bgra, uint8_t *dst_bgra, int w, int h) {
    if (!src_bgra || !dst_bgra || w <= 0 || h <= 0) return;

    /* 1) Solid OPAQUE backdrop (alpha = 255 everywhere) -> disables transparency for maximum speed */
    const uint32_t bg_b = 46;
    const uint32_t bg_g = 34;
    const uint32_t bg_r = 30;

    size_t total = (size_t)w * (size_t)h;
    for (size_t i = 0; i < total; i++) {
        const uint8_t *sp = &src_bgra[i * 4];
        uint8_t *dp = &dst_bgra[i * 4];
        uint32_t inv_sa = 255 - sp[3];
        dp[0] = (uint8_t)clampi((int)(sp[0] + (bg_b * inv_sa + 127) / 255), 0, 255);
        dp[1] = (uint8_t)clampi((int)(sp[1] + (bg_g * inv_sa + 127) / 255), 0, 255);
        dp[2] = (uint8_t)clampi((int)(sp[2] + (bg_r * inv_sa + 127) / 255), 0, 255);
        dp[3] = 255;
    }

    /* 2) Crisp 2px dashed cyan/dark perimeter frame */
    for (int x = 0; x < w; x++) {
        bool dash = ((x / 7) % 2) == 0;
        uint8_t b = dash ? 255 : 28, g = dash ? 214 : 22, r = dash ? 92 : 18;
        for (int t = 0; t < 2 && t < h; t++) {
            over_premul_bgra(&dst_bgra[(t * w + x) * 4], b, g, r, 255);
            over_premul_bgra(&dst_bgra[((h - 1 - t) * w + x) * 4], b, g, r, 255);
        }
    }
    for (int y = 2; y < h - 2; y++) {
        bool dash = ((y / 7) % 2) == 0;
        uint8_t b = dash ? 255 : 28, g = dash ? 214 : 22, r = dash ? 92 : 18;
        for (int t = 0; t < 2 && t < w; t++) {
            over_premul_bgra(&dst_bgra[(y * w + t) * 4], b, g, r, 255);
            over_premul_bgra(&dst_bgra[(y * w + (w - 1 - t)) * 4], b, g, r, 255);
        }
    }

    /* 3) Four crisp corner resize handles (10x10 squares with dark border + cyan ring + white core) */
    int hs = (w < 64 || h < 64) ? 7 : 10;
    int corners[4][2] = {
        { 0, 0 },
        { w - hs, 0 },
        { 0, h - hs },
        { w - hs, h - hs }
    };
    for (int c = 0; c < 4; c++) {
        int x0 = corners[c][0];
        int y0 = corners[c][1];
        for (int dy = 0; dy < hs; dy++) {
            int y = y0 + dy;
            if (y < 0 || y >= h) continue;
            for (int dx = 0; dx < hs; dx++) {
                int x = x0 + dx;
                if (x < 0 || x >= w) continue;
                bool edge = (dx == 0 || dy == 0 || dx == hs - 1 || dy == hs - 1);
                bool inner_ring = (dx == 1 || dy == 1 || dx == hs - 2 || dy == hs - 2);
                uint8_t *dp = &dst_bgra[(y * w + x) * 4];
                if (edge) {
                    dp[0] = 32; dp[1] = 24; dp[2] = 18; dp[3] = 255;
                } else if (inner_ring) {
                    dp[0] = 255; dp[1] = 214; dp[2] = 92; dp[3] = 255;
                } else {
                    dp[0] = 255; dp[1] = 255; dp[2] = 255; dp[3] = 255;
                }
            }
        }
    }
}

/* --- Config persistence --- */

void pochy_config_defaults(PochyConfig *cfg) {
    memset(cfg, 0, sizeof(*cfg));
    cfg->target_size = 200;
    cfg->bg_mode = POCHY_BG_SMART;
    cfg->white_threshold = 36;
    cfg->bg_r = 255;
    cfg->bg_g = 255;
    cfg->bg_b = 255;
    cfg->bg_color_explicit = false;
    cfg->has_pos = false;
}

static bool get_base_config_dir(char *out_dir, size_t out_cap, bool create_dir) {
#ifdef _WIN32
    wchar_t appdata[MAX_PATH];
    if (FAILED(SHGetFolderPathW(NULL, CSIDL_APPDATA, NULL, 0, appdata))) {
        return false;
    }
    wchar_t dir[MAX_PATH];
    swprintf(dir, MAX_PATH, L"%ls\\Pochy", appdata);
    if (create_dir) {
        CreateDirectoryW(dir, NULL);
    }
    int n = WideCharToMultiByte(CP_UTF8, 0, dir, -1, out_dir, (int)out_cap, NULL, NULL);
    return n > 0;
#else
    const char *xdg = getenv("XDG_CONFIG_HOME");
    const char *home = getenv("HOME");
    if (xdg && xdg[0]) {
        int n = snprintf(out_dir, out_cap, "%s/pochy", xdg);
        if (n <= 0 || (size_t)n >= out_cap) return false;
    } else if (home && home[0]) {
        char base[900];
        snprintf(base, sizeof(base), "%s/.config", home);
        if (create_dir) mkdir(base, 0755);
        int n = snprintf(out_dir, out_cap, "%s/.config/pochy", home);
        if (n <= 0 || (size_t)n >= out_cap) return false;
    } else {
        return false;
    }
    if (create_dir) {
        mkdir(out_dir, 0755);
    }
    return true;
#endif
}

static bool get_pets_dir(char *out_dir, size_t out_cap, bool create_dir) {
    char base[860];
    if (!get_base_config_dir(base, sizeof(base), create_dir)) return false;
#ifdef _WIN32
    int n = snprintf(out_dir, out_cap, "%s\\pets", base);
    if (n <= 0 || (size_t)n >= out_cap) return false;
    if (create_dir) {
        int wlen = MultiByteToWideChar(CP_UTF8, 0, out_dir, -1, NULL, 0);
        if (wlen > 0) {
            wchar_t *wdir = (wchar_t *)malloc((size_t)wlen * sizeof(wchar_t));
            if (wdir) {
                MultiByteToWideChar(CP_UTF8, 0, out_dir, -1, wdir, wlen);
                CreateDirectoryW(wdir, NULL);
                free(wdir);
            }
        }
    }
#else
    int n = snprintf(out_dir, out_cap, "%s/pets", base);
    if (n <= 0 || (size_t)n >= out_cap) return false;
    if (create_dir) mkdir(out_dir, 0755);
#endif
    return true;
}

static bool get_config_path(char *out_path, size_t out_cap, bool create_dir) {
    char base[860];
    if (!get_base_config_dir(base, sizeof(base), create_dir)) return false;
#ifdef _WIN32
    int written = snprintf(out_path, out_cap, "%s\\pochy.conf", base);
#else
    int written = snprintf(out_path, out_cap, "%s/pochy.conf", base);
#endif
    return written > 0 && (size_t)written < out_cap;
}

static bool get_pet_file_path(int pet_id, const char *ext, char *out_path, size_t out_cap, bool create_dir) {
    char pdir[880];
    if (!get_pets_dir(pdir, sizeof(pdir), create_dir)) return false;
#ifdef _WIN32
    int written = snprintf(out_path, out_cap, "%s\\pet_%d.%s", pdir, pet_id, ext);
#else
    int written = snprintf(out_path, out_cap, "%s/pet_%d.%s", pdir, pet_id, ext);
#endif
    return written > 0 && (size_t)written < out_cap;
}

static void remove_utf8_file(const char *utf8_path) {
#ifdef _WIN32
    int wlen = MultiByteToWideChar(CP_UTF8, 0, utf8_path, -1, NULL, 0);
    if (wlen <= 0) return;
    wchar_t *wpath = (wchar_t *)malloc((size_t)wlen * sizeof(wchar_t));
    if (!wpath) return;
    MultiByteToWideChar(CP_UTF8, 0, utf8_path, -1, wpath, wlen);
    DeleteFileW(wpath);
    free(wpath);
#else
    unlink(utf8_path);
#endif
}

static FILE *open_utf8_file(const char *utf8_path, const char *mode) {
#ifdef _WIN32
    int wlen = MultiByteToWideChar(CP_UTF8, 0, utf8_path, -1, NULL, 0);
    if (wlen <= 0) return NULL;
    wchar_t *wpath = (wchar_t *)malloc((size_t)wlen * sizeof(wchar_t));
    if (!wpath) return NULL;
    MultiByteToWideChar(CP_UTF8, 0, utf8_path, -1, wpath, wlen);
    wchar_t wmode[8];
    MultiByteToWideChar(CP_UTF8, 0, mode, -1, wmode, 8);
    FILE *fp = _wfopen(wpath, wmode);
    free(wpath);
    return fp;
#else
    return fopen(utf8_path, mode);
#endif
}

static bool config_load_from_path(const char *path, PochyConfig *cfg) {
    FILE *fp = open_utf8_file(path, "r");
    if (!fp) return false;

    char line[1280];
    while (fgets(line, sizeof(line), fp)) {
        size_t l = strlen(line);
        while (l > 0 && (line[l - 1] == '\n' || line[l - 1] == '\r')) {
            line[--l] = '\0';
        }
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        const char *key = line;
        const char *val = eq + 1;

        if (strcmp(key, "image_path") == 0) {
            snprintf(cfg->image_path, sizeof(cfg->image_path), "%s", val);
        } else if (strcmp(key, "win_x") == 0) {
            cfg->win_x = atoi(val);
            cfg->has_pos = true;
        } else if (strcmp(key, "win_y") == 0) {
            cfg->win_y = atoi(val);
            cfg->has_pos = true;
        } else if (strcmp(key, "target_size") == 0) {
            cfg->target_size = clampi(atoi(val), 48, 900);
        } else if (strcmp(key, "bg_mode") == 0) {
            int m = atoi(val);
            if (m >= 0 && m <= 2) cfg->bg_mode = (PochyBgMode)m;
        } else if (strcmp(key, "white_threshold") == 0) {
            cfg->white_threshold = clampi(atoi(val), 8, 110);
        } else if (strcmp(key, "bg_color") == 0) {
            unsigned int r = 255, g = 255, b = 255;
            if (sscanf(val, "#%02x%02x%02x", &r, &g, &b) == 3) {
                cfg->bg_r = (uint8_t)r;
                cfg->bg_g = (uint8_t)g;
                cfg->bg_b = (uint8_t)b;
            }
        } else if (strcmp(key, "bg_explicit") == 0) {
            cfg->bg_color_explicit = (atoi(val) != 0);
        }
    }
    fclose(fp);
    return true;
}

static void config_save_to_path(const char *path, const PochyConfig *cfg) {
    FILE *fp = open_utf8_file(path, "w");
    if (!fp) return;

    fprintf(fp, "image_path=%s\n", cfg->image_path);
    if (cfg->has_pos) {
        fprintf(fp, "win_x=%d\n", cfg->win_x);
        fprintf(fp, "win_y=%d\n", cfg->win_y);
    }
    fprintf(fp, "target_size=%d\n", cfg->target_size);
    fprintf(fp, "bg_mode=%d\n", (int)cfg->bg_mode);
    fprintf(fp, "white_threshold=%d\n", cfg->white_threshold);
    fprintf(fp, "bg_color=#%02x%02x%02x\n", cfg->bg_r, cfg->bg_g, cfg->bg_b);
    fprintf(fp, "bg_explicit=%d\n", cfg->bg_color_explicit ? 1 : 0);
    fclose(fp);
}

void pochy_config_load(PochyConfig *cfg) {
    pochy_config_defaults(cfg);
    char path[1024];
    if (!get_config_path(path, sizeof(path), false)) return;
    config_load_from_path(path, cfg);
}

void pochy_config_save(const PochyConfig *cfg) {
    char path[1024];
    if (!get_config_path(path, sizeof(path), true)) return;
    config_save_to_path(path, cfg);
}

void pochy_config_load_pet(int pet_id, PochyConfig *cfg) {
    if (pet_id < 1) pet_id = 1;
    pochy_config_defaults(cfg);
    char path[1024];
    if (get_pet_file_path(pet_id, "conf", path, sizeof(path), false)) {
        if (config_load_from_path(path, cfg)) {
            return;
        }
    }
    /* Migrate legacy pochy.conf for pet #1 */
    if (pet_id == 1) {
        char legacy[1024];
        if (get_config_path(legacy, sizeof(legacy), false) && config_load_from_path(legacy, cfg)) {
            pochy_config_save_pet(1, cfg);
        }
    }
}

void pochy_config_save_pet(int pet_id, const PochyConfig *cfg) {
    if (pet_id < 1) pet_id = 1;
    char path[1024];
    if (!get_pet_file_path(pet_id, "conf", path, sizeof(path), true)) return;
    config_save_to_path(path, cfg);
}

void pochy_pet_register_running(int pet_id, int64_t pid, uintptr_t win_handle) {
    if (pet_id < 1) pet_id = 1;
    char path[1024];
    if (!get_pet_file_path(pet_id, "pid", path, sizeof(path), true)) return;
    FILE *fp = open_utf8_file(path, "w");
    if (!fp) return;
    fprintf(fp, "%lld %llu\n", (long long)pid, (unsigned long long)win_handle);
    fclose(fp);
}

void pochy_pet_unregister_running(int pet_id, int64_t my_pid) {
    if (pet_id < 1) pet_id = 1;
    char path[1024];
    if (!get_pet_file_path(pet_id, "pid", path, sizeof(path), false)) return;
    FILE *fp = open_utf8_file(path, "r");
    if (fp) {
        long long fpid = 0;
        unsigned long long fh = 0;
        int ok = fscanf(fp, "%lld %llu", &fpid, &fh);
        fclose(fp);
        if (ok >= 1 && fpid != (long long)my_pid) {
            return;
        }
    }
    remove_utf8_file(path);
}

bool pochy_pet_is_running(int pet_id, int64_t *out_pid, uintptr_t *out_handle) {
    if (out_pid) *out_pid = 0;
    if (out_handle) *out_handle = 0;
    char path[1024];
    if (!get_pet_file_path(pet_id, "pid", path, sizeof(path), false)) return false;

    FILE *fp = open_utf8_file(path, "r");
    if (!fp) return false;
    long long fpid = 0;
    unsigned long long fh = 0;
    int cnt = fscanf(fp, "%lld %llu", &fpid, &fh);
    fclose(fp);
    if (cnt < 1 || fpid <= 0) return false;

#ifdef _WIN32
    HWND hwnd = (HWND)(uintptr_t)fh;
    if (hwnd && IsWindow(hwnd)) {
        DWORD wpid = 0;
        GetWindowThreadProcessId(hwnd, &wpid);
        if ((long long)wpid == fpid) {
            if (out_pid) *out_pid = fpid;
            if (out_handle) *out_handle = (uintptr_t)hwnd;
            return true;
        }
    }
    remove_utf8_file(path);
    return false;
#else
    if (kill((pid_t)fpid, 0) != 0) {
        remove_utf8_file(path);
        return false;
    }
    char comm_path[64];
    snprintf(comm_path, sizeof(comm_path), "/proc/%lld/comm", fpid);
    FILE *cfp = fopen(comm_path, "r");
    if (cfp) {
        char comm[128] = "";
        if (fgets(comm, sizeof(comm), cfp)) {
            fclose(cfp);
            if (!strstr(comm, "pochy") && !strstr(comm, "Pochy")) {
                remove_utf8_file(path);
                return false;
            }
        } else {
            fclose(cfp);
        }
    }
    if (out_pid) *out_pid = fpid;
    if (out_handle) *out_handle = (uintptr_t)fh;
    return true;
#endif
}

static int cmp_pet_info(const void *a, const void *b) {
    const PochyPetInfo *pa = (const PochyPetInfo *)a;
    const PochyPetInfo *pb = (const PochyPetInfo *)b;
    return pa->id - pb->id;
}

static void fill_display_name(const char *image_path, char *out_name, size_t out_cap) {
    if (!image_path || !image_path[0]) {
        snprintf(out_name, out_cap, "(Sin imagen / IMPORT)");
        return;
    }
    const char *s1 = strrchr(image_path, '/');
    const char *s2 = strrchr(image_path, '\\');
    const char *base = image_path;
    if (s1 && s1 + 1 > base) base = s1 + 1;
    if (s2 && s2 + 1 > base) base = s2 + 1;
    const char *src = base[0] ? base : image_path;
    snprintf(out_name, out_cap, "%.*s", (int)(out_cap - 1), src);
}

int pochy_pets_list(PochyPetInfo *out_list, int max_count) {
    if (!out_list || max_count <= 0) return 0;
    char pdir[960];
    if (!get_pets_dir(pdir, sizeof(pdir), true)) return 0;

    int ids[256];
    int nid = 0;

#ifdef _WIN32
    char pat[1024];
    snprintf(pat, sizeof(pat), "%s\\pet_*.conf", pdir);
    int wlen = MultiByteToWideChar(CP_UTF8, 0, pat, -1, NULL, 0);
    if (wlen > 0) {
        wchar_t *wpat = (wchar_t *)malloc((size_t)wlen * sizeof(wchar_t));
        if (wpat) {
            MultiByteToWideChar(CP_UTF8, 0, pat, -1, wpat, wlen);
            WIN32_FIND_DATAW fd;
            HANDLE h = FindFirstFileW(wpat, &fd);
            if (h != INVALID_HANDLE_VALUE) {
                do {
                    int id = 0;
                    if (swscanf(fd.cFileName, L"pet_%d.conf", &id) == 1 && id >= 1 && nid < 256) {
                        ids[nid++] = id;
                    }
                } while (FindNextFileW(h, &fd));
                FindClose(h);
            }
            free(wpat);
        }
    }
#else
    DIR *d = opendir(pdir);
    if (d) {
        struct dirent *ent;
        while ((ent = readdir(d)) != NULL) {
            int id = 0;
            char tail = 0;
            if (sscanf(ent->d_name, "pet_%d.conf%c", &id, &tail) == 1 && id >= 1 && nid < 256) {
                ids[nid++] = id;
            }
        }
        closedir(d);
    }
#endif

    int count = 0;
    for (int i = 0; i < nid && count < max_count; i++) {
        PochyConfig cfg;
        pochy_config_load_pet(ids[i], &cfg);
        PochyPetInfo *pi = &out_list[count++];
        memset(pi, 0, sizeof(*pi));
        pi->id = ids[i];
        snprintf(pi->image_path, sizeof(pi->image_path), "%s", cfg.image_path);
        fill_display_name(cfg.image_path, pi->display_name, sizeof(pi->display_name));
        pi->target_size = cfg.target_size;
        pi->is_running = pochy_pet_is_running(ids[i], &pi->pid, &pi->win_handle);
    }

    if (count > 1) {
        qsort(out_list, (size_t)count, sizeof(PochyPetInfo), cmp_pet_info);
    }
    return count;
}

int pochy_pets_create_new(void) {
    PochyPetInfo list[128];
    int n = pochy_pets_list(list, 128);
    int next_id = 1;
    for (int i = 0; i < n; i++) {
        if (list[i].id >= next_id) {
            next_id = list[i].id + 1;
        }
    }
    PochyConfig cfg;
    pochy_config_defaults(&cfg);
    pochy_config_save_pet(next_id, &cfg);
    return next_id;
}

void pochy_pet_delete_files(int pet_id) {
    if (pet_id < 1) return;
    char path[1024];
    if (get_pet_file_path(pet_id, "conf", path, sizeof(path), false)) {
        remove_utf8_file(path);
    }
    if (get_pet_file_path(pet_id, "pid", path, sizeof(path), false)) {
        remove_utf8_file(path);
    }
}
