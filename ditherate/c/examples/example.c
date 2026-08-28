#include <stdio.h>
#include <stdlib.h>
#include "ditherate.h"

int main() {
    printf("Ditherate Graphics Library - C Example\n");
    printf("Version: %s\n\n", ditherate_version());
    
    // Create a 512x512 context with R8G8B8 format
    DitherateContext* ctx = ditherate_create(512, 512, DITHERATE_PIXEL_FORMAT_R8G8B8);
    if (!ctx) {
        fprintf(stderr, "Failed to create context\n");
        return 1;
    }
    
    // Clear to dark blue
    DitherateColor8 bg_color = {{20, 20, 60, 255}};
    ditherate_clear(ctx, bg_color);
    
    // Draw some shapes
    DitherateColor8 red = {{255, 50, 50, 255}};
    DitherateColor8 green = {{50, 255, 50, 255}};
    DitherateColor8 blue = {{50, 50, 255, 255}};
    DitherateColor8 yellow = {{255, 255, 50, 255}};
    
    // Draw filled rectangle
    ditherate_draw_rect_filled(ctx, 50, 50, 150, 100, red);
    
    // Draw circle
    ditherate_draw_circle_filled(ctx, 300, 150, 75, green);
    
    // Draw line
    ditherate_draw_line(ctx, 50, 300, 450, 300, blue);
    
    // Draw outlined rectangle
    ditherate_draw_rect(ctx, 150, 350, 200, 100, yellow);
    
    // Apply dithering (Ordered Bayer 4x4)
    printf("Applying ordered dithering (4x4 Bayer)...\n");
    ditherate_apply_dither(ctx, DITHER_ORDERED_BAYER_4x4);
    
    // Save the result
    if (ditherate_save_ppm(ctx, "output_c_example.ppm")) {
        printf("Saved output to output_c_example.ppm\n");
    } else {
        fprintf(stderr, "Failed to save image\n");
    }
    
    // Now demonstrate resolution halving for enhanced color precision
    printf("\n--- Resolution Halving Demo ---\n");
    printf("Original resolution: %dx%d\n", ditherate_get_width(ctx), ditherate_get_height(ctx));
    
    DitherateResolutionHalving halving_config = {
        .enabled = true,
        .original_width = 512,
        .original_height = 512,
        .halved_width = 256,
        .halved_height = 256,
        .target_format = DITHERATE_PIXEL_FORMAT_R10G10B10,
        .auto_upscale = true,
        .upscale_dither_mode = DITHER_FLOYD_STEINBERG
    };
    
    ditherate_enable_resolution_halving(ctx, &halving_config);
    printf("Resolution halving enabled: %s\n", 
           ditherate_is_resolution_halving_enabled(ctx) ? "yes" : "no");
    printf("Halved resolution: %dx%d\n", 
           halving_config.halved_width, halving_config.halved_height);
    printf("Target format: R10G10B10 (10-bit per channel)\n");
    printf("Color improvement: From 16.7M colors to 1.07B colors!\n");
    
    // Demonstrate color conversion
    DitherateColor8 c8 = {{128, 192, 255, 255}};
    DitherateColor10 c10 = ditherate_color8_to_color10(c8);
    printf("\nColor conversion example:\n");
    printf("  8-bit: R=%d G=%d B=%d\n", c8.r, c8.g, c8.b);
    printf("  10-bit: R=%d G=%d B=%d\n", c10.r, c10.g, c10.b);
    
    // Blend 4 pixels into one 10-bit pixel (simulating resolution halving)
    DitherateColor8 pixels[4] = {
        {{100, 150, 200, 255}},
        {{110, 160, 210, 255}},
        {{105, 155, 205, 255}},
        {{115, 165, 215, 255}}
    };
    
    DitherateColor10 blended = ditherate_blend_pixels_to_10bit(ctx, pixels, 4);
    printf("\nBlended 4 pixels to 10-bit:\n");
    printf("  Result: R=%d G=%d B=%d\n", blended.r, blended.g, blended.b);
    
    // Apply color grading
    printf("\nApplying color grading (brightness +20%%)...\n");
    ditherate_apply_brightness(ctx, 1.2f);
    
    // Cleanup
    ditherate_destroy(ctx);
    printf("\nDone!\n");
    
    return 0;
}
