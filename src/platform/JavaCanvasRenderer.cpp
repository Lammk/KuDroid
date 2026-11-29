#include "kudroid/platform/JavaCanvasRenderer.h"
#include "kudroid/platform/PixelColorFilter.h"
#include "kudroid/platform/GraphicsShim.h"
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <cstdio>
#include <cmath>
#include <vector>

#if defined(__APPLE__)
#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#include <CoreFoundation/CoreFoundation.h>
#endif

extern void* g_metalLayer;
extern int g_metalLayerWidth;
extern int g_metalLayerHeight;

#if defined(__APPLE__)
extern "C" __attribute__((weak)) void kudroid_blit_canvas_to_layer(void* layer, const void* bits, int width, int height);
extern "C" void* objc_autoreleasePoolPush(void);
extern "C" void objc_autoreleasePoolPop(void*);

struct ScopedCanvasAutoreleasePool {
    void* pool = objc_autoreleasePoolPush();
    ScopedCanvasAutoreleasePool() = default;
    ~ScopedCanvasAutoreleasePool() { objc_autoreleasePoolPop(pool); }
    ScopedCanvasAutoreleasePool(const ScopedCanvasAutoreleasePool&) = delete;
    ScopedCanvasAutoreleasePool& operator=(const ScopedCanvasAutoreleasePool&) = delete;
};
#endif

namespace kudroid {

JavaCanvasRenderer& JavaCanvasRenderer::getInstance() {
    static JavaCanvasRenderer instance;
    return instance;
}

bool JavaCanvasRenderer::hasBoundMetalSurface() const {
    return g_metalLayer != nullptr && g_metalLayerWidth > 0 && g_metalLayerHeight > 0;
}

JavaCanvasRenderer::JavaCanvasRenderer() {
    init(g_metalLayerWidth > 0 ? g_metalLayerWidth : 1080,
         g_metalLayerHeight > 0 ? g_metalLayerHeight : 1920);
}

JavaCanvasRenderer::JavaCanvasRenderer(int width, int height) {
    init(width, height);
}

JavaCanvasRenderer::~JavaCanvasRenderer() {
#if defined(__APPLE__)
    if (context_) {
        CGContextRelease(context_);
        context_ = nullptr;
    }
    if (colorSpace_) {
        CGColorSpaceRelease(colorSpace_);
        colorSpace_ = nullptr;
    }
#endif
    if (framebuffer_) {
        free(framebuffer_);
        framebuffer_ = nullptr;
    }
}

// Convert ARGB Android to RGBA for iOS CoreGraphics & Metal
static inline uint32_t argb_to_rgba(uint32_t argb) {
    uint32_t a = (argb >> 24) & 0xFF;
    uint32_t r = (argb >> 16) & 0xFF;
    uint32_t g = (argb >> 8) & 0xFF;
    uint32_t b = (argb) & 0xFF;
    return (a << 24) | (b << 16) | (g << 8) | r;
}

#if defined(__APPLE__)
static uint32_t argb_to_premult_rgba(uint32_t argb) {
    const uint32_t alpha = argb >> 24;
    const uint32_t r = (((argb >> 16) & 255) * alpha + 127) / 255;
    const uint32_t g = (((argb >> 8) & 255) * alpha + 127) / 255;
    const uint32_t b = ((argb & 255) * alpha + 127) / 255;
    return alpha << 24 | b << 16 | g << 8 | r;
}

static inline void setup_paint_context(CGContextRef ctx, uint32_t argb, int style, float strokeWidth) {
    const float a = ((argb >> 24) & 0xFF) / 255.0f;
    const float r = ((argb >> 16) & 0xFF) / 255.0f;
    const float g = ((argb >> 8) & 0xFF) / 255.0f;
    const float b = (argb & 0xFF) / 255.0f;
    CGContextSetRGBFillColor(ctx, r, g, b, a);
    CGContextSetRGBStrokeColor(ctx, r, g, b, a);
    CGContextSetLineWidth(ctx, strokeWidth > 0 ? strokeWidth : 1.0f);
}

static inline void apply_draw_style(CGContextRef ctx, int style) {
    if (style == 1) {
        CGContextStrokePath(ctx);
    } else if (style == 2) {
        CGContextDrawPath(ctx, kCGPathFillStroke);
    } else {
        CGContextFillPath(ctx);
    }
}

static inline CGImageRef create_cgimage_from_pixels(const uint32_t* pixels, int width, int height) {
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGDataProviderRef provider = CGDataProviderCreateWithData(nullptr, pixels, width * height * 4, nullptr);
    CGImageRef image = CGImageCreate(
        width, height, 8, 32, width * 4, cs,
        kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big,
        provider, nullptr, false, kCGRenderingIntentDefault
    );
    CGDataProviderRelease(provider);
    CGColorSpaceRelease(cs);
    return image;
}

struct CachedFontEntry {
    int sizeQuarterPx = 0;
    int style = 0;
    CTFontRef font = nullptr;
};

// Retains and returns a cached CTFontRef so text layout and draw calls avoid
// repeated font descriptor creation.
static CTFontRef get_cached_ctfont(float textSize, int style) {
    const float fontSize = textSize > 0.0f ? textSize : 16.0f;
    const int sizeKey = std::max(1, static_cast<int>(std::lround(fontSize * 4.0f)));
    const int styleKey = style & 0x3;
    static std::mutex s_fontMutex;
    static CachedFontEntry s_cache[64];
    static size_t s_count = 0;
    static size_t s_evict = 0;

    std::lock_guard<std::mutex> lock(s_fontMutex);
    for (size_t i = 0; i < s_count; ++i) {
        if (s_cache[i].sizeQuarterPx == sizeKey && s_cache[i].style == styleKey && s_cache[i].font) {
            return static_cast<CTFontRef>(CFRetain(s_cache[i].font));
        }
    }

    const CGFloat cgSize = static_cast<CGFloat>(sizeKey) * 0.25;
    const CTFontUIFontType uiType = (styleKey & 1) != 0
        ? kCTFontUIFontEmphasizedSystem
        : kCTFontUIFontSystem;
    CTFontRef base = CTFontCreateUIFontForLanguage(uiType, cgSize, nullptr);
    if (!base) {
        base = CTFontCreateWithName(CFSTR("HelveticaNeue"), cgSize, nullptr);
    }
    if (base && (styleKey & 2) != 0) {
        CTFontRef italic = CTFontCreateCopyWithSymbolicTraits(
            base, cgSize, nullptr, kCTFontTraitItalic, kCTFontTraitItalic);
        if (italic) {
            CFRelease(base);
            base = italic;
        }
    }
    if (!base) return nullptr;

    size_t slot = 0;
    if (s_count < 64) {
        slot = s_count++;
    } else {
        slot = s_evict++ & 63;
        if (s_cache[slot].font) CFRelease(s_cache[slot].font);
    }
    s_cache[slot] = {sizeKey, styleKey, static_cast<CTFontRef>(CFRetain(base))};
    return base;
}
#endif

void JavaCanvasRenderer::init(int width, int height) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (width <= 0) width = 1080;
    if (height <= 0) height = 1920;
    size_t needed = static_cast<size_t>(width) * static_cast<size_t>(height) * sizeof(uint32_t);
    if (!framebuffer_ || bufferSize_ < needed) {
        uint32_t* nb = static_cast<uint32_t*>(realloc(framebuffer_, needed));
        if (nb) {
            framebuffer_ = nb;
            bufferSize_ = needed;
        } else return;
    }
    width_ = width;
    height_ = height;
    saveCount_ = 0;
    layers_.clear();
    blendMode_ = 3;
    hasShader_ = false;

#if defined(__APPLE__)
    if (context_) {
        CGContextRelease(context_);
        context_ = nullptr;
    }
    if (!colorSpace_) {
        colorSpace_ = CGColorSpaceCreateDeviceRGB();
    }
    if (framebuffer_ && width_ > 0 && height_ > 0) {
        context_ = CGBitmapContextCreate(
            framebuffer_,
            width_,
            height_,
            8,
            width_ * 4,
            colorSpace_,
            kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big
        );
        if (context_) {
            CGContextTranslateCTM(context_, 0, height_);
            CGContextScaleCTM(context_, 1.0, -1.0);
            CGContextSetInterpolationQuality(context_, kCGInterpolationHigh);
            CGContextSetShouldAntialias(context_, true);
        }
    }
#endif

