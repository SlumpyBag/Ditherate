# Ditherate Graphics Library

A cross-platform 2D/3D graphics library with advanced dithering, color-grading, and resolution-halving for enhanced color precision.

## Features

- **2D/3D Graphics Rendering**: Basic primitives, meshes, and shaders
- **Advanced Dithering**: Floyd-Steinberg, Ordered, Random, and more
- **Color Grading**: Brightness, contrast, saturation, hue rotation, LUT support
- **Resolution Halving Mode**: Trade spatial resolution for enhanced color precision (e.g., R8G8B8 → R10G10B10)

## Supported Languages

- C
- C++
- C#
- Lua
- Python
- Rust

## The Resolution Halving Concept

When you halve your resolution (e.g., from 2560x1600 to 1280x800), each "super pixel" combines 4 original pixels. This allows us to store more color information per effective pixel:

- **Standard R8G8B8**: 8 bits per channel = 256 levels per channel = 16.7M colors
- **Halved R10G10B10**: 10 bits per channel = 1024 levels per channel = 1.07B colors

This is achieved by:
1. Rendering at half resolution
2. Using the extra bits to store averaged/subpixel color information
3. Upscaling with dithering to maintain visual quality

## Directory Structure

```
ditherate/
├── c/          # C implementation
├── cpp/        # C++ implementation
├── csharp/     # C# implementation
├── lua/        # Lua bindings
├── python/     # Python bindings
└── rust/       # Rust implementation
```

## Quick Start

See the `examples/` folder in each language directory for usage examples.

## License

MIT License
