#include "ditherate.hpp"
#include <iostream>
#include <fstream>
#include <cstring>
#include <cstdlib>

namespace ditherate {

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
// Context Implementation
// ============================================================================

Context::Context(int width, int height, PixelFormat format)
    : width_(width), height_(height), format_(format), lutLoaded_(false), 
      customDitherSize_(0) {
    
    bytesPerPixel_ = getBytesPerPixel(format);
    pixels_.resize(width_ * height_ * bytesPerPixel_, 0);
    
    // Initialize resolution halving config
    resolutionHalving_.original_width = width;
    resolutionHalving_.original_height = height;
    resolutionHalving_.halved_width = width / 2;
    resolutionHalving_.halved_height = height / 2;
}

Context::~Context() {
    // Vectors clean up automatically
}

size_t Context::getBytesPerPixel(PixelFormat format) const {
    switch (format) {
        case PixelFormat::R8G8B8: return 3;
        case PixelFormat::R8G8B8A8: return 4;
        case PixelFormat::R10G10B10: return 4;
        case PixelFormat::R16G16B16: return 6;
        case PixelFormat::R32F_G32F_B32F: return 12;
        default: return 3;
    }
}

Color8 Context::getPixelColor8(int x, int y) const {
    if (x < 0 || x >= width_ || y < 0 || y >= height_) {
        return Color8();
    }
    
    size_t idx = (y * width_ + x) * bytesPerPixel_;
    return Color8(pixels_[idx], pixels_[idx + 1], pixels_[idx + 2],
                  bytesPerPixel_ >= 4 ? pixels_[idx + 3] : 255);
}

void Context::setPixelColor8(int x, int y, const Color8& color) {
    if (x < 0 || x >= width_ || y < 0 || y >= height_) {
        return;
    }
    
    size_t idx = (y * width_ + x) * bytesPerPixel_;
    pixels_[idx] = color.r;
    pixels_[idx + 1] = color.g;
    pixels_[idx + 2] = color.b;
    if (bytesPerPixel_ >= 4) {
        pixels_[idx + 3] = color.a;
    }
}

void Context::enableResolutionHalving(const ResolutionHalvingConfig& config) {
    resolutionHalving_ = config;
    resolutionHalving_.enabled = true;
    
    if (originalPixels_.empty()) {
        originalPixels_.resize(resolutionHalving_.original_width * 
                               resolutionHalving_.original_height * bytesPerPixel_);
    }
}

void Context::disableResolutionHalving() {
    resolutionHalving_.enabled = false;
}

Color10 Context::blendPixelsTo10bit(const std::vector<Color8>& pixels) {
    if (pixels.empty()) {
        return Color10();
    }
    
    uint32_t r_sum = 0, g_sum = 0, b_sum = 0;
    
    for (const auto& pixel : pixels) {
        r_sum += pixel.r;
        g_sum += pixel.g;
        b_sum += pixel.b;
    }
    
    uint32_t r_avg = r_sum / pixels.size();
    uint32_t g_avg = g_sum / pixels.size();
    uint32_t b_avg = b_sum / pixels.size();
    
    return Color10(
        static_cast<uint16_t>((r_avg * 1023) / 255),
        static_cast<uint16_t>((g_avg * 1023) / 255),
        static_cast<uint16_t>((b_avg * 1023) / 255)
    );
}

void Context::clear(const Color8& color) {
    for (size_t i = 0; i < pixels_.size(); i += bytesPerPixel_) {
        pixels_[i] = color.r;
        pixels_[i + 1] = color.g;
        pixels_[i + 2] = color.b;
        if (bytesPerPixel_ >= 4) {
            pixels_[i + 3] = color.a;
        }
    }
}

void Context::clear(const ColorF& color) {
    clear(color.toColor8());
}

void Context::drawPixel(int x, int y, const Color8& color) {
    setPixelColor8(x, y, color);
}

void Context::drawPixel(int x, int y, const ColorF& color) {
    drawPixel(x, y, color.toColor8());
}

void Context::drawLine(int x0, int y0, int x1, int y1, const Color8& color) {
    int dx = std::abs(x1 - x0);
    int dy = std::abs(y1 - y0);
    int sx = (x0 < x1) ? 1 : -1;
    int sy = (y0 < y1) ? 1 : -1;
    int err = (dx > dy) ? dx : -dy;
    
    while (true) {
        drawPixel(x0, y0, color);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 < dx) { err += dx; y0 += sy; }
    }
}

void Context::drawRect(int x, int y, int width, int height, const Color8& color) {
    drawLine(x, y, x + width, y, color);
    drawLine(x, y + height, x + width, y + height, color);
    drawLine(x, y, x, y + height, color);
    drawLine(x + width, y, x + width, y + height, color);
}

void Context::drawRectFilled(int x, int y, int width, int height, const Color8& color) {
    for (int iy = y; iy < y + height; iy++) {
        for (int ix = x; ix < x + width; ix++) {
            drawPixel(ix, iy, color);
        }
    }
}

