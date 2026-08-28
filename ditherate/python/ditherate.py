"""
Ditherate Graphics Library - Python Implementation
A 2D/3D graphics library with advanced dithering, color-grading, 
and resolution-halving for enhanced color precision.
"""

import math
import struct
from enum import Enum
from dataclasses import dataclass
from typing import List, Tuple, Optional


class PixelFormat(Enum):
    R8G8B8 = 0
    R8G8B8A8 = 1
    R10G10B10 = 2
    R16G16B16 = 3
    R32F_G32F_B32F = 4


class DitherMode(Enum):
    NONE = 0
    FLOYD_STEINBERG = 1
    ORDERED_BAYER_2x2 = 2
    ORDERED_BAYER_4x4 = 3
    ORDERED_BAYER_8x8 = 4
    RANDOM = 5
    BLUE_NOISE = 6
    ATKINSON = 7


class ColorGradeMode(Enum):
    NONE = 0
    BRIGHTNESS = 1
    CONTRAST = 2
    SATURATION = 3
    HUE_ROTATION = 4
    LUT = 5
    SEPIA = 6
    GRAYSCALE = 7


@dataclass
class Color8:
    r: int
    g: int
    b: int
    a: int = 255
    
    @classmethod
    def from_hex(cls, hex_value: int):
        return cls(
            r=(hex_value >> 16) & 0xFF,
            g=(hex_value >> 8) & 0xFF,
            b=hex_value & 0xFF,
            a=(hex_value >> 24) & 0xFF
        )


@dataclass
class Color10:
    r: int
    g: int
    b: int
    
    def pack(self) -> int:
        """Pack into 32-bit value: R(10) G(10) B(10)"""
        return (self.r & 0x3FF) | ((self.g & 0x3FF) << 10) | ((self.b & 0x3FF) << 20)
    
    @classmethod
    def unpack(cls, value: int):
        return cls(
            r=value & 0x3FF,
            g=(value >> 10) & 0x3FF,
            b=(value >> 20) & 0x3FF
        )


@dataclass
class ColorF:
    r: float
    g: float
    b: float
    a: float = 1.0
    
    def to_color8(self) -> Color8:
        return Color8(
            r=int(max(0.0, min(1.0, self.r)) * 255),
            g=int(max(0.0, min(1.0, self.g)) * 255),
            b=int(max(0.0, min(1.0, self.b)) * 255),
            a=int(max(0.0, min(1.0, self.a)) * 255)
        )
    
    @classmethod
    def from_color8(cls, c8: Color8):
        return cls(
            r=c8.r / 255.0,
            g=c8.g / 255.0,
            b=c8.b / 255.0,
            a=c8.a / 255.0
        )


@dataclass
class Vec2:
    x: float
    y: float


@dataclass
class Vec3:
    x: float
    y: float
    z: float


@dataclass
class ResolutionHalvingConfig:
    enabled: bool = False
    original_width: int = 0
    original_height: int = 0
    halved_width: int = 0
    halved_height: int = 0
    target_format: PixelFormat = PixelFormat.R10G10B10
    auto_upscale: bool = True
    upscale_dither_mode: DitherMode = DitherMode.FLOYD_STEINBERG


# Bayer dither matrices
BAYER_2x2 = [
    [0.0, 2.0],
    [3.0, 1.0]
]

BAYER_4x4 = [
    [0.0,  8.0,  2.0, 10.0],
    [12.0, 4.0, 14.0, 6.0],
    [3.0,  11.0, 1.0, 9.0],
    [15.0, 7.0, 13.0, 5.0]
]

BAYER_8x8 = [
    [0.0, 32.0, 8.0, 40.0, 2.0, 34.0, 10.0, 42.0],
    [48.0, 16.0, 56.0, 24.0, 50.0, 18.0, 58.0, 26.0],
    [12.0, 44.0, 4.0, 36.0, 14.0, 46.0, 6.0, 38.0],
    [60.0, 28.0, 52.0, 20.0, 62.0, 30.0, 54.0, 22.0],
    [3.0, 35.0, 11.0, 43.0, 1.0, 33.0, 9.0, 41.0],
    [51.0, 19.0, 59.0, 27.0, 49.0, 17.0, 57.0, 25.0],
    [15.0, 47.0, 7.0, 39.0, 13.0, 45.0, 5.0, 37.0],
    [63.0, 31.0, 55.0, 23.0, 61.0, 29.0, 53.0, 21.0]
]


