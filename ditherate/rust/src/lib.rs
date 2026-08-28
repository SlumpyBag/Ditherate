// Ditherate Graphics Library - Rust Implementation
// A 2D/3D graphics library with advanced dithering, color-grading,
// and resolution-halving for enhanced color precision.

use std::f32::consts::PI;

/// Pixel format enumeration
#[derive(Debug, Clone, Copy, PartialEq)]
pub enum PixelFormat {
    R8G8B8 = 0,
    R8G8B8A8 = 1,
    R10G10B10 = 2,
    R16G16B16 = 3,
    R32F_G32F_B32F = 4,
}

/// Dithering mode enumeration
#[derive(Debug, Clone, Copy, PartialEq)]
pub enum DitherMode {
    None = 0,
    FloydSteinberg = 1,
    OrderedBayer2x2 = 2,
    OrderedBayer4x4 = 3,
    OrderedBayer8x8 = 4,
    Random = 5,
    BlueNoise = 6,
    Atkinson = 7,
}

/// Color grading mode enumeration
#[derive(Debug, Clone, Copy, PartialEq)]
pub enum ColorGradeMode {
    None = 0,
    Brightness = 1,
    Contrast = 2,
    Saturation = 3,
    HueRotation = 4,
    LUT = 5,
    Sepia = 6,
    Grayscale = 7,
}

/// 8-bit color structure
#[derive(Debug, Clone, Copy)]
pub struct Color8 {
    pub r: u8,
    pub g: u8,
    pub b: u8,
    pub a: u8,
}

impl Color8 {
    pub fn new(r: u8, g: u8, b: u8, a: u8) -> Self {
        Self { r, g, b, a }
    }

    pub fn from_hex(hex: u32) -> Self {
        Self {
            r: ((hex >> 16) & 0xFF) as u8,
            g: ((hex >> 8) & 0xFF) as u8,
            b: (hex & 0xFF) as u8,
            a: ((hex >> 24) & 0xFF) as u8,
        }
    }
}

/// 10-bit color structure for high-precision rendering
#[derive(Debug, Clone, Copy)]
pub struct Color10 {
    pub r: u16,
    pub g: u16,
    pub b: u16,
}

impl Color10 {
    pub fn new(r: u16, g: u16, b: u16) -> Self {
        Self { r, g, b }
    }

    /// Pack into 32-bit value: R(10) G(10) B(10)
    pub fn pack(&self) -> u32 {
        (self.r as u32 & 0x3FF) | ((self.g as u32 & 0x3FF) << 10) | ((self.b as u32 & 0x3FF) << 20)
    }

    pub fn unpack(value: u32) -> Self {
        Self {
            r: (value & 0x3FF) as u16,
            g: ((value >> 10) & 0x3FF) as u16,
            b: ((value >> 20) & 0x3FF) as u16,
        }
    }
}

/// Floating-point color structure
#[derive(Debug, Clone, Copy)]
pub struct ColorF {
    pub r: f32,
    pub g: f32,
    pub b: f32,
    pub a: f32,
}

impl ColorF {
    pub fn new(r: f32, g: f32, b: f32, a: f32) -> Self {
        Self { r, g, b, a }
    }

    pub fn to_color8(&self) -> Color8 {
        Color8::new(
            (self.r.clamp(0.0, 1.0) * 255.0) as u8,
            (self.g.clamp(0.0, 1.0) * 255.0) as u8,
            (self.b.clamp(0.0, 1.0) * 255.0) as u8,
            (self.a.clamp(0.0, 1.0) * 255.0) as u8,
        )
    }

    pub fn from_color8(c8: &Color8) -> Self {
        Self {
            r: c8.r as f32 / 255.0,
            g: c8.g as f32 / 255.0,
            b: c8.b as f32 / 255.0,
            a: c8.a as f32 / 255.0,
        }
    }
}

/// 2D Vector
#[derive(Debug, Clone, Copy)]
pub struct Vec2 {
    pub x: f32,
    pub y: f32,
}

impl Vec2 {
    pub fn new(x: f32, y: f32) -> Self {
        Self { x, y }
    }
}

/// Resolution halving configuration for enhanced color precision
#[derive(Debug, Clone)]
pub struct ResolutionHalvingConfig {
    pub enabled: bool,
    pub original_width: i32,
    pub original_height: i32,
    pub halved_width: i32,
    pub halved_height: i32,
    pub target_format: PixelFormat,
    pub auto_upscale: bool,
    pub upscale_dither_mode: DitherMode,
}

