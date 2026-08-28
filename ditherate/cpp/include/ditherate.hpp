#ifndef DITHERATE_HPP
#define DITHERATE_HPP

#include <cstdint>
#include <cstddef>
#include <vector>
#include <string>
#include <memory>
#include <cmath>
#include <algorithm>

namespace ditherate {

// ============================================================================
// Enums
// ============================================================================

enum class PixelFormat {
    R8G8B8 = 0,
    R8G8B8A8,
    R10G10B10,
    R16G16B16,
    R32F_G32F_B32F
};

enum class RenderMode {
    Mode2D = 0,
    Mode3D
};

enum class DitherMode {
    None = 0,
    FloydSteinberg,
    OrderedBayer2x2,
    OrderedBayer4x4,
    OrderedBayer8x8,
    Random,
    BlueNoise,
    Atkinson
};

enum class ColorGradeMode {
    None = 0,
    Brightness,
    Contrast,
    Saturation,
    HueRotation,
    LUT,
    Sepia,
    Grayscale
};

// ============================================================================
// Color Types
// ============================================================================

struct Color8 {
    uint8_t r, g, b, a;
    
    Color8() : r(0), g(0), b(0), a(255) {}
    Color8(uint8_t r_, uint8_t g_, uint8_t b_, uint8_t a_ = 255) 
        : r(r_), g(g_), b(b_), a(a_) {}
    
    static Color8 fromHex(uint32_t hex) {
        return Color8(
            (hex >> 16) & 0xFF,
            (hex >> 8) & 0xFF,
            hex & 0xFF,
            (hex >> 24) & 0xFF
        );
    }
};

struct Color10 {
    uint16_t r, g, b;
    
    Color10() : r(0), g(0), b(0) {}
    Color10(uint16_t r_, uint16_t g_, uint16_t b_) 
        : r(r_), g(g_), b(b_) {}
    
    // Pack into 32-bit value: R(10) G(10) B(10)
    uint32_t pack() const {
        return (r & 0x3FF) | ((g & 0x3FF) << 10) | ((b & 0x3FF) << 20);
    }
    
    static Color10 unpack(uint32_t value) {
        return Color10(
            value & 0x3FF,
            (value >> 10) & 0x3FF,
            (value >> 20) & 0x3FF
        );
    }
};

struct ColorF {
    float r, g, b, a;
    
    ColorF() : r(0), g(0), b(0), a(1.0f) {}
    ColorF(float r_, float g_, float b_, float a_ = 1.0f) 
        : r(r_), g(g_), b(b_), a(a_) {}
    
    Color8 toColor8() const {
        return Color8(
            static_cast<uint8_t>(std::max(0.0f, std::min(1.0f, r)) * 255.0f),
            static_cast<uint8_t>(std::max(0.0f, std::min(1.0f, g)) * 255.0f),
            static_cast<uint8_t>(std::max(0.0f, std::min(1.0f, b)) * 255.0f),
            static_cast<uint8_t>(std::max(0.0f, std::min(1.0f, a)) * 255.0f)
        );
    }
    
    static ColorF fromColor8(const Color8& c8) {
        return ColorF(
            c8.r / 255.0f,
            c8.g / 255.0f,
            c8.b / 255.0f,
            c8.a / 255.0f
        );
    }
};

// ============================================================================
// Vector & Matrix Types for 3D
// ============================================================================

struct Vec2 {
    float x, y;
    Vec2() : x(0), y(0) {}
    Vec2(float x_, float y_) : x(x_), y(y_) {}
};

struct Vec3 {
    float x, y, z;
    Vec3() : x(0), y(0), z(0) {}
    Vec3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}
};

struct Vec4 {
    float x, y, z, w;
    Vec4() : x(0), y(0), z(0), w(0) {}
    Vec4(float x_, float y_, float z_, float w_) : x(x_), y(y_), z(z_), w(w_) {}
};

struct Mat4 {
    float m[16];
    
    Mat4() {
        for (int i = 0; i < 16; i++) m[i] = 0.0f;
        m[0] = m[5] = m[10] = m[15] = 1.0f;  // Identity
    }
    
    static Mat4 identity() {
        return Mat4();
    }
    
    static Mat4 perspective(float fov, float aspect, float near, float far) {
        Mat4 result;
        float tanHalfFov = std::tan(fov / 2.0f);
        
        result.m[0] = 1.0f / (aspect * tanHalfFov);
        result.m[5] = 1.0f / tanHalfFov;
        result.m[10] = -(far + near) / (far - near);
        result.m[11] = -1.0f;
        result.m[14] = -(2.0f * far * near) / (far - near);
        result.m[15] = 0.0f;
        
        return result;
    }
};

// ============================================================================
// Resolution Halving Configuration
// ============================================================================

struct ResolutionHalvingConfig {
    bool enabled = false;
    int original_width = 0;
    int original_height = 0;
    int halved_width = 0;
    int halved_height = 0;
    PixelFormat target_format = PixelFormat::R10G10B10;
    bool auto_upscale = true;
    DitherMode upscale_dither_mode = DitherMode::FloydSteinberg;
};