    if (framebuffer_) {
        drawColor(0xFF1E1E1E);
    }
}

int JavaCanvasRenderer::save() {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
#if defined(__APPLE__)
    if (context_) CGContextSaveGState(context_);
#endif
    return ++saveCount_;
}

#if defined(__APPLE__)
static CGBlendMode cg_blend_mode(int mode) {
    switch (mode) {
        case 0: return kCGBlendModeClear;
        case 1: return kCGBlendModeCopy;
        case 4: return kCGBlendModeDestinationOver;
        case 5: return kCGBlendModeSourceIn;
        case 6: return kCGBlendModeDestinationIn;
        case 7: return kCGBlendModeSourceOut;
        case 8: return kCGBlendModeDestinationOut;
        case 9: return kCGBlendModeSourceAtop;
        case 10: return kCGBlendModeDestinationAtop;
        case 11: return kCGBlendModeXOR;
        case 12: return kCGBlendModeDarken;
        case 13: return kCGBlendModeLighten;
        case 14: return kCGBlendModeMultiply;
        case 15: return kCGBlendModeScreen;
        case 16: return kCGBlendModePlusLighter;
        case 17: return kCGBlendModeOverlay;
        default: return kCGBlendModeNormal;
    }
}
#endif

// Closes one save level, compositing its transparency layer when it opened one.
void JavaCanvasRenderer::popSave() {
    if (saveCount_ <= 0) return;
#if defined(__APPLE__)
    if (context_) {
        if (!layers_.empty() && layers_.back().level == saveCount_) {
            CGContextEndTransparencyLayer(context_);
            CGContextRestoreGState(context_);
        }
        CGContextRestoreGState(context_);
    }
#endif
    if (!layers_.empty() && layers_.back().level == saveCount_) layers_.pop_back();
    --saveCount_;
}

void JavaCanvasRenderer::restore() {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    popSave();
}

void JavaCanvasRenderer::restoreToCount(int count) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    int target = count > 0 ? (count - 1) : 0;
    while (saveCount_ > target) popSave();
}

// The layer starts transparent, so masks drawn inside only affect its own content.
bool JavaCanvasRenderer::saveLayer(float left, float top, float right, float bottom, bool bounded, int alpha,
                                   int mode) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    const int level = save();
#if defined(__APPLE__)
    if (context_) {
        CGContextSaveGState(context_);
        CGContextSetAlpha(context_, std::clamp(alpha, 0, 255) / 255.0f);
        CGContextSetBlendMode(context_, cg_blend_mode(mode));
        CGRect bounds = CGContextGetClipBoundingBox(context_);
        if (bounded) {
            bounds = CGRectIntersection(bounds, CGRectStandardize(CGRectMake(left, top, right - left, bottom - top)));
        }
        if (CGRectIsNull(bounds)) bounds = CGRectZero;
        CGContextBeginTransparencyLayerWithRect(context_, bounds, nullptr);
        layers_.push_back({level, mode});
        return true;
    }
#endif
    (void)left; (void)top; (void)right; (void)bottom; (void)bounded; (void)alpha; (void)mode; (void)level;
    return false;
}

void JavaCanvasRenderer::setBlendMode(int mode) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    blendMode_ = mode < 0 ? 3 : mode;
}

