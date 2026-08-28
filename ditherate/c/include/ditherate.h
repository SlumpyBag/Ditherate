#ifndef DITHERATE_H
#define DITHERATE_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// ============================================================================
// Core Types
// ============================================================================

typedef enum {
    DITHERATE_PIXEL_FORMAT_R8G8B8 = 0,
    DITHERATE_PIXEL_FORMAT_R8G8B8A8,
    DITHERATE_PIXEL_FORMAT_R10G10B10,
    DITHERATE_PIXEL_FORMAT_R16G16B16,
    DITHERATE_PIXEL_FORMAT_R32F_G32F_B32F
} DitheratePixelFormat;

typedef enum {
    DITHERATE_MODE_2D = 0,
    DITHERATE_MODE_3D
} DitherateRenderMode;

typedef enum {
    DITHER_DITHER_NONE = 0,
    DITHER_FLOYD_STEINBERG,
    DITHER_ORDERED_BAYER_2x2,
    DITHER_ORDERED_BAYER_4x4,
    DITHER_ORDERED_BAYER_8x8,
    DITHER_RANDOM,
    DITHER_BLUE_NOISE,
    DITHER_ATKINSON
} DitherateDitherMode;

typedef enum {
    COLOR_GRADE_NONE = 0,
    COLOR_GRADE_BRIGHTNESS,
    COLOR_GRADE_CONTRAST,
    COLOR_GRADE_SATURATION,
    COLOR_GRADE_HUE_ROTATION,
    COLOR_GRADE_LUT,
    COLOR_GRADE_SEPIA,
    COLOR_GRADE_GRAYSCALE
} DitherateColorGradeMode;

// Color structures
typedef struct {
    union {
        struct { uint8_t r, g, b, a; };
        uint8_t channels[4];
        uint32_t value;
    };
} DitherateColor8;

typedef struct {
    union {
        struct { uint16_t r, g, b; };
        uint16_t channels[3];
        uint32_t value; // Packed: R(10) G(10) B(10)
    };
} DitherateColor10;

typedef struct {
    float r, g, b, a;
} DitherateColorF;

// Vector types for 3D
typedef struct {
    float x, y;
} DitherateVec2;

typedef struct {
    float x, y, z;
} DitherateVec3;

typedef struct {
    float x, y, z, w;
} DitherateVec4;

// Matrix 4x4 for 3D transformations
typedef struct {
    float m[16];
} DitherateMat4;

// ============================================================================
// Resolution Halving Configuration
// ============================================================================

typedef struct {
    bool enabled;
    int original_width;
    int original_height;
    int halved_width;
    int halved_height;
    DitheratePixelFormat target_format;
    bool auto_upscale;
    DitherateDitherMode upscale_dither_mode;
} DitherateResolutionHalving;

// ============================================================================
// Main Context
// ============================================================================

typedef struct DitherateContext DitherateContext;

// Create/Destroy context
DitherateContext* ditherate_create(int width, int height, DitheratePixelFormat format);
void ditherate_destroy(DitherateContext* ctx);

// Get/Set properties
int ditherate_get_width(DitherateContext* ctx);
int ditherate_get_height(DitherateContext* ctx);
DitheratePixelFormat ditherate_get_format(DitherateContext* ctx);
void* ditherate_get_pixels(DitherateContext* ctx);
size_t ditherate_get_pixel_count(DitherateContext* ctx);

// ============================================================================
// Resolution Halving API
// ============================================================================

// Enable resolution halving for enhanced color precision
void ditherate_enable_resolution_halving(DitherateContext* ctx, 
                                          DitherateResolutionHalving* config);

// Disable resolution halving
void ditherate_disable_resolution_halving(DitherateContext* ctx);

// Check if resolution halving is active
bool ditherate_is_resolution_halving_enabled(DitherateContext* ctx);

// Convert from standard to high-precision format using super-sampling
void ditherate_convert_to_high_precision(DitherateContext* ctx,
                                          uint8_t* source_pixels,
                                          int source_width,
                                          int source_height);

// Upscale from halved resolution with dithering
void ditherate_upscale_with_dither(DitherateContext* ctx,
                                    DitherateDitherMode mode);

// ============================================================================
// 2D Drawing Functions
// ============================================================================

void ditherate_clear(DitherateContext* ctx, DitherateColor8 color);
void ditherate_clear_f(DitherateContext* ctx, DitherateColorF color);

