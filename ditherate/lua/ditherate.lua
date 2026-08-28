-- Ditherate Graphics Library - Lua Implementation
-- A 2D/3D graphics library with advanced dithering, color-grading,
-- and resolution-halving for enhanced color precision.

local math = require("math")

-- ============================================================================
-- Enums
-- ============================================================================

PixelFormat = {
    R8G8B8 = 0,
    R8G8B8A8 = 1,
    R10G10B10 = 2,
    R16G16B16 = 3,
    R32F_G32F_B32F = 4
}

DitherMode = {
    NONE = 0,
    FLOYD_STEINBERG = 1,
    ORDERED_BAYER_2x2 = 2,
    ORDERED_BAYER_4x4 = 3,
    ORDERED_BAYER_8x8 = 4,
    RANDOM = 5,
    BLUE_NOISE = 6,
    ATKINSON = 7
}

ColorGradeMode = {
    NONE = 0,
    BRIGHTNESS = 1,
    CONTRAST = 2,
    SATURATION = 3,
    HUE_ROTATION = 4,
    LUT = 5,
    SEPIA = 6,
    GRAYSCALE = 7
}

-- ============================================================================
-- Bayer Dither Matrices
-- ============================================================================

local BAYER_2x2 = {
    {0.0, 2.0},
    {3.0, 1.0}
}

local BAYER_4x4 = {
    {0.0,  8.0,  2.0, 10.0},
    {12.0, 4.0, 14.0, 6.0},
    {3.0,  11.0, 1.0, 9.0},
    {15.0, 7.0, 13.0, 5.0}
}

local BAYER_8x8 = {
    {0.0, 32.0, 8.0, 40.0, 2.0, 34.0, 10.0, 42.0},
    {48.0, 16.0, 56.0, 24.0, 50.0, 18.0, 58.0, 26.0},
    {12.0, 44.0, 4.0, 36.0, 14.0, 46.0, 6.0, 38.0},
    {60.0, 28.0, 52.0, 20.0, 62.0, 30.0, 54.0, 22.0},
    {3.0, 35.0, 11.0, 43.0, 1.0, 33.0, 9.0, 41.0},
    {51.0, 19.0, 59.0, 27.0, 49.0, 17.0, 57.0, 25.0},
    {15.0, 47.0, 7.0, 39.0, 13.0, 45.0, 5.0, 37.0},
    {63.0, 31.0, 55.0, 23.0, 61.0, 29.0, 53.0, 21.0}
}

-- ============================================================================
-- Color Types
-- ============================================================================

Color8 = {}
Color8.__index = Color8

function Color8.new(r, g, b, a)
    return setmetatable({
        r = r or 0,
        g = g or 0,
        b = b or 0,
        a = a or 255
    }, Color8)
end

function Color8.fromHex(hex)
    return Color8.new(
        bit32.band(bit32.rshift(hex, 16), 0xFF),
        bit32.band(bit32.rshift(hex, 8), 0xFF),
        bit32.band(hex, 0xFF),
        bit32.band(bit32.rshift(hex, 24), 0xFF)
    )
end

Color10 = {}
Color10.__index = Color10

function Color10.new(r, g, b)
    return setmetatable({
        r = r or 0,
        g = g or 0,
        b = b or 0
    }, Color10)
end

function Color10.pack(self)
    return bit32.bor(
        bit32.band(self.r, 0x3FF),
        bit32.lshift(bit32.band(self.g, 0x3FF), 10),
        bit32.lshift(bit32.band(self.b, 0x3FF), 20)
    )
end

function Color10.unpack(value)
    return Color10.new(
        bit32.band(value, 0x3FF),
        bit32.band(bit32.rshift(value, 10), 0x3FF),
        bit32.band(bit32.rshift(value, 20), 0x3FF)
    )
end

ColorF = {}
ColorF.__index = ColorF

function ColorF.new(r, g, b, a)
    return setmetatable({
        r = r or 0.0,
        g = g or 0.0,
        b = b or 0.0,
        a = a or 1.0
    }, ColorF)