void Context::drawCircle(int centerX, int centerY, int radius, const Color8& color) {
    if (radius <= 0) return;
    
    int x = radius;
    int y = 0;
    int err = 0;
    
    while (x >= y) {
        drawPixel(centerX + x, centerY + y, color);
        drawPixel(centerX + y, centerY + x, color);
        drawPixel(centerX - y, centerY + x, color);
        drawPixel(centerX - x, centerY + y, color);
        drawPixel(centerX - x, centerY - y, color);
        drawPixel(centerX - y, centerY - x, color);
        drawPixel(centerX + y, centerY - x, color);
        drawPixel(centerX + x, centerY - y, color);
        
        y++;
        err += 1 + 2 * y;
        if (2 * (err - x) + 1 > 0) {
            x--;
            err += 1 - 2 * x;
        }
    }
}

void Context::drawCircleFilled(int centerX, int centerY, int radius, const Color8& color) {
    if (radius <= 0) return;
    
    for (int y = -radius; y <= radius; y++) {
        for (int x = -radius; x <= radius; x++) {
            if (x * x + y * y <= radius * radius) {
                drawPixel(centerX + x, centerY + y, color);
            }
        }
    }
}

void Context::applyDither(DitherMode mode) {
    applyDitherRegion(mode, 0, 0, width_, height_);
}

void Context::applyDitherRegion(DitherMode mode, int x, int y, int width, int height) {
    int end_x = std::min(x + width, width_);
    int end_y = std::min(y + height, height_);
    
    for (int iy = y; iy < end_y; iy++) {
        for (int ix = x; ix < end_x; ix++) {
            Color8 pixel = getPixelColor8(ix, iy);
            
            float r = pixel.r;
            float g = pixel.g;
            float b = pixel.b;
            
            float dither_value = 0.0f;
            
            switch (mode) {
                case DitherMode::OrderedBayer2x2: {
                    int mx = ix % 2;
                    int my = iy % 2;
                    dither_value = (BAYER_2x2[my][mx] / 4.0f) - 0.5f;
                    break;
                }
                case DitherMode::OrderedBayer4x4: {
                    int mx = ix % 4;
                    int my = iy % 4;
                    dither_value = (BAYER_4x4[my][mx] / 16.0f) - 0.5f;
                    break;
                }
                case DitherMode::OrderedBayer8x8: {
                    int mx = ix % 8;
                    int my = iy % 8;
                    dither_value = (BAYER_8x8[my][mx] / 64.0f) - 0.5f;
                    break;
                }
                case DitherMode::Random: {
                    dither_value = (static_cast<float>(std::rand()) / RAND_MAX) - 0.5f;
                    break;
                }
                default:
                    continue;
            }
            
            r = std::max(0.0f, std::min(255.0f, r + dither_value * 32.0f));
            g = std::max(0.0f, std::min(255.0f, g + dither_value * 32.0f));
            b = std::max(0.0f, std::min(255.0f, b + dither_value * 32.0f));
            
            pixel.r = static_cast<uint8_t>(r);
            pixel.g = static_cast<uint8_t>(g);
            pixel.b = static_cast<uint8_t>(b);
            
            setPixelColor8(ix, iy, pixel);
        }
    }
}

void Context::applyBrightness(float brightness) {
    for (size_t i = 0; i < pixels_.size(); i += bytesPerPixel_) {
        pixels_[i] = static_cast<uint8_t>(
            std::max(0.0f, std::min(255.0f, pixels_[i] * brightness)));
        pixels_[i + 1] = static_cast<uint8_t>(
            std::max(0.0f, std::min(255.0f, pixels_[i + 1] * brightness)));
        pixels_[i + 2] = static_cast<uint8_t>(
            std::max(0.0f, std::min(255.0f, pixels_[i + 2] * brightness)));
    }
}

void Context::applyContrast(float contrast) {
    float factor = (259.0f * (contrast + 255.0f)) / (255.0f * (259.0f - contrast));
    
    for (size_t i = 0; i < pixels_.size(); i += bytesPerPixel_) {
        pixels_[i] = static_cast<uint8_t>(
            std::max(0.0f, std::min(255.0f, factor * (pixels_[i] - 128.0f) + 128.0f)));
        pixels_[i + 1] = static_cast<uint8_t>(
            std::max(0.0f, std::min(255.0f, factor * (pixels_[i + 1] - 128.0f) + 128.0f)));
        pixels_[i + 2] = static_cast<uint8_t>(
            std::max(0.0f, std::min(255.0f, factor * (pixels_[i + 2] - 128.0f) + 128.0f)));
    }
}

