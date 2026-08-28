using System;
using System.Collections.Generic;
using System.IO;

namespace Ditherate
{
    /// <summary>
    /// Pixel format enumeration
    /// </summary>
    public enum PixelFormat
    {
        R8G8B8 = 0,
        R8G8B8A8 = 1,
        R10G10B10 = 2,
        R16G16B16 = 3,
        R32F_G32F_B32F = 4
    }

    /// <summary>
    /// Dithering mode enumeration
    /// </summary>
    public enum DitherMode
    {
        None = 0,
        FloydSteinberg = 1,
        OrderedBayer2x2 = 2,
        OrderedBayer4x4 = 3,
        OrderedBayer8x8 = 4,
        Random = 5,
        BlueNoise = 6,
        Atkinson = 7
    }

    /// <summary>
    /// Color grading mode enumeration
    /// </summary>
    public enum ColorGradeMode
    {
        None = 0,
        Brightness = 1,
        Contrast = 2,
        Saturation = 3,
        HueRotation = 4,
        LUT = 5,
        Sepia = 6,
        Grayscale = 7
    }

    /// <summary>
    /// 8-bit color structure
    /// </summary>
    public struct Color8
    {
        public byte R, G, B, A;

        public Color8(byte r, byte g, byte b, byte a = 255)
        {
            R = r; G = g; B = b; A = a;
        }

        public static Color8 FromHex(uint hex)
        {
            return new Color8(
                (byte)((hex >> 16) & 0xFF),
                (byte)((hex >> 8) & 0xFF),
                (byte)(hex & 0xFF),
                (byte)((hex >> 24) & 0xFF)
            );
        }
    }

    /// <summary>
    /// 10-bit color structure for high-precision rendering
    /// </summary>
    public struct Color10
    {
        public ushort R, G, B;

        public Color10(ushort r, ushort g, ushort b)
        {
            R = r; G = g; B = b;
        }

        /// <summary>
        /// Pack into 32-bit value: R(10) G(10) B(10)
        /// </summary>
        public uint Pack()
        {
            return (uint)((R & 0x3FF) | ((G & 0x3FF) << 10) | ((B & 0x3FF) << 20));
        }

        public static Color10 Unpack(uint value)
        {
            return new Color10(
                (ushort)(value & 0x3FF),
                (ushort)((value >> 10) & 0x3FF),
                (ushort)((value >> 20) & 0x3FF)
            );
        }
    }

    /// <summary>
    /// Floating-point color structure
    /// </summary>
    public struct ColorF
    {
        public float R, G, B, A;

        public ColorF(float r, float g, float b, float a = 1.0f)
        {
            R = r; G = g; B = b; A = a;
        }

        public Color8 ToColor8()
        {
            return new Color8(
                (byte)Math.Max(0, Math.Min(255, R * 255.0f)),
                (byte)Math.Max(0, Math.Min(255, G * 255.0f)),
                (byte)Math.Max(0, Math.Min(255, B * 255.0f)),
                (byte)Math.Max(0, Math.Min(255, A * 255.0f))
            );
        }

        public static ColorF FromColor8(Color8 c8)
        {
            return new ColorF(c8.R / 255.0f, c8.G / 255.0f, c8.B / 255.0f, c8.A / 255.0f);
        }
    }

    /// <summary>
    /// 2D Vector
    /// </summary>
    public struct Vec2
    {
        public float X, Y;
        public Vec2(float x, float y) { X = x; Y = y; }
    }

    /// <summary>
    /// Resolution halving configuration for enhanced color precision
    /// </summary>
    public class ResolutionHalvingConfig
    {
        public bool Enabled { get; set; } = false;
        public int OriginalWidth { get; set; } = 0;
        public int OriginalHeight { get; set; } = 0;
        public int HalvedWidth { get; set; } = 0;
        public int HalvedHeight { get; set; } = 0;
        public PixelFormat TargetFormat { get; set; } = PixelFormat.R10G10B10;
        public bool AutoUpscale { get; set; } = true;
        public DitherMode UpscaleDitherMode { get; set; } = DitherMode.FloydSteinberg;
    }