end

function ColorF.toColor8(self)
    return Color8.new(
        math.max(0, math.min(1, self.r)) * 255,
        math.max(0, math.min(1, self.g)) * 255,
        math.max(0, math.min(1, self.b)) * 255,
        math.max(0, math.min(1, self.a)) * 255
    )
end

function ColorF.fromColor8(c8)
    return ColorF.new(c8.r / 255.0, c8.g / 255.0, c8.b / 255.0, c8.a / 255.0)
end

-- ============================================================================
-- Resolution Halving Config
-- ============================================================================

ResolutionHalvingConfig = {}
ResolutionHalvingConfig.__index = ResolutionHalvingConfig

function ResolutionHalvingConfig.new()
    return setmetatable({
        enabled = false,
        original_width = 0,
        original_height = 0,
        halved_width = 0,
        halved_height = 0,
        target_format = PixelFormat.R10G10B10,
        auto_upscale = true,
        upscale_dither_mode = DitherMode.FLOYD_STEINBERG
    }, ResolutionHalvingConfig)
end

-- ============================================================================
-- Main Context Class
-- ============================================================================

Context = {}
Context.__index = Context

function Context.new(width, height, format)
    format = format or PixelFormat.R8G8B8
    
    local bytesPerPixel = Context.getBytesPerPixel(format)
    local self = setmetatable({
        width = width,
        height = height,
        format = format,
        bytesPerPixel = bytesPerPixel,
        pixels = {},
        resolutionHalving = ResolutionHalvingConfig.new(),
        lutLoaded = false
    }, Context)
    
    -- Initialize pixel array
    for i = 1, width * height * bytesPerPixel do
        self.pixels[i] = 0
    end
    
    -- Setup resolution halving config
    self.resolutionHalving.original_width = width
    self.resolutionHalving.original_height = height
    self.resolutionHalving.halved_width = math.floor(width / 2)
    self.resolutionHalving.halved_height = math.floor(height / 2)
    
    return self
end

function Context.getBytesPerPixel(format)
    local mapping = {
        [PixelFormat.R8G8B8] = 3,
        [PixelFormat.R8G8B8A8] = 4,
        [PixelFormat.R10G10B10] = 4,
        [PixelFormat.R16G16B16] = 6,
        [PixelFormat.R32F_G32F_B32F] = 12
    }
    return mapping[format] or 3
end

function Context.getPixelIndex(self, x, y)
    if x >= 0 and x < self.width and y >= 0 and y < self.height then
        return (y * self.width + x) * self.bytesPerPixel + 1
    end
    return -1
end

function Context.getPixel(self, x, y)
    local idx = self:getpixelIndex(x, y)
    if idx < 0 then return Color8.new(0, 0, 0, 0) end
    
    return Color8.new(
        self.pixels[idx],
        self.pixels[idx + 1],
        self.pixels[idx + 2],
        self.bytesPerPixel >= 4 and self.pixels[idx + 3] or 255
    )
end

function Context.setPixel(self, x, y, color)
    local idx = self:getPixelIndex(x, y)
    if idx < 0 then return end
    
    self.pixels[idx] = color.r
    self.pixels[idx + 1] = color.g
    self.pixels[idx + 2] = color.b
    if self.bytesPerPixel >= 4 then
        self.pixels[idx + 3] = color.a
    end
end

-- Resolution Halving
function Context.enableResolutionHalving(self, config)
    self.resolutionHalving = config
    self.resolutionHalving.enabled = true
end

function Context.disableResolutionHalving(self)
    self.resolutionHalving.enabled = false
end

function Context.isResolutionHalvingEnabled(self)
    return self.resolutionHalving.enabled
end