impl Default for ResolutionHalvingConfig {
    fn default() -> Self {
        Self {
            enabled: false,
            original_width: 0,
            original_height: 0,
            halved_width: 0,
            halved_height: 0,
            target_format: PixelFormat::R10G10B10,
            auto_upscale: true,
            upscale_dither_mode: DitherMode::FloydSteinberg,
        }
    }
}

/// Bayer dither matrices
const BAYER_2X2: [[f32; 2]; 2] = [[0.0, 2.0], [3.0, 1.0]];

const BAYER_4X4: [[f32; 4]; 4] = [
    [0.0, 8.0, 2.0, 10.0],
    [12.0, 4.0, 14.0, 6.0],
    [3.0, 11.0, 1.0, 9.0],
    [15.0, 7.0, 13.0, 5.0],
];

const BAYER_8X8: [[f32; 8]; 8] = [
    [0.0, 32.0, 8.0, 40.0, 2.0, 34.0, 10.0, 42.0],
    [48.0, 16.0, 56.0, 24.0, 50.0, 18.0, 58.0, 26.0],
    [12.0, 44.0, 4.0, 36.0, 14.0, 46.0, 6.0, 38.0],
    [60.0, 28.0, 52.0, 20.0, 62.0, 30.0, 54.0, 22.0],
    [3.0, 35.0, 11.0, 43.0, 1.0, 33.0, 9.0, 41.0],
    [51.0, 19.0, 59.0, 27.0, 49.0, 17.0, 57.0, 25.0],
    [15.0, 47.0, 7.0, 39.0, 13.0, 45.0, 5.0, 37.0],
    [63.0, 31.0, 55.0, 23.0, 61.0, 29.0, 53.0, 21.0],
];

/// Main Ditherate context for 2D/3D graphics operations
pub struct Context {
    width: i32,
    height: i32,
    format: PixelFormat,
    bytes_per_pixel: usize,
    pixels: Vec<u8>,
    resolution_halving: ResolutionHalvingConfig,
}

impl Context {
    pub fn new(width: i32, height: i32, format: PixelFormat) -> Self {
        let bytes_per_pixel = Self::get_bytes_per_pixel(format);
        let mut ctx = Self {
            width,
            height,
            format,
            bytes_per_pixel,
            pixels: vec![0; (width * height) as usize * bytes_per_pixel],
            resolution_halving: ResolutionHalvingConfig::default(),
        };

        ctx.resolution_halving.original_width = width;
        ctx.resolution_halving.original_height = height;
        ctx.resolution_halving.halved_width = width / 2;
        ctx.resolution_halving.halved_height = height / 2;

        ctx
    }

    fn get_bytes_per_pixel(format: PixelFormat) -> usize {
        match format {
            PixelFormat::R8G8B8 => 3,
            PixelFormat::R8G8B8A8 => 4,
            PixelFormat::R10G10B10 => 4,
            PixelFormat::R16G16B16 => 6,
            PixelFormat::R32F_G32F_B32F => 12,
        }
    }

    fn get_pixel_index(&self, x: i32, y: i32) -> Option<usize> {
        if x >= 0 && x < self.width && y >= 0 && y < self.height {
            Some(((y * self.width + x) as usize) * self.bytes_per_pixel)
        } else {
            None
        }
    }

    pub fn width(&self) -> i32 {
        self.width
    }

    pub fn height(&self) -> i32 {
        self.height
    }

    pub fn pixels(&self) -> &[u8] {
        &self.pixels
    }

    pub fn resolution_halving(&self) -> &ResolutionHalvingConfig {
        &self.resolution_halving
    }

    pub fn get_pixel(&self, x: i32, y: i32) -> Color8 {
        if let Some(idx) = self.get_pixel_index(x, y) {
            Color8::new(
                self.pixels[idx],
                self.pixels[idx + 1],
                self.pixels[idx + 2],
                if self.bytes_per_pixel >= 4 {
                    self.pixels[idx + 3]
                } else {
                    255
                },
            )
        } else {
            Color8::new(0, 0, 0, 0)
        }
    }

    pub fn set_pixel(&mut self, x: i32, y: i32, color: Color8) {
        if let Some(idx) = self.get_pixel_index(x, y) {
            self.pixels[idx] = color.r;
            self.pixels[idx + 1] = color.g;
            self.pixels[idx + 2] = color.b;
            if self.bytes_per_pixel >= 4 {
                self.pixels[idx + 3] = color.a;
            }
        }
    }

    /// Enable resolution halving for enhanced color precision
    pub fn enable_resolution_halving(&mut self, config: ResolutionHalvingConfig) {
        self.resolution_halving = config;
        self.resolution_halving.enabled = true;
    }

    pub fn disable_resolution_halving(&mut self) {
        self.resolution_halving.enabled = false;
    }