    /// <summary>
    /// Main Ditherate context for 2D/3D graphics operations
    /// </summary>
    public class Context : IDisposable
    {
        private byte[] _pixels;
        private readonly int _width;
        private readonly int _height;
        private readonly PixelFormat _format;
        private readonly int _bytesPerPixel;
        private readonly Random _random = new Random();

        // Bayer dither matrices
        private static readonly float[,] BAYER_2x2 = { { 0.0f, 2.0f }, { 3.0f, 1.0f } };
        private static readonly float[,] BAYER_4x4 = {
            { 0.0f, 8.0f, 2.0f, 10.0f }, { 12.0f, 4.0f, 14.0f, 6.0f },
            { 3.0f, 11.0f, 1.0f, 9.0f }, { 15.0f, 7.0f, 13.0f, 5.0f }
        };
        private static readonly float[,] BAYER_8x8 = {
            { 0.0f, 32.0f, 8.0f, 40.0f, 2.0f, 34.0f, 10.0f, 42.0f },
            { 48.0f, 16.0f, 56.0f, 24.0f, 50.0f, 18.0f, 58.0f, 26.0f },
            { 12.0f, 44.0f, 4.0f, 36.0f, 14.0f, 46.0f, 6.0f, 38.0f },
            { 60.0f, 28.0f, 52.0f, 20.0f, 62.0f, 30.0f, 54.0f, 22.0f },
            { 3.0f, 35.0f, 11.0f, 43.0f, 1.0f, 33.0f, 9.0f, 41.0f },
            { 51.0f, 19.0f, 59.0f, 27.0f, 49.0f, 17.0f, 57.0f, 25.0f },
            { 15.0f, 47.0f, 7.0f, 39.0f, 13.0f, 45.0f, 5.0f, 37.0f },
            { 63.0f, 31.0f, 55.0f, 23.0f, 61.0f, 29.0f, 53.0f, 21.0f }
        };

        public Context(int width, int height, PixelFormat format = PixelFormat.R8G8B8)
        {
            _width = width;
            _height = height;
            _format = format;
            _bytesPerPixel = GetBytesPerPixel(format);
            _pixels = new byte[width * height * _bytesPerPixel];

            ResolutionHalving = new ResolutionHalvingConfig
            {
                OriginalWidth = width,
                OriginalHeight = height,
                HalvedWidth = width / 2,
                HalvedHeight = height / 2
            };
        }

        public int Width => _width;
        public int Height => _height;
        public PixelFormat Format => _format;
        public byte[] Pixels => _pixels;
        public ResolutionHalvingConfig ResolutionHalving { get; private set; }

        private int GetBytesPerPixel(PixelFormat format)
        {
            return format switch
            {
                PixelFormat.R8G8B8 => 3,
                PixelFormat.R8G8B8A8 => 4,
                PixelFormat.R10G10B10 => 4,
                PixelFormat.R16G16B16 => 6,
                PixelFormat.R32F_G32F_B32F => 12,
                _ => 3
            };
        }

        private int GetPixelIndex(int x, int y)
        {
            if (x >= 0 && x < _width && y >= 0 && y < _height)
                return (y * _width + x) * _bytesPerPixel;
            return -1;
        }

        public Color8 GetPixel(int x, int y)
        {
            int idx = GetPixelIndex(x, y);
            if (idx < 0) return new Color8();
            return new Color8(_pixels[idx], _pixels[idx + 1], _pixels[idx + 2],
                _bytesPerPixel >= 4 ? _pixels[idx + 3] : (byte)255);
        }

        public void SetPixel(int x, int y, Color8 color)
        {
            int idx = GetPixelIndex(x, y);
            if (idx < 0) return;
            _pixels[idx] = color.R;
            _pixels[idx + 1] = color.G;
            _pixels[idx + 2] = color.B;
            if (_bytesPerPixel >= 4) _pixels[idx + 3] = color.A;
        }

        /// <summary>
        /// Enable resolution halving for enhanced color precision
        /// </summary>
        public void EnableResolutionHalving(ResolutionHalvingConfig config)
        {
            ResolutionHalving = config;
            ResolutionHalving.Enabled = true;
        }

        public void DisableResolutionHalving() => ResolutionHalving.Enabled = false;
        public bool IsResolutionHalvingEnabled() => ResolutionHalving.Enabled;

