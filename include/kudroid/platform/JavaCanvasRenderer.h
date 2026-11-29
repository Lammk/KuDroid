#pragma once

#include <cstdint>
#include <cstddef>
#include <mutex>
#include <vector>

#include "kudroid/platform/ShaderEval.h"

#if defined(__APPLE__)
#include <CoreGraphics/CoreGraphics.h>
#endif

namespace kudroid {

class JavaCanvasRenderer {
public:
    static JavaCanvasRenderer& getInstance();

    void init(int width, int height);

    // Canvas state management
    int save();
    void restore();
    void restoreToCount(int count);
    int getSaveCount() const { return saveCount_; }
    void translate(float dx, float dy);
    void scale(float sx, float sy);
    void rotate(float degrees);
    void concat(float a, float b, float c, float d, float tx, float ty);
    void clipRect(float left, float top, float right, float bottom);
    // Pushes a save level; returns true when it also opened an offscreen layer that the matching
    // restore composites with |alpha| and Porter-Duff |mode|.
    bool saveLayer(float left, float top, float right, float bottom, bool bounded, int alpha, int mode);

    // Paint state for the following primitives; Porter-Duff numbering, 3 is source-over.
    void setBlendMode(int mode);
    // Shader arrays must stay valid until clearShader(); |spec.m| maps user space to shader space.
    void setShader(const ShaderSpec& spec, int alpha, uint32_t filterColor, int filterMode);
    void clearShader();

    // 2D primitives
    void drawColor(uint32_t argb);
    void drawRect(float left, float top, float right, float bottom, uint32_t argb,
                  int style = 0, float strokeWidth = 1.0f);
    void drawRoundRect(float left, float top, float right, float bottom,
                       float rx, float ry, uint32_t argb,
                       int style = 0, float strokeWidth = 1.0f);
    void drawCircle(float cx, float cy, float radius, uint32_t argb,
                    int style = 0, float strokeWidth = 1.0f);
    void drawOval(float left, float top, float right, float bottom, uint32_t argb,
                  int style = 0, float strokeWidth = 1.0f);
    void drawArc(float left, float top, float right, float bottom,
                 float startAngle, float sweepAngle, bool useCenter,
                 uint32_t argb, int style = 0, float strokeWidth = 1.0f);
    void drawLine(float x0, float y0, float x1, float y1, uint32_t argb,
                  float strokeWidth = 1.0f);
    void drawPath(const uint8_t* verbs, int verbCount,
                  const float* coords, int coordCount,
                  uint32_t argb, int style = 0, float strokeWidth = 1.0f,
                  bool evenOdd = false);

    // Text rendering and metrics
    void drawText(const char* text, float x, float y, uint32_t argb, float textSize,
                  float shadowRadius = 0, float shadowDx = 0, float shadowDy = 0,
                  uint32_t shadowColor = 0);
    static void drawBitmapText(uint32_t* pixels, int width, int height, const char* text,
                               float x, float y, uint32_t color, float size,
                               float shadowRadius, float shadowDx, float shadowDy,
                               uint32_t shadowColor);
    static float measureText(const char* text, float textSize, int style = 0);
    static void getFontMetrics(float textSize, int style, float outMetrics[5]);

    // Bitmap rendering. An alpha mask takes its colour from |maskColor| and coverage from the pixels.
    void drawBitmap(const uint32_t* pixels, int width, int height, float x, float y,
                    int alpha = 255, uint32_t filterColor = 0, int filterMode = -1,
                    bool alphaMask = false, uint32_t maskColor = 0);
    void drawBitmapRegion(const uint32_t* pixels, int srcW, int srcH,
                          int srcX, int srcY, int subW, int subH,
                          float dstX, float dstY, float dstW, float dstH,
                          int alpha = 255, uint32_t filterColor = 0, int filterMode = -1,
                          bool alphaMask = false, uint32_t maskColor = 0);
    void flush();

    int getWidth() const { std::lock_guard<std::recursive_mutex> lock(mutex_); return width_; }
    int getHeight() const { std::lock_guard<std::recursive_mutex> lock(mutex_); return height_; }
    bool hasBoundMetalSurface() const;
    const uint32_t* getBuffer() const { return framebuffer_; }

private:
    JavaCanvasRenderer();
    JavaCanvasRenderer(int width, int height);
    ~JavaCanvasRenderer();

    int width_ = 1080;
    mutable std::recursive_mutex mutex_;
    int height_ = 1920;
    int saveCount_ = 0;
    uint32_t* framebuffer_ = nullptr;
    size_t bufferSize_ = 0;
    int blendMode_ = 3;
    bool hasShader_ = false;
    ShaderSpec shader_;
    int shaderAlpha_ = 255;
    uint32_t shaderFilterColor_ = 0;
    int shaderFilterMode_ = -1;
    struct Layer {
        int level;
        int mode;
    };
    // Save levels that opened a transparency layer, innermost last.
    std::vector<Layer> layers_;

    void popSave();

#if defined(__APPLE__)
    CGColorSpaceRef colorSpace_ = nullptr;
    CGContextRef context_ = nullptr;

    void paintPath(CGPathRef path, uint32_t argb, int style, float strokeWidth, bool evenOdd);
    void shadeClip();
    bool drawGradientClip();
#endif
};

} // namespace