// ============================================================================
// Main Context Class
// ============================================================================

class Context {
public:
    Context(int width, int height, PixelFormat format = PixelFormat::R8G8B8);
    ~Context();
    
    // Properties
    int width() const { return width_; }
    int height() const { return height_; }
    PixelFormat format() const { return format_; }
    void* pixels() { return pixels_.data(); }
    const void* pixels() const { return pixels_.data(); }
    size_t pixelCount() const { return pixels_.size() / bytesPerPixel_; }
    
    // Resolution Halving
    void enableResolutionHalving(const ResolutionHalvingConfig& config);
    void disableResolutionHalving();
    bool isResolutionHalvingEnabled() const { return resolutionHalving_.enabled; }
    const ResolutionHalvingConfig& resolutionHalvingConfig() const { return resolutionHalving_; }
    
    // Convert from standard to high-precision using super-sampling
    void convertToHighPrecision(const uint8_t* sourcePixels, int sourceWidth, int sourceHeight);
    
    // Upscale from halved resolution with dithering
    void upscaleWithDither(DitherMode mode);
    
    // 2D Drawing
    void clear(const Color8& color);
    void clear(const ColorF& color);
    void drawPixel(int x, int y, const Color8& color);
    void drawPixel(int x, int y, const ColorF& color);
    void drawLine(int x0, int y0, int x1, int y1, const Color8& color);
    void drawRect(int x, int y, int width, int height, const Color8& color);
    void drawRectFilled(int x, int y, int width, int height, const Color8& color);
    void drawCircle(int centerX, int centerY, int radius, const Color8& color);
    void drawCircleFilled(int centerX, int centerY, int radius, const Color8& color);
    
    // 3D Drawing (Basic)
    void setProjectionMatrix(const Mat4& proj) { projectionMatrix_ = proj; }
    void setViewMatrix(const Mat4& view) { viewMatrix_ = view; }
    void setModelMatrix(const Mat4& model) { modelMatrix_ = model; }
    void drawTriangle(const Vec2& v0, const Vec2& v1, const Vec2& v2, const Color8& color);
    void drawTriangleFilled(const Vec2& v0, const Vec2& v1, const Vec2& v2,
                            const Color8& c0, const Color8& c1, const Color8& c2);
    
    // Dithering
    void applyDither(DitherMode mode);
    void applyDitherRegion(DitherMode mode, int x, int y, int width, int height);
    void setCustomDitherMatrix(const std::vector<float>& matrix, int size);
    
    // Color Grading
    void applyBrightness(float brightness);
    void applyContrast(float contrast);
    void applySaturation(float saturation);
    void applyHueRotation(float degrees);
    void applyGrayscale();
    void applySepia(float intensity = 1.0f);
    bool loadLUT(const std::string& lutFilePath);
    void applyLUT();
    
    // Pixel Access
    Color8 getPixel(int x, int y) const;
    Color10 getPixel10bit(int x, int y) const;
    void setPixel10bit(int x, int y, const Color10& color);
    
    // Blend multiple pixels into one high-precision pixel
    static Color10 blendPixelsTo10bit(const std::vector<Color8>& pixels);
    
    // Utility
    static Color8 color10ToColor8(const Color10& c10);
    static Color10 color8ToColor10(const Color8& c8);
    
    // File I/O
    bool savePPM(const std::string& filename) const;
    bool savePPM10bit(const std::string& filename) const;
    
    // Version
    static const char* version() { return "1.0.0"; }

private:
    int width_;
    int height_;
    PixelFormat format_;
    std::vector<uint8_t> pixels_;
    size_t bytesPerPixel_;
    
    ResolutionHalvingConfig resolutionHalving_;
    std::vector<uint8_t> originalPixels_;
    
    std::vector<uint8_t> lutR_, lutG_, lutB_;
    bool lutLoaded_;
    
    std::vector<float> customDitherMatrix_;
    int customDitherSize_;
    
    Mat4 projectionMatrix_;
    Mat4 viewMatrix_;
    Mat4 modelMatrix_;
    
    // Internal helpers
    size_t getBytesPerPixel(PixelFormat format) const;
    Color8 getPixelColor8(int x, int y) const;
    void setPixelColor8(int x, int y, const Color8& color);
};

// ============================================================================
// Inline Implementations
// ============================================================================

inline Color8 Context::color10ToColor8(const Color10& c10) {
    return Color8(
        static_cast<uint8_t>((c10.r * 255) / 1023),
        static_cast<uint8_t>((c10.g * 255) / 1023),
        static_cast<uint8_t>((c10.b * 255) / 1023),
        255
    );
}

inline Color10 Context::color8ToColor10(const Color8& c8) {
    return Color10(
        static_cast<uint16_t>((c8.r * 1023) / 255),
        static_cast<uint16_t>((c8.g * 1023) / 255),
        static_cast<uint16_t>((c8.b * 1023) / 255)
    );
}

} // namespace ditherate

#endif // DITHERATE_HPP