class Context:
    """Main Ditherate context for 2D/3D graphics operations."""
    
    def __init__(self, width: int, height: int, format: PixelFormat = PixelFormat.R8G8B8):
        self.width = width
        self.height = height
        self.format = format
        self.bytes_per_pixel = self._get_bytes_per_pixel(format)
        self.pixels = bytearray(width * height * self.bytes_per_pixel)
        
        # Resolution halving configuration
        self.resolution_halving = ResolutionHalvingConfig(
            original_width=width,
            original_height=height,
            halved_width=width // 2,
            halved_height=height // 2
        )
        
        # Color grading LUT
        self.lut_r: Optional[List[int]] = None
        self.lut_g: Optional[List[int]] = None
        self.lut_b: Optional[List[int]] = None
        self.lut_loaded = False
        
        # Custom dither matrix
        self.custom_dither_matrix: Optional[List[float]] = None
        self.custom_dither_size = 0
    
    def _get_bytes_per_pixel(self, format: PixelFormat) -> int:
        mapping = {
            PixelFormat.R8G8B8: 3,
            PixelFormat.R8G8B8A8: 4,
            PixelFormat.R10G10B10: 4,
            PixelFormat.R16G16B16: 6,
            PixelFormat.R32F_G32F_B32F: 12
        }
        return mapping.get(format, 3)
    
    def _get_pixel_index(self, x: int, y: int) -> int:
        if 0 <= x < self.width and 0 <= y < self.height:
            return (y * self.width + x) * self.bytes_per_pixel
        return -1
    
    def get_pixel(self, x: int, y: int) -> Color8:
        idx = self._get_pixel_index(x, y)
        if idx < 0:
            return Color8(0, 0, 0, 0)
        return Color8(
            r=self.pixels[idx],
            g=self.pixels[idx + 1],
            b=self.pixels[idx + 2],
            a=self.pixels[idx + 3] if self.bytes_per_pixel >= 4 else 255
        )
    
    def set_pixel(self, x: int, y: int, color: Color8):
        idx = self._get_pixel_index(x, y)
        if idx < 0:
            return
        self.pixels[idx] = color.r
        self.pixels[idx + 1] = color.g
        self.pixels[idx + 2] = color.b
        if self.bytes_per_pixel >= 4:
            self.pixels[idx + 3] = color.a
    
    # Resolution Halving
    def enable_resolution_halving(self, config: ResolutionHalvingConfig):
        self.resolution_halving = config
        self.resolution_halving.enabled = True
    
    def disable_resolution_halving(self):
        self.resolution_halving.enabled = False
    
    def is_resolution_halving_enabled(self) -> bool:
        return self.resolution_halving.enabled
    
    @staticmethod
    def blend_pixels_to_10bit(pixels: List[Color8]) -> Color10:
        """Blend multiple 8-bit pixels into one 10-bit pixel."""
        if not pixels:
            return Color10(0, 0, 0)
        
        r_sum = sum(p.r for p in pixels)
        g_sum = sum(p.g for p in pixels)
        b_sum = sum(p.b for p in pixels)
        
        r_avg = r_sum // len(pixels)
        g_avg = g_sum // len(pixels)
        b_avg = b_sum // len(pixels)
        
        return Color10(
            r=(r_avg * 1023) // 255,
            g=(g_avg * 1023) // 255,
            b=(b_avg * 1023) // 255
        )
    
    # Drawing Operations
    def clear(self, color):
        if isinstance(color, ColorF):
            color = color.to_color8()
        
        for i in range(0, len(self.pixels), self.bytes_per_pixel):
            self.pixels[i] = color.r
            self.pixels[i + 1] = color.g
            self.pixels[i + 2] = color.b
            if self.bytes_per_pixel >= 4:
                self.pixels[i + 3] = color.a
    
    def draw_pixel(self, x: int, y: int, color):
        if isinstance(color, ColorF):
            color = color.to_color8()
        self.set_pixel(x, y, color)
    
    def draw_line(self, x0: int, y0: int, x1: int, y1: int, color):
        dx = abs(x1 - x0)
        dy = abs(y1 - y0)
        sx = 1 if x0 < x1 else -1
        sy = 1 if y0 < y1 else -1
        err = dx if dx > dy else -dy
        
        while True:
            self.draw_pixel(x0, y0, color)
            if x0 == x1 and y0 == y1:
                break
            e2 = 2 * err
            if e2 > -dy:
                err -= dy
                x0 += sx
            if e2 < dx:
                err += dx
                y0 += sy
    
    def draw_rect(self, x: int, y: int, width: int, height: int, color):
        self.draw_line(x, y, x + width, y, color)
        self.draw_line(x, y + height, x + width, y + height, color)
        self.draw_line(x, y, x, y + height, color)
        self.draw_line(x + width, y, x + width, y + height, color)
    
    def draw_rect_filled(self, x: int, y: int, width: int, height: int, color):
        for iy in range(y, y + height):
            for ix in range(x, x + width):
                self.draw_pixel(ix, iy, color)
    
    def draw_circle(self, center_x: int, center_y: int, radius: int, color):
        if radius <= 0:
            return
        
        x = radius
        y = 0
        err = 0
        
        while x >= y:
            self.draw_pixel(center_x + x, center_y + y, color)
            self.draw_pixel(center_x + y, center_y + x, color)
            self.draw_pixel(center_x - y, center_y + x, color)
            self.draw_pixel(center_x - x, center_y + y, color)
            self.draw_pixel(center_x - x, center_y - y, color)
            self.draw_pixel(center_x - y, center_y - x, color)
            self.draw_pixel(center_x + y, center_y - x, color)
            self.draw_pixel(center_x + x, center_y - y, color)
            
            y += 1
            err += 1 + 2 * y
            if 2 * (err - x) + 1 > 0:
                x -= 1
                err += 1 - 2 * x
    
    def draw_circle_filled(self, center_x: int, center_y: int, radius: int, color):
        if radius <= 0:
            return
        
        for y in range(-radius, radius + 1):
            for x in range(-radius, radius + 1):
                if x * x + y * y <= radius * radius:
                    self.draw_pixel(center_x + x, center_y + y, color)
    
    # Dithering
    def apply_dither(self, mode: DitherMode):
        self.apply_dither_region(mode, 0, 0, self.width, self.height)
    
    def apply_dither_region(self, mode: DitherMode, x: int, y: int, width: int, height: int):
        end_x = min(x + width, self.width)
        end_y = min(y + height, self.height)
        
        import random
        
        for iy in range(y, end_y):
            for ix in range(x, end_x):
                pixel = self.get_pixel(ix, iy)
                
                r, g, b = float(pixel.r), float(pixel.g), float(pixel.b)
                dither_value = 0.0
                
                if mode == DitherMode.ORDERED_BAYER_2x2:
                    mx, my = ix % 2, iy % 2
                    dither_value = (BAYER_2x2[my][mx] / 4.0) - 0.5
                elif mode == DitherMode.ORDERED_BAYER_4x4:
                    mx, my = ix % 4, iy % 4
                    dither_value = (BAYER_4x4[my][mx] / 16.0) - 0.5
                elif mode == DitherMode.ORDERED_BAYER_8x8:
                    mx, my = ix % 8, iy % 8
                    dither_value = (BAYER_8x8[my][mx] / 64.0) - 0.5
                elif mode == DitherMode.RANDOM:
                    dither_value = random.random() - 0.5
                else:
                    continue
                
                r = max(0.0, min(255.0, r + dither_value * 32.0))
                g = max(0.0, min(255.0, g + dither_value * 32.0))
                b = max(0.0, min(255.0, b + dither_value * 32.0))
                
                self.set_pixel(ix, iy, Color8(int(r), int(g), int(b)))
    
    # Color Grading
    def apply_brightness(self, brightness: float):
        for i in range(0, len(self.pixels), self.bytes_per_pixel):
            self.pixels[i] = int(max(0, min(255, self.pixels[i] * brightness)))
            self.pixels[i + 1] = int(max(0, min(255, self.pixels[i + 1] * brightness)))
            self.pixels[i + 2] = int(max(0, min(255, self.pixels[i + 2] * brightness)))
    
    def apply_contrast(self, contrast: float):
        factor = (259.0 * (contrast + 255.0)) / (255.0 * (259.0 - contrast))
        
        for i in range(0, len(self.pixels), self.bytes_per_pixel):
            self.pixels[i] = int(max(0, min(255, factor * (self.pixels[i] - 128) + 128)))
            self.pixels[i + 1] = int(max(0, min(255, factor * (self.pixels[i + 1] - 128) + 128)))
            self.pixels[i + 2] = int(max(0, min(255, factor * (self.pixels[i + 2] - 128) + 128)))
    
    def apply_saturation(self, saturation: float):
        for i in range(0, len(self.pixels), self.bytes_per_pixel):
            r, g, b = self.pixels[i], self.pixels[i + 1], self.pixels[i + 2]
            lum = 0.299 * r + 0.587 * g + 0.114 * b
            
            self.pixels[i] = int(max(0, min(255, lum + (r - lum) * saturation)))
            self.pixels[i + 1] = int(max(0, min(255, lum + (g - lum) * saturation)))
            self.pixels[i + 2] = int(max(0, min(255, lum + (b - lum) * saturation)))
    
    def apply_grayscale(self):
        self.apply_saturation(0.0)
    
    def apply_sepia(self, intensity: float = 1.0):
        for i in range(0, len(self.pixels), self.bytes_per_pixel):
            r, g, b = self.pixels[i], self.pixels[i + 1], self.pixels[i + 2]
            
            self.pixels[i] = int(max(0, min(255, (r * 0.393 + g * 0.769 + b * 0.189) * intensity)))
            self.pixels[i + 1] = int(max(0, min(255, (r * 0.349 + g * 0.686 + b * 0.168) * intensity)))
            self.pixels[i + 2] = int(max(0, min(255, (r * 0.272 + g * 0.534 + b * 0.131) * intensity)))
    
    def apply_hue_rotation(self, degrees: float):
        cos_a = math.cos(degrees * math.pi / 180.0)
        sin_a = math.sin(degrees * math.pi / 180.0)
        
        for i in range(0, len(self.pixels), self.bytes_per_pixel):
            r, g, b = self.pixels[i] / 255.0, self.pixels[i + 1] / 255.0, self.pixels[i + 2] / 255.0
            
            y = 0.299 * r + 0.587 * g + 0.114 * b
            ii = 0.596 * r - 0.274 * g - 0.322 * b
            q = 0.211 * r - 0.523 * g + 0.312 * b
            
            i_new = ii * cos_a - q * sin_a
            q_new = ii * sin_a + q * cos_a
            
            r = y + 0.956 * i_new + 0.621 * q_new
            g = y - 0.272 * i_new - 0.647 * q_new
            b = y - 1.106 * i_new + 1.703 * q_new
            
            self.pixels[i] = int(max(0, min(255, r * 255.0)))
            self.pixels[i + 1] = int(max(0, min(255, g * 255.0)))
            self.pixels[i + 2] = int(max(0, min(255, b * 255.0)))
    
    # File I/O
    def save_ppm(self, filename: str) -> bool:
        try:
            with open(filename, 'wb') as f:
                f.write(f"P6\n{self.width} {self.height}\n255\n".encode())
                
                for i in range(0, len(self.pixels), self.bytes_per_pixel):
                    f.write(bytes([self.pixels[i], self.pixels[i + 1], self.pixels[i + 2]]))
            
            return True
        except Exception as e:
            print(f"Error saving PPM: {e}")
            return False
    
    @staticmethod
    def version() -> str:
        return "1.0.0"


# Convenience functions
def color8_to_color10(c8: Color8) -> Color10:
    return Color10(
        r=(c8.r * 1023) // 255,
        g=(c8.g * 1023) // 255,
        b=(c8.b * 1023) // 255
    )


def color10_to_color8(c10: Color10) -> Color8:
    return Color8(
        r=(c10.r * 255) // 1023,
        g=(c10.g * 255) // 1023,
        b=(c10.b * 255) // 1023,
        a=255
    )
