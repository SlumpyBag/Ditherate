#include "ditherate.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdio.h>

// ============================================================================
// Internal Structures
// ============================================================================

struct DitherateContext {
    int width;
    int height;
    DitheratePixelFormat format;
    void* pixels;
    size_t pixel_count;
    size_t bytes_per_pixel;
    
    // Resolution halving state
    DitherateResolutionHalving resolution_halving;
    bool is_halved_resolution;
    void* original_pixels;  // Backup of original resolution
    
    // Color grading LUT
    uint8_t* lut_r;
    uint8_t* lut_g;
    uint8_t* lut_b;
    bool lut_loaded;
    
    // Dither matrix (custom)
    float* custom_dither_matrix;
    int custom_dither_size;
    
    // 3D matrices
    DitherateMat4 projection_matrix;
    DitherateMat4 view_matrix;
    DitherateMat4 model_matrix;
};

// ============================================================================
// Bayer Dither Matrices
// ============================================================================

static const float BAYER_2x2[2][2] = {
    {0.0f, 2.0f},
    {3.0f, 1.0f}
};

static const float BAYER_4x4[4][4] = {
    {0.0f,  8.0f,  2.0f, 10.0f},
    {12.0f, 4.0f, 14.0f, 6.0f},
    {3.0f,  11.0f, 1.0f, 9.0f},
    {15.0f, 7.0f, 13.0f, 5.0f}
};

static const float BAYER_8x8[8][8] = {
    {0.0f, 32.0f, 8.0f, 40.0f, 2.0f, 34.0f, 10.0f, 42.0f},
    {48.0f, 16.0f, 56.0f, 24.0f, 50.0f, 18.0f, 58.0f, 26.0f},
    {12.0f, 44.0f, 4.0f, 36.0f, 14.0f, 46.0f, 6.0f, 38.0f},
    {60.0f, 28.0f, 52.0f, 20.0f, 62.0f, 30.0f, 54.0f, 22.0f},
    {3.0f, 35.0f, 11.0f, 43.0f, 1.0f, 33.0f, 9.0f, 41.0f},
    {51.0f, 19.0f, 59.0f, 27.0f, 49.0f, 17.0f, 57.0f, 25.0f},
    {15.0f, 47.0f, 7.0f, 39.0f, 13.0f, 45.0f, 5.0f, 37.0f},
    {63.0f, 31.0f, 55.0f, 23.0f, 61.0f, 29.0f, 53.0f, 21.0f}
};

// ============================================================================
// Helper Functions
// ============================================================================

static size_t get_bytes_per_pixel(DitheratePixelFormat format) {
    switch (format) {
        case DITHERATE_PIXEL_FORMAT_R8G8B8:
            return 3;
        case DITHERATE_PIXEL_FORMAT_R8G8B8A8:
            return 4;
        case DITHERATE_PIXEL_FORMAT_R10G10B10:
            return 4;  // Packed in 32 bits
        case DITHERATE_PIXEL_FORMAT_R16G16B16:
            return 6;
        case DITHERATE_PIXEL_FORMAT_R32F_G32F_B32F:
            return 12;
        default:
            return 3;
    }
}

static DitherateColor8 get_pixel_color8(DitherateContext* ctx, int x, int y) {
    if (x < 0 || x >= ctx->width || y < 0 || y >= ctx->height) {
        return (DitherateColor8){{0, 0, 0, 0}};
    }
    
    uint8_t* pixels = (uint8_t*)ctx->pixels;
    size_t idx = (y * ctx->width + x) * ctx->bytes_per_pixel;
    
    DitherateColor8 color;
    color.r = pixels[idx];
    color.g = pixels[idx + 1];
    color.b = pixels[idx + 2];
    color.a = (ctx->bytes_per_pixel >= 4) ? pixels[idx + 3] : 255;
    
    return color;
}

static void set_pixel_color8(DitherateContext* ctx, int x, int y, DitherateColor8 color) {
    if (x < 0 || x >= ctx->width || y < 0 || y >= ctx->height) {
        return;
    }
    
    uint8_t* pixels = (uint8_t*)ctx->pixels;
    size_t idx = (y * ctx->width + x) * ctx->bytes_per_pixel;
    
    pixels[idx] = color.r;
    pixels[idx + 1] = color.g;
    pixels[idx + 2] = color.b;
    if (ctx->bytes_per_pixel >= 4) {
        pixels[idx + 3] = color.a;
    }
}

