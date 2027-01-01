#include "InkingTextRenderCommon.h"

#include <render/InkingBatch.h>
#include <render/InkingTextTexture.h>
#include <asset/InkingAssetManager.h>

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>

std::string InkingSanitizeSingleLine(std::string text) {
    for (char& ch : text) {
        if (ch == '\r' || ch == '\n') {
            ch = ' ';
        }
    }
    return text;
}

void InkingPaintAlignedSingleLine(SDL_Renderer* renderer,
                                  const InkingSingleLineDrawParams& params,
                                  InkingTextMeasureCache& cache) {
    if (renderer == nullptr || params.text.empty() || params.width <= 0
        || params.height <= 0) {
        return;
    }
    const float fontSize = params.fontSize > 0.0f ? params.fontSize : 16.0f;
    const std::uint32_t fontId =
        params.fontAssetId != 0 ? params.fontAssetId : kInkingDefaultFontAssetId;
    if (!cache.valid || cache.text != params.text || cache.fontSize != fontSize
        || cache.fontAssetId != fontId) {
        InkingTextRequest req;
        req.text = params.text;
        req.fontSize = fontSize;
        req.fontAssetId = fontId;
        req.color = params.color;
        const InkingTextMetrics m = InkingMeasureText(req);
        cache.text = params.text;
        cache.fontSize = fontSize;
        cache.fontAssetId = fontId;
        cache.width = m.width;
        cache.height = m.height;
        cache.valid = true;
    }
    const float textW = cache.width;
    const float textH = cache.height;
    float offsetX = 0.0f;
    switch (params.alignH) {
        case InkingTextAlignH::Left:
            offsetX = 0.0f;
            break;
        case InkingTextAlignH::Center:
            offsetX = (static_cast<float>(params.width) - textW) * 0.5f;
            break;
        case InkingTextAlignH::Right:
            offsetX = static_cast<float>(params.width) - textW;
            break;
    }
    float offsetY = 0.0f;
    switch (params.alignV) {
        case InkingTextAlignV::Top:
            offsetY = 0.0f;
            break;
        case InkingTextAlignV::Middle:
            offsetY = (static_cast<float>(params.height) - textH) * 0.5f;
            break;
        case InkingTextAlignV::Bottom:
            offsetY = static_cast<float>(params.height) - textH;
            break;
    }
    InkingTextRequest drawReq;
    drawReq.text = params.text;
    drawReq.fontSize = fontSize;
    drawReq.fontAssetId = fontId;
    drawReq.color = params.color;
    drawReq.offsetX = offsetX;
    drawReq.offsetY = offsetY;

    const int boxX = static_cast<int>(std::lround(params.pixelX));
    const int boxY = static_cast<int>(std::lround(params.pixelY));
    const int boxW = params.width;
    const int boxH = params.height;
    SDL_Rect prevClip{0, 0, 0, 0};
    const bool hadPrevClip = SDL_RenderClipEnabled(renderer);
    if (hadPrevClip) {
        SDL_GetRenderClipRect(renderer, &prevClip);
    }
    inking_detail::NoteImmediateDraw();
    SDL_Rect boxClip{boxX, boxY, boxW, boxH};
    if (!params.transform.IsIdentity()) {
        const float centerX = params.pixelX + static_cast<float>(boxW) * 0.5f;
        const float centerY = params.pixelY + static_cast<float>(boxH) * 0.5f;
        const float right = params.pixelX + static_cast<float>(boxW);
        const float bottom = params.pixelY + static_cast<float>(boxH);
        const float xs[4] = {params.pixelX, right, params.pixelX, right};
        const float ys[4] = {params.pixelY, params.pixelY, bottom, bottom};
        float minX = 0.0f;
        float minY = 0.0f;
        float maxX = 0.0f;
        float maxY = 0.0f;
        for (int i = 0; i < 4; ++i) {
            const InkingVec2 point = InkingApplyTransform(params.transform, xs[i],
                                                          ys[i], centerX, centerY);
            if (i == 0) {
                minX = point.x;
                maxX = point.x;
                minY = point.y;
                maxY = point.y;
                continue;
            }
            if (point.x < minX) {
                minX = point.x;
            }
            if (point.x > maxX) {
                maxX = point.x;
            }
            if (point.y < minY) {
                minY = point.y;
            }
            if (point.y > maxY) {
                maxY = point.y;
            }
        }
        const int left = static_cast<int>(std::floor(minX));
        const int top = static_cast<int>(std::floor(minY));
        const int rightEdge = static_cast<int>(std::ceil(maxX));
        const int bottomEdge = static_cast<int>(std::ceil(maxY));
        boxClip = SDL_Rect{left, top, rightEdge - left, bottomEdge - top};
    }
    SDL_Rect targetClip = boxClip;
    if (hadPrevClip) {
        const int x0 = std::max(prevClip.x, boxClip.x);
        const int y0 = std::max(prevClip.y, boxClip.y);
        const int w = std::max(0, std::min(prevClip.x + prevClip.w, boxClip.x + boxClip.w) - x0);
        const int h = std::max(0, std::min(prevClip.y + prevClip.h, boxClip.y + boxClip.h) - y0);
        targetClip = SDL_Rect{x0, y0, w, h};
    }
    SDL_SetRenderClipRect(renderer, &targetClip);
    inking_detail::PaintText(renderer, drawReq, params.width, params.height,
                             1.0f, params.pixelX, params.pixelY,
                             params.transform);
    inking_detail::NoteImmediateDraw();
    if (hadPrevClip) {
        SDL_SetRenderClipRect(renderer, &prevClip);
    } else {
        SDL_SetRenderClipRect(renderer, nullptr);
    }
}
