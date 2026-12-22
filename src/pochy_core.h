#ifndef POCHY_CORE_H
#define POCHY_CORE_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    POCHY_BG_SMART  = 0, /* Flood-fill white from borders + soft AA edge decontamination */
    POCHY_BG_GLOBAL = 1, /* Remove all near-white pixels globally */
    POCHY_BG_OFF    = 2  /* Keep original alpha untouched */
} PochyBgMode;

typedef struct {
    uint8_t *rgba;      /* Straight RGBA, raw_w * raw_h * 4 */
    int      delay_ms;  /* Frame duration in milliseconds */
} PochyRawFrame;

typedef struct {
    uint8_t *bgra;      /* Premultiplied BGRA (0xAARRGGBB LE), disp_w * disp_h * 4 */
    int      delay_ms;
} PochyDispFrame;

typedef struct {
    /* Raw decoded frames */
    PochyRawFrame *raw_frames;
    int            frame_count;
    int            raw_w;
    int            raw_h;
    bool           is_pixel_art;
    bool           has_native_alpha;

    /* Cached background-removed & cropped premultiplied BGRA frames (for fast resizing) */
    uint8_t      **crop_frames;
    int            crop_w;
    int            crop_h;

    /* Scaled frames ready for blitting */
    PochyDispFrame *disp_frames;
    int             disp_w;
    int             disp_h;

    /* Union opaque mask across all display frames (disp_w * disp_h, 0 or 1) */
    uint8_t        *hit_mask;

    /* Current settings */
    PochyBgMode     bg_mode;
    int             white_threshold; /* Color tolerance 8..110, default 36 */
    uint8_t         bg_r;            /* Target background color to remove */
    uint8_t         bg_g;
    uint8_t         bg_b;
    bool            bg_color_explicit; /* User explicitly picked a bg color */
    int             target_size;     /* Desired max(disp_w, disp_h) in px */

    /* Loaded path (UTF-8, empty string if built-in placeholder) */
    char            current_path[1024];
} PochyApp;

typedef struct {
    char        image_path[1024];
    int         win_x;
    int         win_y;
    bool        has_pos;
    int         target_size;
    PochyBgMode bg_mode;
    int         white_threshold;
    uint8_t     bg_r;
    uint8_t     bg_g;
    uint8_t     bg_b;
    bool        bg_color_explicit;
} PochyConfig;

/* Lifecycle */
void pochy_init(PochyApp *app);
void pochy_destroy(PochyApp *app);

/* Loading media */
bool pochy_load_file(PochyApp *app, const char *utf8_path);
void pochy_load_builtin_mascot(PochyApp *app);

/* Processing / resizing */
bool pochy_rebuild_display(PochyApp *app);
void pochy_detect_border_color(const PochyApp *app, uint8_t *out_r, uint8_t *out_g, uint8_t *out_b);
void pochy_set_bg_color(PochyApp *app, uint8_t r, uint8_t g, uint8_t b, PochyBgMode mode, bool explicit_choice);
void pochy_cycle_bg_mode(PochyApp *app);
void pochy_adjust_threshold(PochyApp *app, int delta);
void pochy_adjust_size(PochyApp *app, int delta_percent);
void pochy_set_size(PochyApp *app, int new_size);

/* Fast single-frame preview scaling for lag-free live border dragging */
bool pochy_render_live_resize(const PochyApp *app, int frame_idx, int new_size,
                              uint8_t **out_bgra, int *out_w, int *out_h);

/* Render frame with opaque edit/adjust backdrop + crisp border + corner handles */
void pochy_render_edit_overlay(const uint8_t *src_bgra, uint8_t *dst_bgra, int w, int h);

/* Per-pet profiles & multi-instance manager */
typedef struct {
    int       id;
    char      image_path[1024];
    char      display_name[128];
    int       target_size;
    bool      is_running;
    int64_t   pid;
    uintptr_t win_handle;
} PochyPetInfo;

/* Config persistence (legacy + per-pet) */
void pochy_config_defaults(PochyConfig *cfg);
void pochy_config_load(PochyConfig *cfg);
void pochy_config_save(const PochyConfig *cfg);
void pochy_config_load_pet(int pet_id, PochyConfig *cfg);
void pochy_config_save_pet(int pet_id, const PochyConfig *cfg);
void pochy_pet_register_running(int pet_id, int64_t pid, uintptr_t win_handle);
void pochy_pet_unregister_running(int pet_id, int64_t my_pid);
bool pochy_pet_is_running(int pet_id, int64_t *out_pid, uintptr_t *out_handle);
int  pochy_pets_list(PochyPetInfo *out_list, int max_count);
int  pochy_pets_create_new(void);
void pochy_pet_delete_files(int pet_id);

/* Built-in mascot generator (implemented in pochy_mascot.c) */
void pochy_generate_mascot_frames(PochyRawFrame **out_frames, int *out_count, int *out_w, int *out_h);

#ifdef __cplusplus
}
#endif

#endif /* POCHY_CORE_H */