// ============================================================================
// Context Management
// ============================================================================

DitherateContext* ditherate_create(int width, int height, DitheratePixelFormat format) {
    if (width <= 0 || height <= 0) {
        return NULL;
    }
    
    DitherateContext* ctx = (DitherateContext*)calloc(1, sizeof(DitherateContext));
    if (!ctx) {
        return NULL;
    }
    
    ctx->width = width;
    ctx->height = height;
    ctx->format = format;
    ctx->bytes_per_pixel = get_bytes_per_pixel(format);
    ctx->pixel_count = width * height;
    
    ctx->pixels = calloc(ctx->pixel_count, ctx->bytes_per_pixel);
    if (!ctx->pixels) {
        free(ctx);
        return NULL;
    }
    
    // Initialize resolution halving config
    ctx->resolution_halving.enabled = false;
    ctx->resolution_halving.original_width = width;
    ctx->resolution_halving.original_height = height;
    ctx->resolution_halving.halved_width = width / 2;
    ctx->resolution_halving.halved_height = height / 2;
    ctx->is_halved_resolution = false;
    
    // Initialize identity matrices
    memset(&ctx->projection_matrix, 0, sizeof(DitherateMat4));
    memset(&ctx->view_matrix, 0, sizeof(DitherateMat4));
    memset(&ctx->model_matrix, 0, sizeof(DitherateMat4));
    
    // Set identity matrix for model
    ctx->model_matrix.m[0] = 1.0f;
    ctx->model_matrix.m[5] = 1.0f;
    ctx->model_matrix.m[10] = 1.0f;
    ctx->model_matrix.m[15] = 1.0f;
    
    ctx->lut_loaded = false;
    ctx->custom_dither_matrix = NULL;
    ctx->custom_dither_size = 0;
    
    return ctx;
}

void ditherate_destroy(DitherateContext* ctx) {
    if (!ctx) return;
    
    if (ctx->pixels) free(ctx->pixels);
    if (ctx->original_pixels) free(ctx->original_pixels);
    if (ctx->lut_r) free(ctx->lut_r);
    if (ctx->lut_g) free(ctx->lut_g);
    if (ctx->lut_b) free(ctx->lut_b);
    if (ctx->custom_dither_matrix) free(ctx->custom_dither_matrix);
    
    free(ctx);
}

int ditherate_get_width(DitherateContext* ctx) {
    return ctx ? ctx->width : 0;
}

int ditherate_get_height(DitherateContext* ctx) {
    return ctx ? ctx->height : 0;
}

DitheratePixelFormat ditherate_get_format(DitherateContext* ctx) {
    return ctx ? ctx->format : DITHERATE_PIXEL_FORMAT_R8G8B8;
}

void* ditherate_get_pixels(DitherateContext* ctx) {
    return ctx ? ctx->pixels : NULL;
}

size_t ditherate_get_pixel_count(DitherateContext* ctx) {
    return ctx ? ctx->pixel_count : 0;
}

// ============================================================================
// Resolution Halving Implementation
// ============================================================================

void ditherate_enable_resolution_halving(DitherateContext* ctx, 
                                          DitherateResolutionHalving* config) {
    if (!ctx || !config) return;
    
    ctx->resolution_halving = *config;
    ctx->resolution_halving.enabled = true;
    
    // Allocate buffer for original resolution if needed
    if (!ctx->original_pixels) {
        ctx->original_pixels = calloc(ctx->resolution_halving.original_width * 
                                       ctx->resolution_halving.original_height, 
                                      ctx->bytes_per_pixel);
    }
    
    ctx->is_halved_resolution = true;
}

void ditherate_disable_resolution_halving(DitherateContext* ctx) {
    if (!ctx) return;
    
    ctx->resolution_halving.enabled = false;
    ctx->is_halved_resolution = false;
}

bool ditherate_is_resolution_halving_enabled(DitherateContext* ctx) {
    return ctx ? ctx->resolution_halving.enabled : false;
}