void JavaCanvasRenderer::setShader(const ShaderSpec& spec, int alpha, uint32_t filterColor, int filterMode) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    shader_ = spec;
    shaderAlpha_ = std::clamp(alpha, 0, 255);
    shaderFilterColor_ = filterColor;
    shaderFilterMode_ = filterMode;
    hasShader_ = true;
}

void JavaCanvasRenderer::clearShader() {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    hasShader_ = false;
    shader_ = ShaderSpec();
}

void JavaCanvasRenderer::translate(float dx, float dy) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
#if defined(__APPLE__)
    if (context_) CGContextTranslateCTM(context_, dx, dy);
#endif
}

void JavaCanvasRenderer::scale(float sx, float sy) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
#if defined(__APPLE__)
    if (context_) CGContextScaleCTM(context_, sx, sy);
#endif
}

void JavaCanvasRenderer::rotate(float degrees) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
#if defined(__APPLE__)
    if (context_) CGContextRotateCTM(context_, static_cast<CGFloat>(degrees * (M_PI / 180.0)));
#endif
}

void JavaCanvasRenderer::concat(float a, float b, float c, float d, float tx, float ty) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
#if defined(__APPLE__)
    if (context_) {
        CGAffineTransform m = CGAffineTransformMake(a, b, c, d, tx, ty);
        CGContextConcatCTM(context_, m);
    }
#endif
}

void JavaCanvasRenderer::clipRect(float left, float top, float right, float bottom) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
#if defined(__APPLE__)
    if (context_) {
        CGRect r = CGRectStandardize(CGRectMake(left, top, right - left, bottom - top));
        CGContextClipToRect(context_, r);
    }
#endif
}

#if defined(__APPLE__)
// Fills or strokes |path| with the current paint colour, blend mode and shader.
void JavaCanvasRenderer::paintPath(CGPathRef path, uint32_t argb, int style, float strokeWidth, bool evenOdd) {
    if (!context_ || !path) return;
    const bool plain = !hasShader_ && blendMode_ == 3;
    if (plain && (argb >> 24) == 0) return;
    CGContextSaveGState(context_);
    CGContextSetBlendMode(context_, cg_blend_mode(blendMode_));
    setup_paint_context(context_, argb, style, strokeWidth);
    if (hasShader_) {
        // The shader replaces the colour inside the shape's coverage.
        CGContextAddPath(context_, path);
        if (style == 1) {
            CGContextReplacePathWithStrokedPath(context_);
            CGContextClip(context_);
        } else if (evenOdd) {
            CGContextEOClip(context_);
        } else {
            CGContextClip(context_);
        }
        shadeClip();
    } else {
        CGContextAddPath(context_, path);
        if (style == 1) {
            CGContextStrokePath(context_);
        } else if (style == 2) {
            CGContextDrawPath(context_, evenOdd ? kCGPathEOFillStroke : kCGPathFillStroke);
        } else if (evenOdd) {
            CGContextEOFillPath(context_);
        } else {
            CGContextFillPath(context_);
        }
    }
    CGContextRestoreGState(context_);
}

// Clamped linear and radial gradients without a colour filter map directly onto CoreGraphics.
bool JavaCanvasRenderer::drawGradientClip() {
    const ShaderSpec& s = shader_;
    if ((s.kind != kShaderLinear && s.kind != kShaderRadial) || s.tileX != 0 || shaderFilterMode_ >= 0 ||
        !IsGradientShader(s) || s.count < 2) {
        return false;
    }
    if (s.kind == kShaderLinear && std::hypot(s.geom[2] - s.geom[0], s.geom[3] - s.geom[1]) <= 1e-6) return false;
    if (s.kind == kShaderRadial && s.geom[2] <= 1e-6f) return false;
    // |s.m| maps user space to shader space; the gradient is drawn in shader space.
    const CGAffineTransform toShader = CGAffineTransformMake(s.m[0], s.m[3], s.m[1], s.m[4], s.m[2], s.m[5]);
    if (std::fabs(s.m[0] * s.m[4] - s.m[1] * s.m[3]) < 1e-12) return true;
    std::vector<CGFloat> components(static_cast<size_t>(s.count) * 4);
    std::vector<CGFloat> locations(static_cast<size_t>(s.count));
    for (int i = 0; i < s.count; ++i) {
        const uint32_t c = s.colors[i];
        components[i * 4] = ((c >> 16) & 255) / 255.0;
        components[i * 4 + 1] = ((c >> 8) & 255) / 255.0;
        components[i * 4 + 2] = (c & 255) / 255.0;
        components[i * 4 + 3] = (c >> 24) / 255.0;
        const double position = s.stops != nullptr ? s.stops[i] : static_cast<double>(i) / (s.count - 1);
        // CoreGraphics expects non-decreasing locations within [0, 1].
        locations[i] = std::clamp<CGFloat>(std::isfinite(position) ? position : 0, i > 0 ? locations[i - 1] : 0, 1);
    }
    CGGradientRef gradient =
        CGGradientCreateWithColorComponents(colorSpace_, components.data(), locations.data(), s.count);
    if (!gradient) return false;
    const CGGradientDrawingOptions extend = kCGGradientDrawsBeforeStartLocation | kCGGradientDrawsAfterEndLocation;
    CGContextSaveGState(context_);
    CGContextSetAlpha(context_, shaderAlpha_ / 255.0f);
    CGContextConcatCTM(context_, CGAffineTransformInvert(toShader));
    if (s.kind == kShaderLinear) {
        CGContextDrawLinearGradient(context_, gradient, CGPointMake(s.geom[0], s.geom[1]),
                                    CGPointMake(s.geom[2], s.geom[3]), extend);
    } else {
        const CGPoint center = CGPointMake(s.geom[0], s.geom[1]);
        CGContextDrawRadialGradient(context_, gradient, center, 0, center, s.geom[2], extend);
    }
    CGContextRestoreGState(context_);
    CGGradientRelease(gradient);
    return true;
}