void Context::applySaturation(float saturation) {
    for (size_t i = 0; i < pixels_.size(); i += bytesPerPixel_) {
        float r = pixels_[i];
        float g = pixels_[i + 1];
        float b = pixels_[i + 2];
        
        float lum = 0.299f * r + 0.587f * g + 0.114f * b;
        
        pixels_[i] = static_cast<uint8_t>(
            std::max(0.0f, std::min(255.0f, lum + (r - lum) * saturation)));
        pixels_[i + 1] = static_cast<uint8_t>(
            std::max(0.0f, std::min(255.0f, lum + (g - lum) * saturation)));
        pixels_[i + 2] = static_cast<uint8_t>(
            std::max(0.0f, std::min(255.0f, lum + (b - lum) * saturation)));
    }
}

void Context::applyGrayscale() {
    applySaturation(0.0f);
}

void Context::applySepia(float intensity) {
    for (size_t i = 0; i < pixels_.size(); i += bytesPerPixel_) {
        float r = pixels_[i];
        float g = pixels_[i + 1];
        float b = pixels_[i + 2];
        
        pixels_[i] = static_cast<uint8_t>(
            std::max(0.0f, std::min(255.0f, (r * 0.393f + g * 0.769f + b * 0.189f) * intensity)));
        pixels_[i + 1] = static_cast<uint8_t>(
            std::max(0.0f, std::min(255.0f, (r * 0.349f + g * 0.686f + b * 0.168f) * intensity)));
        pixels_[i + 2] = static_cast<uint8_t>(
            std::max(0.0f, std::min(255.0f, (r * 0.272f + g * 0.534f + b * 0.131f) * intensity)));
    }
}

void Context::applyHueRotation(float degrees) {
    float cos_a = std::cos(degrees * 3.14159265f / 180.0f);
    float sin_a = std::sin(degrees * 3.14159265f / 180.0f);
    
    for (size_t i = 0; i < pixels_.size(); i += bytesPerPixel_) {
        float r = pixels_[i] / 255.0f;
        float g = pixels_[i + 1] / 255.0f;
        float b = pixels_[i + 2] / 255.0f;
        
        float y = 0.299f * r + 0.587f * g + 0.114f * b;
        float ii = 0.596f * r - 0.274f * g - 0.322f * b;
        float q = 0.211f * r - 0.523f * g + 0.312f * b;
        
        float i_new = ii * cos_a - q * sin_a;
        float q_new = ii * sin_a + q * cos_a;
        
        r = y + 0.956f * i_new + 0.621f * q_new;
        g = y - 0.272f * i_new - 0.647f * q_new;
        b = y - 1.106f * i_new + 1.703f * q_new;
        
        pixels_[i] = static_cast<uint8_t>(std::max(0.0f, std::min(255.0f, r * 255.0f)));
        pixels_[i + 1] = static_cast<uint8_t>(std::max(0.0f, std::min(255.0f, g * 255.0f)));
        pixels_[i + 2] = static_cast<uint8_t>(std::max(0.0f, std::min(255.0f, b * 255.0f)));
    }
}

bool Context::loadLUT(const std::string& lutFilePath) {
    // Placeholder - would load .cube or similar LUT file
    lutR_.resize(256);
    lutG_.resize(256);
    lutB_.resize(256);
    
    for (int i = 0; i < 256; i++) {
        lutR_[i] = i;
        lutG_[i] = i;
        lutB_[i] = i;
    }
    
    lutLoaded_ = true;
    return true;
}

void Context::applyLUT() {
    if (!lutLoaded_) return;
    
    for (size_t i = 0; i < pixels_.size(); i += bytesPerPixel_) {
        pixels_[i] = lutR_[pixels_[i]];
        pixels_[i + 1] = lutG_[pixels_[i + 1]];
        pixels_[i + 2] = lutB_[pixels_[i + 2]];
    }
}

Color8 Context::getPixel(int x, int y) const {
    return getPixelColor8(x, y);
}

Color10 Context::getPixel10bit(int x, int y) const {
    return color8ToColor10(getPixelColor8(x, y));
}

void Context::setPixel10bit(int x, int y, const Color10& color) {
    if (format_ == PixelFormat::R10G10B10) {
        uint32_t* data = reinterpret_cast<uint32_t*>(pixels_.data());
        size_t idx = y * width_ + x;
        data[idx] = color.pack();
    } else {
        setPixelColor8(x, y, color10ToColor8(color));
    }
}

bool Context::savePPM(const std::string& filename) const {
    std::ofstream file(filename, std::ios::binary);
    if (!file) return false;
    
    file << "P6\n" << width_ << " " << height_ << "\n255\n";
    
    for (size_t i = 0; i < pixels_.size(); i += bytesPerPixel_) {
        file.write(reinterpret_cast<const char*>(&pixels_[i]), 3);
    }
    
    return true;
}

bool Context::savePPM10bit(const std::string& filename) const {
    // Simplified - actual implementation would need proper 10-bit handling
    return savePPM(filename);
}

} // namespace ditherate