// Convert 4 R8G8B8 pixels to 1 R10G10B10 pixel by averaging and storing in higher precision
DitherateColor10 ditherate_blend_pixels_to_10bit(DitherateContext* ctx,
                                                  DitherateColor8* pixels,
                                                  int count) {
    if (!ctx || !pixels || count <= 0) {
        return (DitherateColor10){{0, 0, 0}};
    }
    
    uint32_t r_sum = 0, g_sum = 0, b_sum = 0;
    
    for (int i = 0; i < count; i++) {
        r_sum += pixels[i].r;
        g_sum += pixels[i].g;
        b_sum += pixels[i].b;
    }
    
    // Average the values
    uint32_t r_avg = r_sum / count;
    uint32_t g_avg = g_sum / count;
    uint32_t b_avg = b_sum / count;
    
    // Convert from 8-bit to 10-bit (scale up)
    // 8-bit: 0-255, 10-bit: 0-1023
    // Formula: value_10bit = (value_8bit * 1023) / 255 ≈ value_8bit * 4
    uint16_t r_10bit = (uint16_t)((r_avg * 1023) / 255);
    uint16_t g_10bit = (uint16_t)((g_avg * 1023) / 255);
    uint16_t b_10bit = (uint16_t)((b_avg * 1023) / 255);
    
    DitherateColor10 result;
    result.r = r_10bit;
    result.g = g_10bit;
    result.b = b_10bit;
    
    return result;
}

// Helper to get pixel from raw source buffer
static DitherateColor8 get_pixel_from_source(uint8_t* pixels, int width, int height, int x, int y) {
    if (x < 0 || x >= width || y < 0 || y >= height) {
        return (DitherateColor8){{0, 0, 0, 0}};
    }
    
    size_t idx = (y * width + x) * 3;  // Assume R8G8B8
    DitherateColor8 color;
    color.r = pixels[idx];
    color.g = pixels[idx + 1];
    color.b = pixels[idx + 2];
    color.a = 255;
    return color;
}

void ditherate_convert_to_high_precision(DitherateContext* ctx,
                                          uint8_t* source_pixels,
                                          int source_width,
                                          int source_height) {
    if (!ctx || !source_pixels) return;
    
    int halved_width = source_width / 2;
    int halved_height = source_height / 2;
    
    // Process each 2x2 block from source
    for (int y = 0; y < halved_height; y++) {
        for (int x = 0; x < halved_width; x++) {
            DitherateColor8 block[4];
            
            // Get 4 pixels from 2x2 block
            block[0] = get_pixel_from_source(source_pixels, source_width, source_height, 
                                             x * 2, y * 2);
            block[1] = get_pixel_from_source(source_pixels, source_width, source_height, 
                                             x * 2 + 1, y * 2);
            block[2] = get_pixel_from_source(source_pixels, source_width, source_height, 
                                             x * 2, y * 2 + 1);
            block[3] = get_pixel_from_source(source_pixels, source_width, source_height, 
                                             x * 2 + 1, y * 2 + 1);
            
            // Blend to 10-bit
            DitherateColor10 blended = ditherate_blend_pixels_to_10bit(ctx, block, 4);
            
            // Set in destination
            ditherate_set_pixel_10bit(ctx, x, y, blended);
        }
    }
}

void ditherate_upscale_with_dither(DitherateContext* ctx,
                                    DitherateDitherMode mode) {
    if (!ctx || !ctx->is_halved_resolution) return;
    
    // Create temporary buffer for upscaled image
    int orig_width = ctx->resolution_halving.original_width;
    int orig_height = ctx->resolution_halving.original_height;
    uint8_t* upscaled = calloc(orig_width * orig_height, ctx->bytes_per_pixel);
    
    if (!upscaled) return;
    
    // Simple nearest-neighbor upscale first
    for (int y = 0; y < orig_height; y++) {
        for (int x = 0; x < orig_width; x++) {
            int src_x = x / 2;
            int src_y = y / 2;
            
            DitherateColor10 c10 = ditherate_get_pixel_10bit(ctx, src_x, src_y);
            DitherateColor8 c8 = ditherate_color10_to_color8(c10);
            
            size_t idx = (y * orig_width + x) * ctx->bytes_per_pixel;
            upscaled[idx] = c8.r;
            upscaled[idx + 1] = c8.g;
            upscaled[idx + 2] = c8.b;
            if (ctx->bytes_per_pixel >= 4) {
                upscaled[idx + 3] = c8.a;
            }
        }
    }
    
    // Apply dithering if requested
    // (Would need to temporarily swap buffers - simplified here)
    
    free(upscaled);
}