// Paints the current shader across the clip; other shaders are sampled per device pixel.
void JavaCanvasRenderer::shadeClip() {
    CGRect clip = CGContextGetClipBoundingBox(context_);
    if (CGRectIsNull(clip) || CGRectIsEmpty(clip)) return;
    if (drawGradientClip()) return;
    const ShaderSpec& s = shader_;
    // Device pixels of the clip box, so the shader is sampled once per covered pixel.
    const CGAffineTransform ctm = CGContextGetCTM(context_);
    CGRect device = CGRectIntegral(CGRectApplyAffineTransform(clip, ctm));
    device = CGRectIntersection(device, CGRectMake(0, 0, width_, height_));
    if (CGRectIsNull(device) || CGRectIsEmpty(device)) return;
    const int w = static_cast<int>(device.size.width), h = static_cast<int>(device.size.height);
    if (w <= 0 || h <= 0 || static_cast<int64_t>(w) * h > 16LL * 1024 * 1024) return;
    // Device pixel -> user space; |s.m| then maps user space to shader space.
    const CGAffineTransform inverse = CGAffineTransformInvert(ctm);
    std::vector<uint32_t> rgba(static_cast<size_t>(w) * h);
    for (int row = 0; row < h; ++row) {
        // Device rows grow upwards in the bitmap context; image rows are drawn top-down below.
        const double dy = device.origin.y + h - row - 0.5;
        for (int col = 0; col < w; ++col) {
            const CGPoint p = CGPointApplyAffineTransform(
                CGPointMake(device.origin.x + col + 0.5, dy), inverse);
            const uint32_t argb = ModulatePixelAlpha(
                FilterPixelColor(EvaluateShader(s, p.x, p.y), shaderFilterColor_, shaderFilterMode_), shaderAlpha_);
            rgba[static_cast<size_t>(row) * w + col] = argb_to_premult_rgba(argb);
        }
    }
    CGImageRef img = create_cgimage_from_pixels(rgba.data(), w, h);
    if (!img) return;
    CGContextSaveGState(context_);
    CGContextConcatCTM(context_, inverse);
    CGContextDrawImage(context_, device, img);
    CGContextRestoreGState(context_);
    CGImageRelease(img);
}
#endif

void JavaCanvasRenderer::drawColor(uint32_t argb) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (!framebuffer_) return;
#if defined(__APPLE__)
    if (context_) {
        CGContextSaveGState(context_);
        setup_paint_context(context_, argb, 0, 1.0f);
        CGContextSetBlendMode(context_, cg_blend_mode(blendMode_));
        CGRect clipBox = CGContextGetClipBoundingBox(context_);
        if (!CGRectIsNull(clipBox)) {
            if (hasShader_) shadeClip();
            else CGContextFillRect(context_, clipBox);
        }
        CGContextRestoreGState(context_);
        return;
    }
#endif
    uint32_t rgba = argb_to_rgba(argb);
    size_t totalPixels = static_cast<size_t>(width_) * static_cast<size_t>(height_);
    uint64_t rgba2 = (static_cast<uint64_t>(rgba) << 32) | rgba;
    uint64_t* ptr64 = reinterpret_cast<uint64_t*>(framebuffer_);
    size_t pairs = totalPixels / 2;
    for (size_t i = 0; i < pairs; ++i) {
        ptr64[i] = rgba2;
    }
    if (totalPixels % 2 != 0) {
        framebuffer_[totalPixels - 1] = rgba;
    }
}

void JavaCanvasRenderer::drawRect(float left, float top, float right, float bottom, uint32_t argb,
                                  int style, float strokeWidth) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (!framebuffer_) return;
#if defined(__APPLE__)
    if (context_) {
        if (hasShader_ || blendMode_ != 3) {
            CGPathRef rectPath = CGPathCreateWithRect(CGRectMake(left, top, right - left, bottom - top), nullptr);
            paintPath(rectPath, argb, style, strokeWidth, false);
            CGPathRelease(rectPath);
            return;
        }
        setup_paint_context(context_, argb, style, strokeWidth);
        CGRect rect = CGRectMake(left, top, right - left, bottom - top);
        if (style == 1) {
            CGContextStrokeRect(context_, rect);
        } else if (style == 2) {
            CGContextFillRect(context_, rect);
            CGContextStrokeRect(context_, rect);
        } else {
            CGContextFillRect(context_, rect);
        }
        return;
    }
#endif
    int l = std::max(0, static_cast<int>(left));
    int t = std::max(0, static_cast<int>(top));
    int r = std::min(width_, static_cast<int>(right));
    int b = std::min(height_, static_cast<int>(bottom));
    if (l >= r || t >= b) return;

    const uint32_t alpha = argb >> 24;
    if (alpha == 0) return;
    uint32_t rgba = argb_to_rgba(argb);
    for (int y = t; y < b; ++y) {
        uint32_t* row = framebuffer_ + y * width_;
        if (alpha == 255) {
            for (int x = l; x < r; ++x) row[x] = rgba;
            continue;
        }
        const uint32_t inverse = 255 - alpha;
        const uint32_t sr = (argb >> 16) & 255, sg = (argb >> 8) & 255, sb = argb & 255;
        for (int x = l; x < r; ++x) {
            const uint32_t dst = row[x];
            const uint32_t nr = (sr * alpha + (dst & 255) * inverse + 127) / 255;
            const uint32_t ng = (sg * alpha + ((dst >> 8) & 255) * inverse + 127) / 255;
            const uint32_t nb = (sb * alpha + ((dst >> 16) & 255) * inverse + 127) / 255;
            const uint32_t na = alpha + ((dst >> 24) * inverse + 127) / 255;
            row[x] = na << 24 | nb << 16 | ng << 8 | nr;
        }
    }
}

void JavaCanvasRenderer::drawRoundRect(float left, float top, float right, float bottom,
                                       float rx, float ry, uint32_t argb,
                                       int style, float strokeWidth) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (!framebuffer_) return;