void ditherate_draw_pixel(DitherateContext* ctx, int x, int y, DitherateColor8 color);
void ditherate_draw_pixel_f(DitherateContext* ctx, int x, int y, DitherateColorF color);

void ditherate_draw_line(DitherateContext* ctx, 
                         int x0, int y0, int x1, int y1, 
                         DitherateColor8 color);

void ditherate_draw_rect(DitherateContext* ctx,
                         int x, int y, int width, int height,
                         DitherateColor8 color);

void ditherate_draw_rect_filled(DitherateContext* ctx,
                                 int x, int y, int width, int height,
                                 DitherateColor8 color);

void ditherate_draw_circle(DitherateContext* ctx,
                           int center_x, int center_y, int radius,
                           DitherateColor8 color);

void ditherate_draw_circle_filled(DitherateContext* ctx,
                                   int center_x, int center_y, int radius,
                                   DitherateColor8 color);

// ============================================================================
// 3D Drawing Functions (Basic)
// ============================================================================

void ditherate_set_projection_matrix(DitherateContext* ctx, DitherateMat4* proj);
void ditherate_set_view_matrix(DitherateContext* ctx, DitherateMat4* view);
void ditherate_set_model_matrix(DitherateContext* ctx, DitherateMat4* model);

void ditherate_draw_triangle(DitherateContext* ctx,
                              DitherateVec2 v0, DitherateVec2 v1, DitherateVec2 v2,
                              DitherateColor8 color);

void ditherate_draw_triangle_filled(DitherateContext* ctx,
                                     DitherateVec2 v0, DitherateVec2 v1, DitherateVec2 v2,
                                     DitherateColor8 c0, DitherateColor8 c1, DitherateColor8 c2);

// ============================================================================
// Dithering Functions
// ============================================================================

void ditherate_apply_dither(DitherateContext* ctx, DitherateDitherMode mode);
void ditherate_apply_dither_region(DitherateContext* ctx, 
                                    DitherateDitherMode mode,
                                    int x, int y, int width, int height);

// Custom dither matrix
void ditherate_set_dither_matrix(DitherateContext* ctx,
                                  float* matrix, int size);

// ============================================================================
// Color Grading Functions
// ============================================================================

void ditherate_apply_color_grade(DitherateContext* ctx, 
                                  DitherateColorGradeMode mode,
                                  float value);

void ditherate_apply_brightness(DitherateContext* ctx, float brightness);
void ditherate_apply_contrast(DitherateContext* ctx, float contrast);
void ditherate_apply_saturation(DitherateContext* ctx, float saturation);
void ditherate_apply_hue_rotation(DitherateContext* ctx, float degrees);
void ditherate_apply_grayscale(DitherateContext* ctx);
void ditherate_apply_sepia(DitherateContext* ctx, float intensity);

// Load and apply LUT (Look-Up Table)
bool ditherate_load_lut(DitherateContext* ctx, const char* lut_file_path);
void ditherate_apply_lut(DitherateContext* ctx);

// ============================================================================
// Pixel Access (for resolution halving manipulation)
// ============================================================================

DitherateColor8 ditherate_get_pixel(DitherateContext* ctx, int x, int y);
DitherateColor10 ditherate_get_pixel_10bit(DitherateContext* ctx, int x, int y);
void ditherate_set_pixel_10bit(DitherateContext* ctx, int x, int y, DitherateColor10 color);

// Blend multiple pixels into one high-precision pixel
DitherateColor10 ditherate_blend_pixels_to_10bit(DitherateContext* ctx,
                                                  DitherateColor8* pixels,
                                                  int count);

// ============================================================================
// Utility Functions
// ============================================================================

// Convert between color formats
DitherateColor8 ditherate_color10_to_color8(DitherateColor10 c10);
DitherateColor10 ditherate_color8_to_color10(DitherateColor8 c8);
DitherateColorF ditherate_color8_to_colorf(DitherateColor8 c8);
DitherateColor8 ditherate_colorf_to_color8(DitherateColorF cf);

// Save image (basic PPM format)
bool ditherate_save_ppm(DitherateContext* ctx, const char* filename);
bool ditherate_save_ppm_10bit(DitherateContext* ctx, const char* filename);

// Get library version
const char* ditherate_version(void);

#ifdef __cplusplus
}
#endif

#endif // DITHERATE_H