// ============================================================================
// 2D Drawing Functions
// ============================================================================

void ditherate_clear(DitherateContext* ctx, DitherateColor8 color) {
    if (!ctx) return;
    
    uint8_t* pixels = (uint8_t*)ctx->pixels;
    for (size_t i = 0; i < ctx->pixel_count; i++) {
        size_t idx = i * ctx->bytes_per_pixel;
        pixels[idx] = color.r;
        pixels[idx + 1] = color.g;
        pixels[idx + 2] = color.b;
        if (ctx->bytes_per_pixel >= 4) {
            pixels[idx + 3] = color.a;
        }
    }
}

void ditherate_clear_f(DitherateContext* ctx, DitherateColorF color) {
    DitherateColor8 c8;
    c8.r = (uint8_t)(color.r * 255.0f);
    c8.g = (uint8_t)(color.g * 255.0f);
    c8.b = (uint8_t)(color.b * 255.0f);
    c8.a = (uint8_t)(color.a * 255.0f);
    ditherate_clear(ctx, c8);
}

void ditherate_draw_pixel(DitherateContext* ctx, int x, int y, DitherateColor8 color) {
    set_pixel_color8(ctx, x, y, color);
}

void ditherate_draw_pixel_f(DitherateContext* ctx, int x, int y, DitherateColorF color) {
    DitherateColor8 c8 = ditherate_colorf_to_color8(color);
    set_pixel_color8(ctx, x, y, c8);
}

// Bresenham's line algorithm
void ditherate_draw_line(DitherateContext* ctx, 
                         int x0, int y0, int x1, int y1, 
                         DitherateColor8 color) {
    if (!ctx) return;
    
    int dx = abs(x1 - x0);
    int dy = abs(y1 - y0);
    int sx = (x0 < x1) ? 1 : -1;
    int sy = (y0 < y1) ? 1 : -1;
    int err = (dx > dy) ? dx : -dy;
    
    while (true) {
        ditherate_draw_pixel(ctx, x0, y0, color);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 < dx) { err += dx; y0 += sy; }
    }
}

void ditherate_draw_rect(DitherateContext* ctx,
                         int x, int y, int width, int height,
                         DitherateColor8 color) {
    if (!ctx) return;
    
    // Top and bottom edges
    ditherate_draw_line(ctx, x, y, x + width, y, color);
    ditherate_draw_line(ctx, x, y + height, x + width, y + height, color);
    
    // Left and right edges
    ditherate_draw_line(ctx, x, y, x, y + height, color);
    ditherate_draw_line(ctx, x + width, y, x + width, y + height, color);
}

void ditherate_draw_rect_filled(DitherateContext* ctx,
                                 int x, int y, int width, int height,
                                 DitherateColor8 color) {
    if (!ctx) return;
    
    for (int iy = y; iy < y + height; iy++) {
        for (int ix = x; ix < x + width; ix++) {
            ditherate_draw_pixel(ctx, ix, iy, color);
        }
    }
}

// Midpoint circle algorithm
void ditherate_draw_circle(DitherateContext* ctx,
                           int center_x, int center_y, int radius,
                           DitherateColor8 color) {
    if (!ctx || radius <= 0) return;
    
    int x = radius;
    int y = 0;
    int err = 0;
    
    while (x >= y) {
        ditherate_draw_pixel(ctx, center_x + x, center_y + y, color);
        ditherate_draw_pixel(ctx, center_x + y, center_y + x, color);
        ditherate_draw_pixel(ctx, center_x - y, center_y + x, color);
        ditherate_draw_pixel(ctx, center_x - x, center_y + y, color);
        ditherate_draw_pixel(ctx, center_x - x, center_y - y, color);
        ditherate_draw_pixel(ctx, center_x - y, center_y - x, color);
        ditherate_draw_pixel(ctx, center_x + y, center_y - x, color);
        ditherate_draw_pixel(ctx, center_x + x, center_y - y, color);
        
        y++;
        err += 1 + 2 * y;
        if (2 * (err - x) + 1 > 0) {
            x--;
            err += 1 - 2 * x;
        }
    }
}