#if defined(__APPLE__)
    if (context_) {
        ScopedCanvasAutoreleasePool pool;
        CGRect rect = CGRectStandardize(CGRectMake(left, top, right - left, bottom - top));
        // CoreGraphics rejects corner radii larger than half the side.
        const CGFloat cx = std::clamp<CGFloat>(rx, 0, rect.size.width / 2);
        const CGFloat cy = std::clamp<CGFloat>(ry, 0, rect.size.height / 2);
        CGPathRef roundRect = CGPathCreateWithRoundedRect(rect, cx, cy, nullptr);
        if (roundRect) {
            paintPath(roundRect, argb, style, strokeWidth, false);
            CGPathRelease(roundRect);
        }
        return;
    }
#endif
    drawRect(left, top, right, bottom, argb, style, strokeWidth);
}

void JavaCanvasRenderer::drawOval(float left, float top, float right, float bottom,
                                  uint32_t argb, int style, float strokeWidth) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (!framebuffer_) return;
#if defined(__APPLE__)
    if (context_) {
        ScopedCanvasAutoreleasePool pool;
        CGPathRef oval = CGPathCreateWithEllipseInRect(CGRectMake(left, top, right - left, bottom - top), nullptr);
        paintPath(oval, argb, style, strokeWidth, false);
        CGPathRelease(oval);
        return;
    }
#endif
    drawRect(left, top, right, bottom, argb, style, strokeWidth);
}

void JavaCanvasRenderer::drawCircle(float cx, float cy, float radius,
                                    uint32_t argb, int style, float strokeWidth) {
    drawOval(cx - radius, cy - radius, cx + radius, cy + radius, argb, style, strokeWidth);
}

void JavaCanvasRenderer::drawArc(float left, float top, float right, float bottom,
                                 float startAngle, float sweepAngle, bool useCenter,
                                 uint32_t argb, int style, float strokeWidth) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (!framebuffer_ || sweepAngle == 0.0f) return;
    const float rx = (right - left) * 0.5f;
    const float ry = (bottom - top) * 0.5f;
    if (rx <= 0.0f || ry <= 0.0f) return;
#if defined(__APPLE__)
    if (context_) {
        ScopedCanvasAutoreleasePool pool;
        if (std::fabs(sweepAngle) >= 360.0f) {
            CGPathRef oval = CGPathCreateWithEllipseInRect(CGRectMake(left, top, right - left, bottom - top), nullptr);
            paintPath(oval, argb, style, strokeWidth, false);
            CGPathRelease(oval);
            return;
        }
        const float cx = (left + right) * 0.5f;
        const float cy = (top + bottom) * 0.5f;
        const CGFloat startRad = static_cast<CGFloat>(startAngle * (M_PI / 180.0));
        const CGFloat endRad = static_cast<CGFloat>((startAngle + sweepAngle) * (M_PI / 180.0));
        CGAffineTransform transform =
            CGAffineTransformScale(CGAffineTransformMakeTranslation(cx, cy), rx, ry);
        CGMutablePathRef path = CGPathCreateMutable();
        if (useCenter) {
            CGPathMoveToPoint(path, nullptr, cx, cy);
        }
        // In flipped Y-down user space, increasing radians sweeps clockwise on screen.
        CGPathAddArc(path, &transform, 0, 0, 1.0, startRad, endRad, sweepAngle < 0.0f);
        if (useCenter) {
            CGPathCloseSubpath(path);
        }
        paintPath(path, argb, style, strokeWidth, false);
        CGPathRelease(path);
        return;
    }
#endif
    (void)startAngle;
    (void)useCenter;
    drawOval(left, top, right, bottom, argb, style, strokeWidth);
}

void JavaCanvasRenderer::drawLine(float x0, float y0, float x1, float y1,
                                  uint32_t argb, float strokeWidth) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (!framebuffer_) return;
#if defined(__APPLE__)
    if (context_) {
        CGMutablePathRef line = CGPathCreateMutable();
        CGPathMoveToPoint(line, nullptr, x0, y0);
        CGPathAddLineToPoint(line, nullptr, x1, y1);
        paintPath(line, argb, 1, strokeWidth, false);
        CGPathRelease(line);
        return;
    }
#endif
    drawRect(std::min(x0, x1), std::min(y0, y1), std::max(x0, x1) + 1.0f, std::max(y0, y1) + 1.0f, argb);
}

void JavaCanvasRenderer::drawPath(const uint8_t* verbs, int verbCount,
                                  const float* coords, int coordCount,
                                  uint32_t argb, int style, float strokeWidth, bool evenOdd) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (!framebuffer_ || !verbs || verbCount <= 0 || !coords) return;
#if defined(__APPLE__)
    if (context_) {
        ScopedCanvasAutoreleasePool pool;
        CGMutablePathRef path = CGPathCreateMutable();
        int ci = 0;
        for (int i = 0; i < verbCount; ++i) {
            switch (verbs[i]) {
                case 0: // VERB_MOVE
                    if (ci + 2 <= coordCount) {
                        CGPathMoveToPoint(path, nullptr, coords[ci], coords[ci + 1]);
                        ci += 2;
                    }
                    break;
                case 1: // VERB_LINE
                    if (ci + 2 <= coordCount) {
                        CGPathAddLineToPoint(path, nullptr, coords[ci], coords[ci + 1]);
                        ci += 2;
                    }
                    break;
                case 2: // VERB_QUAD
                    if (ci + 4 <= coordCount) {
                        CGPathAddQuadCurveToPoint(path, nullptr, coords[ci], coords[ci + 1],
                                                  coords[ci + 2], coords[ci + 3]);
                        ci += 4;
                    }
                    break;
                case 3: // VERB_CUBIC
                    if (ci + 6 <= coordCount) {
                        CGPathAddCurveToPoint(path, nullptr, coords[ci], coords[ci + 1],
                                              coords[ci + 2], coords[ci + 3],
                                              coords[ci + 4], coords[ci + 5]);
                        ci += 6;
                    }
                    break;
                case 4: // VERB_CLOSE
                    CGPathCloseSubpath(path);
                    break;
                default:
                    break;
            }
        }
        paintPath(path, argb, style, strokeWidth, evenOdd);
        CGPathRelease(path);
    }