        /// <summary>
        /// Blend multiple 8-bit pixels into one 10-bit pixel
        /// </summary>
        public static Color10 BlendPixelsTo10bit(List<Color8> pixels)
        {
            if (pixels.Count == 0) return new Color10();

            uint rSum = 0, gSum = 0, bSum = 0;
            foreach (var p in pixels) { rSum += p.R; gSum += p.G; bSum += p.B; }

            uint rAvg = rSum / (uint)pixels.Count;
            uint gAvg = gSum / (uint)pixels.Count;
            uint bAvg = bSum / (uint)pixels.Count;

            return new Color10(
                (ushort)((rAvg * 1023) / 255),
                (ushort)((gAvg * 1023) / 255),
                (ushort)((bAvg * 1023) / 255)
            );
        }

        public void Clear(Color8 color)
        {
            for (int i = 0; i < _pixels.Length; i += _bytesPerPixel)
            {
                _pixels[i] = color.R;
                _pixels[i + 1] = color.G;
                _pixels[i + 2] = color.B;
                if (_bytesPerPixel >= 4) _pixels[i + 3] = color.A;
            }
        }

        public void Clear(ColorF color) => Clear(color.ToColor8());

        public void DrawPixel(int x, int y, Color8 color) => SetPixel(x, y, color);
        public void DrawPixel(int x, int y, ColorF color) => DrawPixel(x, y, color.ToColor8());

        public void DrawLine(int x0, int y0, int x1, int y1, Color8 color)
        {
            int dx = Math.Abs(x1 - x0), dy = Math.Abs(y1 - y0);
            int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
            int err = dx > dy ? dx : -dy;

            while (true)
            {
                DrawPixel(x0, y0, color);
                if (x0 == x1 && y0 == y1) break;
                int e2 = 2 * err;
                if (e2 > -dy) { err -= dy; x0 += sx; }
                if (e2 < dx) { err += dx; y0 += sy; }
            }
        }

        public void DrawRect(int x, int y, int width, int height, Color8 color)
        {
            DrawLine(x, y, x + width, y, color);
            DrawLine(x, y + height, x + width, y + height, color);
            DrawLine(x, y, x, y + height, color);
            DrawLine(x + width, y, x + width, y + height, color);
        }

        public void DrawRectFilled(int x, int y, int width, int height, Color8 color)
        {
            for (int iy = y; iy < y + height; iy++)
                for (int ix = x; ix < x + width; ix++)
                    DrawPixel(ix, iy, color);
        }

        public void DrawCircle(int centerX, int centerY, int radius, Color8 color)
        {
            if (radius <= 0) return;
            int x = radius, y = 0, err = 0;

            while (x >= y)
            {
                DrawPixel(centerX + x, centerY + y, color);
                DrawPixel(centerX + y, centerY + x, color);
                DrawPixel(centerX - y, centerY + x, color);
                DrawPixel(centerX - x, centerY + y, color);
                DrawPixel(centerX - x, centerY - y, color);
                DrawPixel(centerX - y, centerY - x, color);
                DrawPixel(centerX + y, centerY - x, color);
                DrawPixel(centerX + x, centerY - y, color);

                y++;
                err += 1 + 2 * y;
                if (2 * (err - x) + 1 > 0) { x--; err += 1 - 2 * x; }
            }
        }

        public void DrawCircleFilled(int centerX, int centerY, int radius, Color8 color)
        {
            if (radius <= 0) return;
            for (int y = -radius; y <= radius; y++)
                for (int x = -radius; x <= radius; x++)
                    if (x * x + y * y <= radius * radius)
                        DrawPixel(centerX + x, centerY + y, color);
        }

        public void ApplyDither(DitherMode mode) => ApplyDitherRegion(mode, 0, 0, _width, _height);