void ditherate_draw_circle_filled(DitherateContext* ctx,
                                   int center_x, int center_y, int radius,
                                   DitherateColor8 color) {
    if (!ctx || radius <= 0) return;
    
    for (int y = -radius; y <= radius; y++) {
        for (int x = -radius; x <= radius; x++) {
            if (x * x + y * y <= radius * radius) {
                ditherate_draw_pixel(ctx, center_x + x, center_y + y, color);
            }
        }
    }
}

// ============================================================================
// Dithering Implementation
// ============================================================================

void ditherate_apply_dither(DitherateContext* ctx, DitherateDitherMode mode) {
    ditherate_apply_dither_region(ctx, mode, 0, 0, ctx->width, ctx->height);
}

void ditherate_apply_dither_region(DitherateContext* ctx, 
                                    DitherateDitherMode mode,
                                    int x, int y, int width, int height) {
    if (!ctx) return;
    
    int end_x = x + width;
    int end_y = y + height;
    
    if (end_x > ctx->width) end_x = ctx->width;
    if (end_y > ctx->height) end_y = ctx->height;
    
    for (int iy = y; iy < end_y; iy++) {
        for (int ix = x; ix < end_x; ix++) {
            DitherateColor8 pixel = get_pixel_color8(ctx, ix, iy);
            
            float r = pixel.r;
            float g = pixel.g;
            float b = pixel.b;
            
            float dither_value = 0.0f;
            
            switch (mode) {
                case DITHER_ORDERED_BAYER_2x2: {
                    int mx = ix % 2;
                    int my = iy % 2;
                    dither_value = (BAYER_2x2[my][mx] / 4.0f) - 0.5f;
                    break;
                }
                case DITHER_ORDERED_BAYER_4x4: {
                    int mx = ix % 4;
                    int my = iy % 4;
                    dither_value = (BAYER_4x4[my][mx] / 16.0f) - 0.5f;
                    break;
                }
                case DITHER_ORDERED_BAYER_8x8: {
                    int mx = ix % 8;
                    int my = iy % 8;
                    dither_value = (BAYER_8x8[my][mx] / 64.0f) - 0.5f;
                    break;
                }
                case DITHER_RANDOM: {
                    dither_value = ((float)rand() / RAND_MAX) - 0.5f;
                    break;
                }
                default:
                    continue;
            }
            
            // Apply dither
            r = fmaxf(0.0f, fminf(255.0f, r + dither_value * 32.0f));
            g = fmaxf(0.0f, fminf(255.0f, g + dither_value * 32.0f));
            b = fmaxf(0.0f, fminf(255.0f, b + dither_value * 32.0f));
            
            pixel.r = (uint8_t)r;
            pixel.g = (uint8_t)g;
            pixel.b = (uint8_t)b;
            
            set_pixel_color8(ctx, ix, iy, pixel);
        }
    }
}

void ditherate_set_dither_matrix(DitherateContext* ctx,
                                  float* matrix, int size) {
    if (!ctx || !matrix || size <= 0) return;
    
    if (ctx->custom_dither_matrix) {
        free(ctx->custom_dither_matrix);
    }
    
    ctx->custom_dither_matrix = (float*)malloc(size * size * sizeof(float));
    ctx->custom_dither_size = size;
    
    memcpy(ctx->custom_dither_matrix, matrix, size * size * sizeof(float));
}

// ============================================================================
// Color Grading Implementation
// ============================================================================