#endif
}

#if defined(__APPLE__)
void JavaCanvasRenderer::drawText(const char* text, float x, float y, uint32_t argb, float textSize,
                                  float shadowRadius, float shadowDx, float shadowDy,
                                  uint32_t shadowColor) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (!framebuffer_ || !text || !*text || width_ <= 0 || height_ <= 0) return;

    if (!context_) return;
    // Drain autoreleased CoreText/CoreGraphics temporaries on non-main threads.
    ScopedCanvasAutoreleasePool pool;

    CFStringRef cfText = CFStringCreateWithCString(kCFAllocatorDefault, text, kCFStringEncodingUTF8);
    if (!cfText) return;

    float a = ((argb >> 24) & 0xFF) / 255.0f;
    float r = ((argb >> 16) & 0xFF) / 255.0f;
    float g = ((argb >> 8) & 0xFF) / 255.0f;
    float b = (argb & 0xFF) / 255.0f;

    CGColorRef textColor = CGColorCreateGenericRGB(r, g, b, a);

    float fontSize = textSize > 0 ? textSize : 16.0f;
    CTFontRef font = get_cached_ctfont(fontSize, 0);
    if (!font) {
        CGColorRelease(textColor);
        CFRelease(cfText);
        return;
    }

    CFStringRef keys[] = { kCTFontAttributeName, kCTForegroundColorAttributeName };
    CFTypeRef values[] = { font, textColor };
    CFDictionaryRef attributes = CFDictionaryCreate(
        kCFAllocatorDefault,
        (const void**)keys,
        (const void**)values,
        2,
        &kCFTypeDictionaryKeyCallBacks,
        &kCFTypeDictionaryValueCallBacks
    );

    CFAttributedStringRef attrString = CFAttributedStringCreate(kCFAllocatorDefault, cfText, attributes);
    CTLineRef line = CTLineCreateWithAttributedString(attrString);

    if (line) {
        CGContextSaveGState(context_);
        if (shadowRadius > 0) {
            CGColorRef shadow = CGColorCreateGenericRGB(
                ((shadowColor >> 16) & 255) / 255.0f, ((shadowColor >> 8) & 255) / 255.0f,
                (shadowColor & 255) / 255.0f, ((shadowColor >> 24) & 255) / 255.0f);
            CGContextSetShadowWithColor(context_, CGSizeMake(shadowDx, shadowDy), shadowRadius, shadow);
            CGColorRelease(shadow);
        }
        CGContextSetTextMatrix(context_, CGAffineTransformMakeScale(1.0, -1.0));
        CGContextSetTextPosition(context_, x, y);
        CTLineDraw(line, context_);
        CGContextRestoreGState(context_);
        CFRelease(line);
    }

    CFRelease(attrString);
    CFRelease(attributes);
    if (font) CFRelease(font);
    CGColorRelease(textColor);
    CFRelease(cfText);
}
#else
void JavaCanvasRenderer::drawText(const char* text, float x, float y, uint32_t argb, float textSize,
                                  float shadowRadius, float shadowDx, float shadowDy,
                                  uint32_t shadowColor) {
    (void)text; (void)x; (void)y; (void)argb; (void)textSize;
    (void)shadowRadius; (void)shadowDx; (void)shadowDy; (void)shadowColor;
}
#endif