        public void ApplyDitherRegion(DitherMode mode, int x, int y, int width, int height)
        {
            int endX = Math.Min(x + width, _width), endY = Math.Min(y + height, _height);

            for (int iy = y; iy < endY; iy++)
            {
                for (int ix = x; ix < endX; ix++)
                {
                    Color8 pixel = GetPixel(ix, iy);
                    float r = pixel.R, g = pixel.G, b = pixel.B;
                    float ditherValue = 0.0f;

                    switch (mode)
                    {
                        case DitherMode.OrderedBayer2x2:
                            ditherValue = (BAYER_2x2[iy % 2, ix % 2] / 4.0f) - 0.5f;
                            break;
                        case DitherMode.OrderedBayer4x4:
                            ditherValue = (BAYER_4x4[iy % 4, ix % 4] / 16.0f) - 0.5f;
                            break;
                        case DitherMode.OrderedBayer8x8:
                            ditherValue = (BAYER_8x8[iy % 8, ix % 8] / 64.0f) - 0.5f;
                            break;
                        case DitherMode.Random:
                            ditherValue = (float)_random.NextDouble() - 0.5f;
                            break;
                        default:
                            continue;
                    }

                    r = Math.Max(0, Math.Min(255, r + ditherValue * 32.0f));
                    g = Math.Max(0, Math.Min(255, g + ditherValue * 32.0f));
                    b = Math.Max(0, Math.Min(255, b + ditherValue * 32.0f));

                    SetPixel(ix, iy, new Color8((byte)r, (byte)g, (byte)b));
                }
            }
        }

        public void ApplyBrightness(float brightness)
        {
            for (int i = 0; i < _pixels.Length; i += _bytesPerPixel)
            {
                _pixels[i] = (byte)Math.Max(0, Math.Min(255, _pixels[i] * brightness));
                _pixels[i + 1] = (byte)Math.Max(0, Math.Min(255, _pixels[i + 1] * brightness));
                _pixels[i + 2] = (byte)Math.Max(0, Math.Min(255, _pixels[i + 2] * brightness));
            }
        }

        public void ApplyContrast(float contrast)
        {
            float factor = (259.0f * (contrast + 255.0f)) / (255.0f * (259.0f - contrast));
            for (int i = 0; i < _pixels.Length; i += _bytesPerPixel)
            {
                _pixels[i] = (byte)Math.Max(0, Math.Min(255, factor * (_pixels[i] - 128) + 128));
                _pixels[i + 1] = (byte)Math.Max(0, Math.Min(255, factor * (_pixels[i + 1] - 128) + 128));
                _pixels[i + 2] = (byte)Math.Max(0, Math.Min(255, factor * (_pixels[i + 2] - 128) + 128));
            }
        }

        public void ApplySaturation(float saturation)
        {
            for (int i = 0; i < _pixels.Length; i += _bytesPerPixel)
            {
                float r = _pixels[i], g = _pixels[i + 1], b = _pixels[i + 2];
                float lum = 0.299f * r + 0.587f * g + 0.114f * b;

                _pixels[i] = (byte)Math.Max(0, Math.Min(255, lum + (r - lum) * saturation));
                _pixels[i + 1] = (byte)Math.Max(0, Math.Min(255, lum + (g - lum) * saturation));
                _pixels[i + 2] = (byte)Math.Max(0, Math.Min(255, lum + (b - lum) * saturation));
            }
        }

        public void ApplyGrayscale() => ApplySaturation(0.0f);

        public void ApplySepia(float intensity = 1.0f)
        {
            for (int i = 0; i < _pixels.Length; i += _bytesPerPixel)
            {
                float r = _pixels[i], g = _pixels[i + 1], b = _pixels[i + 2];
                _pixels[i] = (byte)Math.Max(0, Math.Min(255, (r * 0.393f + g * 0.769f + b * 0.189f) * intensity));
                _pixels[i + 1] = (byte)Math.Max(0, Math.Min(255, (r * 0.349f + g * 0.686f + b * 0.168f) * intensity));
                _pixels[i + 2] = (byte)Math.Max(0, Math.Min(255, (r * 0.272f + g * 0.534f + b * 0.131f) * intensity));
            }
        }

        public bool SavePPM(string filename)
        {
            try
            {
                using var fs = new FileStream(filename, FileMode.Create);
                using var writer = new BinaryWriter(fs);
                writer.Write(System.Text.Encoding.ASCII.GetBytes($"P6\n{_width} {_height}\n255\n"));

                for (int i = 0; i < _pixels.Length; i += _bytesPerPixel)
                {
                    writer.Write(_pixels[i]);
                    writer.Write(_pixels[i + 1]);
                    writer.Write(_pixels[i + 2]);
                }
                return true;
            }
            catch { return false; }
        }

        public static string Version() => "1.0.0";

        public void Dispose() { /* Managed resources only */ }
    }
}