void ditherate_apply_brightness(DitherateContext* ctx, float brightness) {
    if (!ctx) return;
    
    for (size_t i = 0; i < ctx->pixel_count; i++) {
        DitherateColor8 pixel = get_pixel_color8(ctx, i % ctx->width, i / ctx->width);
        
        pixel.r = (uint8_t)fmaxf(0.0f, fminf(255.0f, pixel.r * brightness));
        pixel.g = (uint8_t)fmaxf(0.0f, fminf(255.0f, pixel.g * brightness));
        pixel.b = (uint8_t)fmaxf(0.0f, fminf(255.0f, pixel.b * brightness));
        
        set_pixel_color8(ctx, i % ctx->width, i / ctx->width, pixel);
    }
}

void ditherate_apply_contrast(DitherateContext* ctx, float contrast) {
    if (!ctx) return;
    
    float factor = (259.0f * (contrast + 255.0f)) / (255.0f * (259.0f - contrast));
    
    for (size_t i = 0; i < ctx->pixel_count; i++) {
        DitherateColor8 pixel = get_pixel_color8(ctx, i % ctx->width, i / ctx->width);
        
        pixel.r = (uint8_t)fmaxf(0.0f, fminf(255.0f, factor * (pixel.r - 128.0f) + 128.0f));
        pixel.g = (uint8_t)fmaxf(0.0f, fminf(255.0f, factor * (pixel.g - 128.0f) + 128.0f));
        pixel.b = (uint8_t)fmaxf(0.0f, fminf(255.0f, factor * (pixel.b - 128.0f) + 128.0f));
        
        set_pixel_color8(ctx, i % ctx->width, i / ctx->width, pixel);
    }
}

void ditherate_apply_saturation(DitherateContext* ctx, float saturation) {
    if (!ctx) return;
    
    for (size_t i = 0; i < ctx->pixel_count; i++) {
        DitherateColor8 pixel = get_pixel_color8(ctx, i % ctx->width, i / ctx->width);
        
        // Convert to luminance
        float lum = 0.299f * pixel.r + 0.587f * pixel.g + 0.114f * pixel.b;
        
        // Interpolate between grayscale and original
        pixel.r = (uint8_t)fmaxf(0.0f, fminf(255.0f, lum + (pixel.r - lum) * saturation));
        pixel.g = (uint8_t)fmaxf(0.0f, fminf(255.0f, lum + (pixel.g - lum) * saturation));
        pixel.b = (uint8_t)fmaxf(0.0f, fminf(255.0f, lum + (pixel.b - lum) * saturation));
        
        set_pixel_color8(ctx, i % ctx->width, i / ctx->width, pixel);
    }
}

void ditherate_apply_grayscale(DitherateContext* ctx) {
    ditherate_apply_saturation(ctx, 0.0f);
}

void ditherate_apply_sepia(DitherateContext* ctx, float intensity) {
    if (!ctx) return;
    
    for (size_t i = 0; i < ctx->pixel_count; i++) {
        DitherateColor8 pixel = get_pixel_color8(ctx, i % ctx->width, i / ctx->width);
        
        float r = pixel.r;
        float g = pixel.g;
        float b = pixel.b;
        
        pixel.r = (uint8_t)fmaxf(0.0f, fminf(255.0f, 
            (r * 0.393f + g * 0.769f + b * 0.189f) * intensity));
        pixel.g = (uint8_t)fmaxf(0.0f, fminf(255.0f, 
            (r * 0.349f + g * 0.686f + b * 0.168f) * intensity));
        pixel.b = (uint8_t)fmaxf(0.0f, fminf(255.0f, 
            (r * 0.272f + g * 0.534f + b * 0.131f) * intensity));
        
        set_pixel_color8(ctx, i % ctx->width, i / ctx->width, pixel);
    }
}