void JavaCanvasRenderer::drawBitmapText(uint32_t* pixels, int width, int height, const char* text,
                                        float x, float y, uint32_t color, float size,
                                        float shadowRadius, float shadowDx, float shadowDy,
                                        uint32_t shadowColor) {
    if (!pixels || width <= 0 || height <= 0 || !text || !*text) return;
#if defined(__APPLE__)
    ScopedCanvasAutoreleasePool pool;
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(
        pixels, width, height, 8, width * 4, cs,
        kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big
    );
    if (ctx) {
        CGContextTranslateCTM(ctx, 0, height);
        CGContextScaleCTM(ctx, 1.0, -1.0);

        CFStringRef cfText = CFStringCreateWithCString(kCFAllocatorDefault, text, kCFStringEncodingUTF8);
        if (cfText) {
            float a = ((color >> 24) & 0xFF) / 255.0f;
            float r = ((color >> 16) & 0xFF) / 255.0f;
            float g = ((color >> 8) & 0xFF) / 255.0f;
            float b = (color & 0xFF) / 255.0f;
            CGColorRef textColor = CGColorCreateGenericRGB(r, g, b, a);
            float fontSize = size > 0 ? size : 16.0f;
            CTFontRef font = get_cached_ctfont(fontSize, 0);
            if (!font) {
                CGColorRelease(textColor);
                CFRelease(cfText);
                CGContextRelease(ctx);
                CGColorSpaceRelease(cs);
                return;
            }
            CFStringRef keys[] = { kCTFontAttributeName, kCTForegroundColorAttributeName };
            CFTypeRef values[] = { font, textColor };
            CFDictionaryRef attr = CFDictionaryCreate(kCFAllocatorDefault, (const void**)keys, (const void**)values, 2,
                                                      &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            CFAttributedStringRef attrStr = CFAttributedStringCreate(kCFAllocatorDefault, cfText, attr);
            CTLineRef line = CTLineCreateWithAttributedString(attrStr);
            if (line) {
                if (shadowRadius > 0) {
                    CGColorRef shadow = CGColorCreateGenericRGB(
                        ((shadowColor >> 16) & 255) / 255.0f, ((shadowColor >> 8) & 255) / 255.0f,
                        (shadowColor & 255) / 255.0f, ((shadowColor >> 24) & 255) / 255.0f);
                    CGContextSetShadowWithColor(ctx, CGSizeMake(shadowDx, shadowDy), shadowRadius, shadow);
                    CGColorRelease(shadow);
                }
                CGContextSetTextMatrix(ctx, CGAffineTransformMakeScale(1.0, -1.0));
                CGContextSetTextPosition(ctx, x, y);
                CTLineDraw(line, ctx);
                CFRelease(line);
            }
            CFRelease(attrStr);
            CFRelease(attr);
            if (font) CFRelease(font);
            CGColorRelease(textColor);
            CFRelease(cfText);
        }
        CGContextRelease(ctx);
    }
    CGColorSpaceRelease(cs);
#endif
}

float JavaCanvasRenderer::measureText(const char* text, float textSize, int style) {
    if (!text || !*text) return 0.0f;
    const float fontSize = textSize > 0.0f ? textSize : 16.0f;
#if defined(__APPLE__)
    ScopedCanvasAutoreleasePool pool;
    CFStringRef cfText = CFStringCreateWithCString(kCFAllocatorDefault, text, kCFStringEncodingUTF8);
    if (cfText) {
        CTFontRef font = get_cached_ctfont(fontSize, style);
        if (font) {
            CFStringRef keys[] = { kCTFontAttributeName };
            CFTypeRef values[] = { font };
            CFDictionaryRef attr = CFDictionaryCreate(
                kCFAllocatorDefault,
                reinterpret_cast<const void**>(keys),
                reinterpret_cast<const void**>(values),
                1,
                &kCFTypeDictionaryKeyCallBacks,
                &kCFTypeDictionaryValueCallBacks);
            CFAttributedStringRef attrStr =
                CFAttributedStringCreate(kCFAllocatorDefault, cfText, attr);
            CTLineRef line = CTLineCreateWithAttributedString(attrStr);
            double width = 0.0;
            if (line) {
                width = CTLineGetTypographicBounds(line, nullptr, nullptr, nullptr);
                CFRelease(line);
            }
            CFRelease(attrStr);
            CFRelease(attr);
            CFRelease(font);
            CFRelease(cfText);
            return static_cast<float>(std::max(0.0, width));
        }
        CFRelease(cfText);
    }
#endif
    float total = 0.0f;
    for (const unsigned char* p = reinterpret_cast<const unsigned char*>(text); *p != 0;) {
        uint32_t cp = *p;
        if (cp < 0x80) {
            ++p;
            if (cp == ' ' || cp == 'i' || cp == 'l' || cp == '!' || cp == '.' ||
                cp == ',' || cp == ':' || cp == ';' || cp == '|' || cp == '\'') {
                total += fontSize * 0.30f;
            } else if (cp == 'm' || cp == 'w' || cp == 'M' || cp == 'W') {
                total += fontSize * 0.80f;
            } else if (cp >= 'A' && cp <= 'Z') {
                total += fontSize * 0.64f;
            } else {
                total += fontSize * 0.54f;
            }
        } else {
            int adv = (cp & 0xE0) == 0xC0 ? 2 : ((cp & 0xF0) == 0xE0 ? 3 : 4);
            for (int k = 0; k < adv && *p != 0; ++k) ++p;
            total += fontSize * (adv >= 3 ? 0.95f : 0.58f);
        }
    }
    if ((style & 1) != 0) total *= 1.05f;
    return total;
}

void JavaCanvasRenderer::getFontMetrics(float textSize, int style, float outMetrics[5]) {
    if (!outMetrics) return;
    const float fontSize = textSize > 0.0f ? textSize : 16.0f;
#if defined(__APPLE__)
    ScopedCanvasAutoreleasePool pool;
    CTFontRef font = get_cached_ctfont(fontSize, style);
    if (font) {
        const float ascent = static_cast<float>(CTFontGetAscent(font));
        const float descent = static_cast<float>(CTFontGetDescent(font));
        const float leading = static_cast<float>(CTFontGetLeading(font));
        const CGRect bbox = CTFontGetBoundingBox(font);
        CFRelease(font);
        outMetrics[0] = -std::max(ascent, static_cast<float>(CGRectGetMaxY(bbox)));
        outMetrics[1] = -ascent;
        outMetrics[2] = descent;
        outMetrics[3] = std::max(descent, static_cast<float>(-CGRectGetMinY(bbox)));
        outMetrics[4] = std::max(0.0f, leading);
        return;
    }
#endif
    (void)style;
    outMetrics[0] = -fontSize * 1.06f;
    outMetrics[1] = -fontSize * 0.92f;
    outMetrics[2] = fontSize * 0.24f;
    outMetrics[3] = fontSize * 0.30f;
    outMetrics[4] = 0.0f;
}

void JavaCanvasRenderer::drawBitmap(const uint32_t* pixels, int width, int height, float x, float y,
                                   int paintAlpha, uint32_t filterColor, int filterMode,
                                   bool alphaMask, uint32_t maskColor) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (!framebuffer_ || !pixels || width <= 0 || height <= 0) return;
#if defined(__APPLE__)
    ScopedCanvasAutoreleasePool pool;
    if (context_) {
        std::vector<uint32_t> rgba(width * height);
        for (int i = 0; i < width * height; ++i)
            rgba[i] = argb_to_premult_rgba(ModulatePixelAlpha(FilterPixelColor(alphaMask ? AlphaMaskPixel(pixels[i], maskColor) : pixels[i], filterColor, filterMode), paintAlpha));
        CGImageRef img = create_cgimage_from_pixels(rgba.data(), width, height);
        if (img) {
            CGContextSaveGState(context_);
            CGContextSetBlendMode(context_, cg_blend_mode(blendMode_));
            CGContextTranslateCTM(context_, x, y + height);
            CGContextScaleCTM(context_, 1.0, -1.0);
            CGContextDrawImage(context_, CGRectMake(0, 0, width, height), img);
            CGContextRestoreGState(context_);
            CGImageRelease(img);
            return;
        }
    }
#endif
    int dstX = static_cast<int>(x);
    int dstY = static_cast<int>(y);
    for (int sy = 0; sy < height; ++sy) {
        int py = dstY + sy;
        if (py < 0 || py >= height_) continue;
        uint32_t* dstRow = framebuffer_ + py * width_;
        const uint32_t* srcRow = pixels + sy * width;
        for (int sx = 0; sx < width; ++sx) {
            int px = dstX + sx;
            if (px >= 0 && px < width_) {
                uint32_t argb = ModulatePixelAlpha(FilterPixelColor(alphaMask ? AlphaMaskPixel(srcRow[sx], maskColor) : srcRow[sx], filterColor, filterMode), paintAlpha);
                const uint32_t alpha = argb >> 24;
                if (alpha == 0) continue;
                if (alpha == 255) { dstRow[px] = argb_to_rgba(argb); continue; }
                const uint32_t dst = dstRow[px], inverse = 255 - alpha;
                const uint32_t r = (((argb >> 16) & 255) * alpha + (dst & 255) * inverse + 127) / 255;
                const uint32_t g = (((argb >> 8) & 255) * alpha + ((dst >> 8) & 255) * inverse + 127) / 255;
                const uint32_t b = ((argb & 255) * alpha + ((dst >> 16) & 255) * inverse + 127) / 255;
                const uint32_t a = alpha + ((dst >> 24) * inverse + 127) / 255;
                dstRow[px] = a << 24 | b << 16 | g << 8 | r;
            }
        }
    }
}