function Context.blendPixelsTo10bit(pixels)
    if #pixels == 0 then return Color10.new(0, 0, 0) end
    
    local rSum, gSum, bSum = 0, 0, 0
    for _, p in ipairs(pixels) do
        rSum = rSum + p.r
        gSum = gSum + p.g
        bSum = bSum + p.b
    end
    
    local rAvg = math.floor(rSum / #pixels)
    local gAvg = math.floor(gSum / #pixels)
    local bAvg = math.floor(bSum / #pixels)
    
    return Color10.new(
        math.floor((rAvg * 1023) / 255),
        math.floor((gAvg * 1023) / 255),
        math.floor((bAvg * 1023) / 255)
    )
end

-- Drawing Operations
function Context.clear(self, color)
    if color.a then color = color:toColor8() end
    
    for i = 1, #self.pixels, self.bytesPerPixel do
        self.pixels[i] = color.r
        self.pixels[i + 1] = color.g
        self.pixels[i + 2] = color.b
        if self.bytesPerPixel >= 4 then
            self.pixels[i + 3] = color.a
        end
    end
end

function Context.drawPixel(self, x, y, color)
    if color.a == nil then color = color:toColor8() end
    self:setPixel(x, y, color)
end

function Context.drawLine(self, x0, y0, x1, y1, color)
    local dx = math.abs(x1 - x0)
    local dy = math.abs(y1 - y0)
    local sx = x0 < x1 and 1 or -1
    local sy = y0 < y1 and 1 or -1
    local err = dx > dy and dx or -dy
    
    while true do
        self:drawPixel(x0, y0, color)
        if x0 == x1 and y0 == y1 then break end
        local e2 = 2 * err
        if e2 > -dy then err = err - dy; x0 = x0 + sx end
        if e2 < dx then err = err + dx; y0 = y0 + sy end
    end
end

function Context.drawRect(self, x, y, width, height, color)
    self:drawLine(x, y, x + width, y, color)
    self:drawLine(x, y + height, x + width, y + height, color)
    self:drawLine(x, y, x, y + height, color)
    self:drawLine(x + width, y, x + width, y + height, color)
end

function Context.drawRectFilled(self, x, y, width, height, color)
    for iy = y, y + height - 1 do
        for ix = x, x + width - 1 do
            self:drawPixel(ix, iy, color)
        end
    end
end

function Context.drawCircle(self, centerX, centerY, radius, color)
    if radius <= 0 then return end
    
    local x, y, err = radius, 0, 0
    
    while x >= y do
        self:drawPixel(centerX + x, centerY + y, color)
        self:drawPixel(centerX + y, centerY + x, color)
        self:drawPixel(centerX - y, centerY + x, color)
        self:drawPixel(centerX - x, centerY + y, color)
        self:drawPixel(centerX - x, centerY - y, color)
        self:drawPixel(centerX - y, centerY - x, color)
        self:drawPixel(centerX + y, centerY - x, color)
        self:drawPixel(centerX + x, centerY - y, color)
        
        y = y + 1
        err = err + 1 + 2 * y
        if 2 * (err - x) + 1 > 0 then
            x = x - 1
            err = err + 1 - 2 * x
        end
    end
end

function Context.drawCircleFilled(self, centerX, centerY, radius, color)
    if radius <= 0 then return end
    
    for y = -radius, radius do
        for x = -radius, radius do
            if x * x + y * y <= radius * radius then
                self:drawPixel(centerX + x, centerY + y, color)
            end
        end
    end
end

-- Dithering
function Context.applyDither(self, mode)
    self:applyDitherRegion(mode, 0, 0, self.width, self.height)
end

function Context.applyDitherRegion(self, mode, x, y, width, height)
    local endX = math.min(x + width, self.width)
    local endY = math.min(y + height, self.height)
    
    for iy = y, endY - 1 do
        for ix = x, endX - 1 do
            local pixel = self:getPixel(ix, iy)
            local r, g, b = pixel.r, pixel.g, pixel.b
            local ditherValue = 0.0
            
            if mode == DitherMode.ORDERED_BAYER_2x2 then
                local mx, my = ix % 2, iy % 2
                ditherValue = (BAYER_2x2[my + 1][mx + 1] / 4.0) - 0.5
            elseif mode == DitherMode.ORDERED_BAYER_4x4 then
                local mx, my = ix % 4, iy % 4
                ditherValue = (BAYER_4x4[my + 1][mx + 1] / 16.0) - 0.5
            elseif mode == DitherMode.ORDERED_BAYER_8x8 then
                local mx, my = ix % 8, iy % 8
                ditherValue = (BAYER_8x8[my + 1][mx + 1] / 64.0) - 0.5
            elseif mode == DitherMode.RANDOM then
                ditherValue = math.random() - 0.5
            else
                goto continue
            end
            
            r = math.max(0, math.min(255, r + ditherValue * 32.0))
            g = math.max(0, math.min(255, g + ditherValue * 32.0))
            b = math.max(0, math.min(255, b + ditherValue * 32.0))
            
            self:setPixel(ix, iy, Color8.new(math.floor(r), math.floor(g), math.floor(b)))
            
            ::continue::
        end
    end
end

-- Color Grading
function Context.applyBrightness(self, brightness)
    for i = 1, #self.pixels, self.bytesPerPixel do
        self.pixels[i] = math.max(0, math.min(255, self.pixels[i] * brightness))
        self.pixels[i + 1] = math.max(0, math.min(255, self.pixels[i + 1] * brightness))
        self.pixels[i + 2] = math.max(0, math.min(255, self.pixels[i + 2] * brightness))
    end
end

function Context.applyGrayscale(self)
    for i = 1, #self.pixels, self.bytesPerPixel do
        local r, g, b = self.pixels[i], self.pixels[i + 1], self.pixels[i + 2]
        local lum = 0.299 * r + 0.587 * g + 0.114 * b
        self.pixels[i] = lum
        self.pixels[i + 1] = lum
        self.pixels[i + 2] = lum
    end
end

function Context.applySepia(self, intensity)
    intensity = intensity or 1.0
    for i = 1, #self.pixels, self.bytesPerPixel do
        local r, g, b = self.pixels[i], self.pixels[i + 1], self.pixels[i + 2]
        self.pixels[i] = math.max(0, math.min(255, (r * 0.393 + g * 0.769 + b * 0.189) * intensity))
        self.pixels[i + 1] = math.max(0, math.min(255, (r * 0.349 + g * 0.686 + b * 0.168) * intensity))
        self.pixels[i + 2] = math.max(0, math.min(255, (r * 0.272 + g * 0.534 + b * 0.131) * intensity))
    end
end

-- File I/O
function Context.savePPM(self, filename)
    local file = io.open(filename, "wb")
    if not file then return false end
    
    file:write(string.format("P6\n%d %d\n255\n", self.width, self.height))
    
    for i = 1, #self.pixels, self.bytesPerPixel do
        file:write(string.char(self.pixels[i], self.pixels[i + 1], self.pixels[i + 2]))
    end
    
    file:close()
    return true
end

function Context.version()
    return "1.0.0"
end

-- Utility functions
function color8ToColor10(c8)
    return Color10.new(
        math.floor((c8.r * 1023) / 255),
        math.floor((c8.g * 1023) / 255),
        math.floor((c8.b * 1023) / 255)
    )
end

function color10ToColor8(c10)
    return Color8.new(
        math.floor((c10.r * 255) / 1023),
        math.floor((c10.g * 255) / 1023),
        math.floor((c10.b * 255) / 1023),
        255
    )
end

return {
    PixelFormat = PixelFormat,
    DitherMode = DitherMode,
    ColorGradeMode = ColorGradeMode,
    Color8 = Color8,
    Color10 = Color10,
    ColorF = ColorF,
    ResolutionHalvingConfig = ResolutionHalvingConfig,
    Context = Context,
    color8ToColor10 = color8ToColor10,
    color10ToColor8 = color10ToColor8,
    version = Context.version
}