void ditherate_apply_hue_rotation(DitherateContext* ctx, float degrees) {
    if (!ctx) return;
    
    float cos_a = cosf(degrees * 3.14159265f / 180.0f);
    float sin_a = sinf(degrees * 3.14159265f / 180.0f);
    
    for (size_t i = 0; i < ctx->pixel_count; i++) {
        DitherateColor8 pixel = get_pixel_color8(ctx, i % ctx->width, i / ctx->width);
        
        float r = pixel.r / 255.0f;
        float g = pixel.g / 255.0f;
        float b = pixel.b / 255.0f;
        
        // RGB to YIQ
        float y = 0.299f * r + 0.587f * g + 0.114f * b;
        float i = 0.596f * r - 0.274f * g - 0.322f * b;
        float q = 0.211f * r - 0.523f * g + 0.312f * b;
        
        // Rotate hue
        float i_new = i * cos_a - q * sin_a;
        float q_new = i * sin_a + q * cos_a;
        
        // YIQ back to RGB
        r = y + 0.956f * i_new + 0.621f * q_new;
        g = y - 0.272f * i_new - 0.647f * q_new;
        b = y - 1.106f * i_new + 1.703f * q_new;
        
        pixel.r = (uint8_t)fmaxf(0.0f, fminf(255.0f, r * 255.0f));
        pixel.g = (uint8_t)fmaxf(0.0f, fminf(255.0f, g * 255.0f));
        pixel.b = (uint8_t)fmaxf(0.0f, fminf(255.0f, b * 255.0f));
        
        set_pixel_color8(ctx, i % ctx->width, i / ctx->width, pixel);
    }
}

void ditherate_apply_color_grade(DitherateContext* ctx, 
                                  DitherateColorGradeMode mode,
                                  float value) {
    if (!ctx) return;
    
    switch (mode) {
        case COLOR_GRADE_BRIGHTNESS:
            ditherate_apply_brightness(ctx, value);
            break;
        case COLOR_GRADE_CONTRAST:
            ditherate_apply_contrast(ctx, value);
            break;
        case COLOR_GRADE_SATURATION:
            ditherate_apply_saturation(ctx, value);
            break;
        case COLOR_GRADE_HUE_ROTATION:
            ditherate_apply_hue_rotation(ctx, value);
            break;
        case COLOR_GRADE_GRAYSCALE:
            ditherate_apply_grayscale(ctx);
            break;
        case COLOR_GRADE_SEPIA:
            ditherate_apply_sepia(ctx, value);
            break;
        default:
            break;
    }
}

bool ditherate_load_lut(DitherateContext* ctx, const char* lut_file_path) {
    // Placeholder - would load .cube or similar LUT file
    if (!ctx || !lut_file_path) return false;
    
    // Allocate LUT tables
    ctx->lut_r = (uint8_t*)malloc(256 * sizeof(uint8_t));
    ctx->lut_g = (uint8_t*)malloc(256 * sizeof(uint8_t));
    ctx->lut_b = (uint8_t*)malloc(256 * sizeof(uint8_t));
    
    if (!ctx->lut_r || !ctx->lut_g || !ctx->lut_b) {
        if (ctx->lut_r) free(ctx->lut_r);
        if (ctx->lut_g) free(ctx->lut_g);
        if (ctx->lut_b) free(ctx->lut_b);
        ctx->lut_r = ctx->lut_g = ctx->lut_b = NULL;
        return false;
    }
    
    // Initialize with identity LUT
    for (int i = 0; i < 256; i++) {
        ctx->lut_r[i] = i;
        ctx->lut_g[i] = i;
        ctx->lut_b[i] = i;
    }
    
    ctx->lut_loaded = true;
    return true;
}

void ditherate_apply_lut(DitherateContext* ctx) {
    if (!ctx || !ctx->lut_loaded) return;
    
    for (size_t i = 0; i < ctx->pixel_count; i++) {
        DitherateColor8 pixel = get_pixel_color8(ctx, i % ctx->width, i / ctx->width);
        
        pixel.r = ctx->lut_r[pixel.r];
        pixel.g = ctx->lut_g[pixel.g];
        pixel.b = ctx->lut_b[pixel.b];
        
        set_pixel_color8(ctx, i % ctx->width, i / ctx->width, pixel);
    }
}

// ============================================================================
// Pixel Access & Conversion
// ============================================================================

DitherateColor8 ditherate_get_pixel(DitherateContext* ctx, int x, int y) {
    return get_pixel_color8(ctx, x, y);
}

DitherateColor10 ditherate_get_pixel_10bit(DitherateContext* ctx, int x, int y) {
    DitherateColor8 c8 = get_pixel_color8(ctx, x, y);
    return ditherate_color8_to_color10(c8);
}