void JavaCanvasRenderer::drawBitmapRegion(const uint32_t* pixels, int srcW, int srcH,
                                          int srcX, int srcY, int subW, int subH,
                                         float dstX, float dstY, float dstW, float dstH,
                                         int paintAlpha, uint32_t filterColor, int filterMode,
                                         bool alphaMask, uint32_t maskColor) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (!framebuffer_ || !pixels || srcW <= 0 || srcH <= 0 || subW <= 0 || subH <= 0 || dstW <= 0 || dstH <= 0) return;
#if defined(__APPLE__)
    ScopedCanvasAutoreleasePool pool;
    if (context_) {
        std::vector<uint32_t> rgba(subW * subH);
        for (int r = 0; r < subH; ++r) {
            const uint32_t* srcRow = pixels + (srcY + r) * srcW + srcX;
            uint32_t* dstRow = rgba.data() + r * subW;
            for (int c = 0; c < subW; ++c) {
                dstRow[c] = argb_to_premult_rgba(ModulatePixelAlpha(FilterPixelColor(alphaMask ? AlphaMaskPixel(srcRow[c], maskColor) : srcRow[c], filterColor, filterMode), paintAlpha));
            }
        }
        CGImageRef img = create_cgimage_from_pixels(rgba.data(), subW, subH);
        if (img) {
            CGContextSaveGState(context_);
            CGContextSetBlendMode(context_, cg_blend_mode(blendMode_));
            CGContextTranslateCTM(context_, dstX, dstY + dstH);
            CGContextScaleCTM(context_, 1.0, -1.0);
            CGContextDrawImage(context_, CGRectMake(0, 0, dstW, dstH), img);
            CGContextRestoreGState(context_);
            CGImageRelease(img);
            return;
        }
    }
#endif
    int dx0 = std::max(0, static_cast<int>(dstX));
    int dy0 = std::max(0, static_cast<int>(dstY));
    int dx1 = std::min(width_, static_cast<int>(dstX + dstW));
    int dy1 = std::min(height_, static_cast<int>(dstY + dstH));
    if (dx0 >= dx1 || dy0 >= dy1) return;

    for (int dy = dy0; dy < dy1; ++dy) {
        int sy = srcY + static_cast<int>((dy - dstY) * subH / dstH);
        if (sy < 0 || sy >= srcH) continue;
        uint32_t* dstRow = framebuffer_ + dy * width_;
        const uint32_t* srcRow = pixels + sy * srcW;
        for (int dx = dx0; dx < dx1; ++dx) {
            int sx = srcX + static_cast<int>((dx - dstX) * subW / dstW);
            if (sx < 0 || sx >= srcW) continue;
            uint32_t argb = ModulatePixelAlpha(FilterPixelColor(alphaMask ? AlphaMaskPixel(srcRow[sx], maskColor) : srcRow[sx], filterColor, filterMode), paintAlpha);
            const uint32_t alpha = argb >> 24;
            if (alpha == 0) continue;
            if (alpha == 255) { dstRow[dx] = argb_to_rgba(argb); continue; }
            const uint32_t dst = dstRow[dx], inverse = 255 - alpha;
            const uint32_t r = (((argb >> 16) & 255) * alpha + (dst & 255) * inverse + 127) / 255;
            const uint32_t g = (((argb >> 8) & 255) * alpha + ((dst >> 8) & 255) * inverse + 127) / 255;
            const uint32_t b = ((argb & 255) * alpha + ((dst >> 16) & 255) * inverse + 127) / 255;
            const uint32_t a = alpha + ((dst >> 24) * inverse + 127) / 255;
            dstRow[dx] = a << 24 | b << 16 | g << 8 | r;
        }
    }
}

void JavaCanvasRenderer::flush() {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    restoreToCount(0);
    if (!framebuffer_ || width_ <= 0 || height_ <= 0) return;
    if (!kudroid_gpu_canvas_allowed(g_metalLayer)) return;
#if defined(__APPLE__)
    ScopedCanvasAutoreleasePool pool;
    if (g_metalLayer && kudroid_blit_canvas_to_layer) {
        kudroid_blit_canvas_to_layer(g_metalLayer, framebuffer_, width_, height_);
    }
#endif
}

} // namespace