    pub fn is_resolution_halving_enabled(&self) -> bool {
        self.resolution_halving.enabled
    }

    /// Blend multiple 8-bit pixels into one 10-bit pixel
    pub fn blend_pixels_to_10bit(pixels: &[Color8]) -> Color10 {
        if pixels.is_empty() {
            return Color10::new(0, 0, 0);
        }

        let (r_sum, g_sum, b_sum): (u32, u32, u32) =
            pixels.iter().fold((0, 0, 0), |(rs, gs, bs), p| {
                (rs + p.r as u32, gs + p.g as u32, bs + p.b as u32)
            });

        let len = pixels.len() as u32;
        let r_avg = r_sum / len;
        let g_avg = g_sum / len;
        let b_avg = b_sum / len;

        Color10::new(
            ((r_avg * 1023) / 255) as u16,
            ((g_avg * 1023) / 255) as u16,
            ((b_avg * 1023) / 255) as u16,
        )
    }

    /// Clear the buffer with a color
    pub fn clear(&mut self, color: Color8) {
        for i in (0..self.pixels.len()).step_by(self.bytes_per_pixel) {
            self.pixels[i] = color.r;
            self.pixels[i + 1] = color.g;
            self.pixels[i + 2] = color.b;
            if self.bytes_per_pixel >= 4 {
                self.pixels[i + 3] = color.a;
            }
        }
    }

    pub fn clear_f(&mut self, color: ColorF) {
        self.clear(color.to_color8());
    }

    pub fn draw_pixel(&mut self, x: i32, y: i32, color: Color8) {
        self.set_pixel(x, y, color);
    }

    pub fn draw_line(&mut self, x0: i32, y0: i32, x1: i32, y1: i32, color: Color8) {
        let mut dx = (x1 - x0).abs();
        let mut dy = (y1 - y0).abs();
        let sx = if x0 < x1 { 1 } else { -1 };
        let sy = if y0 < y1 { 1 } else { -1 };
        let mut err = if dx > dy { dx } else { -dy };

        let (mut x, mut y) = (x0, y0);
        loop {
            self.draw_pixel(x, y, color);
            if x == x1 && y == y1 {
                break;
            }
            let e2 = 2 * err;
            if e2 > -dy {
                err -= dy;
                x += sx;
            }
            if e2 < dx {
                err += dx;
                y += sy;
            }
        }
    }

    pub fn draw_rect(&mut self, x: i32, y: i32, width: i32, height: i32, color: Color8) {
        self.draw_line(x, y, x + width, y, color);
        self.draw_line(x, y + height, x + width, y + height, color);
        self.draw_line(x, y, x, y + height, color);
        self.draw_line(x + width, y, x + width, y + height, color);
    }

    pub fn draw_rect_filled(&mut self, x: i32, y: i32, width: i32, height: i32, color: Color8) {
        for iy in y..y + height {
            for ix in x..x + width {
                self.draw_pixel(ix, iy, color);
            }
        }
    }

    pub fn draw_circle(&mut self, center_x: i32, center_y: i32, radius: i32, color: Color8) {
        if radius <= 0 {
            return;
        }

        let (mut x, mut y, mut err) = (radius, 0, 0);

        while x >= y {
            self.draw_pixel(center_x + x, center_y + y, color);
            self.draw_pixel(center_x + y, center_y + x, color);
            self.draw_pixel(center_x - y, center_y + x, color);
            self.draw_pixel(center_x - x, center_y + y, color);
            self.draw_pixel(center_x - x, center_y - y, color);
            self.draw_pixel(center_x - y, center_y - x, color);
            self.draw_pixel(center_x + y, center_y - x, color);
            self.draw_pixel(center_x + x, center_y - y, color);

            y += 1;
            err += 1 + 2 * y;
            if 2 * (err - x) + 1 > 0 {
                x -= 1;
                err += 1 - 2 * x;
            }
        }
    }

    pub fn draw_circle_filled(&mut self, center_x: i32, center_y: i32, radius: i32, color: Color8) {
        if radius <= 0 {
            return;
        }

        for y in -radius..=radius {
            for x in -radius..=radius {
                if x * x + y * y <= radius * radius {
                    self.draw_pixel(center_x + x, center_y + y, color);
                }
            }
        }
    }

    /// Apply dithering
    pub fn apply_dither(&mut self, mode: DitherMode) {
        self.apply_dither_region(mode, 0, 0, self.width, self.height);
    }