void ditherate_set_pixel_10bit(DitherateContext* ctx, int x, int y, DitherateColor10 color) {
    if (!ctx || x < 0 || x >= ctx->width || y < 0 || y >= ctx->height) return;
    
    // Convert 10-bit to current format
    if (ctx->format == DITHERATE_PIXEL_FORMAT_R10G10B10) {
        uint32_t* pixels = (uint32_t*)ctx->pixels;
        size_t idx = y * ctx->width + x;
        pixels[idx] = (color.r & 0x3FF) | ((color.g & 0x3FF) << 10) | ((color.b & 0x3FF) << 20);
    } else {
        DitherateColor8 c8 = ditherate_color10_to_color8(color);
        set_pixel_color8(ctx, x, y, c8);
    }
}

DitherateColor8 ditherate_color10_to_color8(DitherateColor10 c10) {
    DitherateColor8 c8;
    c8.r = (uint8_t)((c10.r * 255) / 1023);
    c8.g = (uint8_t)((c10.g * 255) / 1023);
    c8.b = (uint8_t)((c10.b * 255) / 1023);
    c8.a = 255;
    return c8;
}

DitherateColor10 ditherate_color8_to_color10(DitherateColor8 c8) {
    DitherateColor10 c10;
    c10.r = (uint16_t)((c8.r * 1023) / 255);
    c10.g = (uint16_t)((c8.g * 1023) / 255);
    c10.b = (uint16_t)((c8.b * 1023) / 255);
    return c10;
}

DitherateColorF ditherate_color8_to_colorf(DitherateColor8 c8) {
    DitherateColorF cf;
    cf.r = c8.r / 255.0f;
    cf.g = c8.g / 255.0f;
    cf.b = c8.b / 255.0f;
    cf.a = c8.a / 255.0f;
    return cf;
}

DitherateColor8 ditherate_colorf_to_color8(DitherateColorF cf) {
    DitherateColor8 c8;
    c8.r = (uint8_t)(fmaxf(0.0f, fminf(1.0f, cf.r)) * 255.0f);
    c8.g = (uint8_t)(fmaxf(0.0f, fminf(1.0f, cf.g)) * 255.0f);
    c8.b = (uint8_t)(fmaxf(0.0f, fminf(1.0f, cf.b)) * 255.0f);
    c8.a = (uint8_t)(fmaxf(0.0f, fminf(1.0f, cf.a)) * 255.0f);
    return c8;
}

// ============================================================================
// File I/O
// ============================================================================

bool ditherate_save_ppm(DitherateContext* ctx, const char* filename) {
    if (!ctx || !filename) return false;
    
    FILE* f = fopen(filename, "wb");
    if (!f) return false;
    
    fprintf(f, "P6\n%d %d\n255\n", ctx->width, ctx->height);
    
    uint8_t* pixels = (uint8_t*)ctx->pixels;
    for (size_t i = 0; i < ctx->pixel_count; i++) {
        size_t idx = i * ctx->bytes_per_pixel;
        fwrite(&pixels[idx], 1, 3, f);  // Write RGB only
    }
    
    fclose(f);
    return true;
}

bool ditherate_save_ppm_10bit(DitherateContext* ctx, const char* filename) {
    if (!ctx || !filename) return false;
    
    FILE* f = fopen(filename, "wb");
    if (!f) return false;
    
    // Use PPM with max value 1023 for 10-bit
    fprintf(f, "P6\n%d %d\n1023\n", ctx->width, ctx->height);
    
    uint16_t* pixels = (uint16_t*)ctx->pixels;
    for (size_t i = 0; i < ctx->pixel_count; i++) {
        // Write 10-bit values as big-endian
        uint16_t r = pixels[i * 2];
        uint16_t g = pixels[i * 2 + 1];
        uint16_t b = pixels[i * 2 + 2];
        
        uint8_t buf[6];
        buf[0] = (r >> 8) & 0xFF;
        buf[1] = r & 0xFF;
        buf[2] = (g >> 8) & 0xFF;
        buf[3] = g & 0xFF;
        buf[4] = (b >> 8) & 0xFF;
        buf[5] = b & 0xFF;
        
        fwrite(buf, 1, 6, f);
    }
    
    fclose(f);
    return true;
}

const char* ditherate_version(void) {
    return "1.0.0";
}