    pub fn apply_dither_region(
        &mut self,
        mode: DitherMode,
        x: i32,
        y: i32,
        width: i32,
        height: i32,
    ) {
        let end_x = (x + width).min(self.width);
        let end_y = (y + height).min(self.height);

        for iy in y..end_y {
            for ix in x..end_x {
                let pixel = self.get_pixel(ix, iy);
                let (mut r, mut g, mut b) = (pixel.r as f32, pixel.g as f32, pixel.b as f32);
                let mut dither_value = 0.0f32;

                match mode {
                    DitherMode::OrderedBayer2x2 => {
                        let mx = (ix % 2) as usize;
                        let my = (iy % 2) as usize;
                        dither_value = (BAYER_2X2[my][mx] / 4.0) - 0.5;
                    }
                    DitherMode::OrderedBayer4x4 => {
                        let mx = (ix % 4) as usize;
                        let my = (iy % 4) as usize;
                        dither_value = (BAYER_4X4[my][mx] / 16.0) - 0.5;
                    }
                    DitherMode::OrderedBayer8x8 => {
                        let mx = (ix % 8) as usize;
                        let my = (iy % 8) as usize;
                        dither_value = (BAYER_8X8[my][mx] / 64.0) - 0.5;
                    }
                    DitherMode::Random => {
                        dither_value = rand::random::<f32>() - 0.5;
                    }
                    _ => continue,
                }

                r = (r + dither_value * 32.0).clamp(0.0, 255.0);
                g = (g + dither_value * 32.0).clamp(0.0, 255.0);
                b = (b + dither_value * 32.0).clamp(0.0, 255.0);

                self.set_pixel(ix, iy, Color8::new(r as u8, g as u8, b as u8));
            }
        }
    }

    /// Color grading operations
    pub fn apply_brightness(&mut self, brightness: f32) {
        for i in (0..self.pixels.len()).step_by(self.bytes_per_pixel) {
            self.pixels[i] = (self.pixels[i] as f32 * brightness).clamp(0.0, 255.0) as u8;
            self.pixels[i + 1] = (self.pixels[i + 1] as f32 * brightness).clamp(0.0, 255.0) as u8;
            self.pixels[i + 2] = (self.pixels[i + 2] as f32 * brightness).clamp(0.0, 255.0) as u8;
        }
    }

    pub fn apply_grayscale(&mut self) {
        for i in (0..self.pixels.len()).step_by(self.bytes_per_pixel) {
            let (r, g, b) = (self.pixels[i] as f32, self.pixels[i + 1] as f32, self.pixels[i + 2] as f32);
            let lum = 0.299 * r + 0.587 * g + 0.114 * b;
            let lum_u8 = lum as u8;
            self.pixels[i] = lum_u8;
            self.pixels[i + 1] = lum_u8;
            self.pixels[i + 2] = lum_u8;
        }
    }

    pub fn apply_sepia(&mut self, intensity: f32) {
        for i in (0..self.pixels.len()).step_by(self.bytes_per_pixel) {
            let (r, g, b) = (self.pixels[i] as f32, self.pixels[i + 1] as f32, self.pixels[i + 2] as f32);
            self.pixels[i] = ((r * 0.393 + g * 0.769 + b * 0.189) * intensity).clamp(0.0, 255.0) as u8;
            self.pixels[i + 1] = ((r * 0.349 + g * 0.686 + b * 0.168) * intensity).clamp(0.0, 255.0) as u8;
            self.pixels[i + 2] = ((r * 0.272 + g * 0.534 + b * 0.131) * intensity).clamp(0.0, 255.0) as u8;
        }
    }

    /// Save as PPM file
    pub fn save_ppm(&self, filename: &str) -> std::io::Result<()> {
        use std::fs::File;
        use std::io::Write;

        let mut file = File::create(filename)?;
        writeln!(file, "P6")?;
        writeln!(file, "{} {}", self.width, self.height)?;
        writeln!(file, "255")?;

        for i in (0..self.pixels.len()).step_by(self.bytes_per_pixel) {
            file.write_all(&[self.pixels[i], self.pixels[i + 1], self.pixels[i + 2]])?;
        }

        Ok(())
    }

    pub fn version() -> &'static str {
        "1.0.0"
    }
}

/// Utility functions
pub fn color8_to_color10(c8: &Color8) -> Color10 {
    Color10::new(
        ((c8.r as u32 * 1023) / 255) as u16,
        ((c8.g as u32 * 1023) / 255) as u16,
        ((c8.b as u32 * 1023) / 255) as u16,
    )
}

pub fn color10_to_color8(c10: &Color10) -> Color8 {
    Color8::new(
        ((c10.r as u32 * 255) / 1023) as u8,
        ((c10.g as u32 * 255) / 1023) as u8,
        ((c10.b as u32 * 255) / 1023) as u8,
        255,
    )
}
