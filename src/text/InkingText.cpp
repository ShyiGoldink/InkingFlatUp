#include <text/InkingText.h>

#include <render/InkingDraw.h>

#include <utility>

#include "InkingTextRenderCommon.h"

InkingText::InkingText(InkingWidget* parent, const InkingTextData& data)
    : InkingComponent(parent, data), _data(data) {
    _data.text = InkingSanitizeSingleLine(std::move(_data.text));
    SetHitPassThrough(true);
}

bool InkingText::SetText(std::string text) noexcept {
    std::string cleaned = InkingSanitizeSingleLine(std::move(text));
    if (cleaned == _data.text) {
        return false;
    }
    _data.text = std::move(cleaned);
    MarkRepaintDirty();
    return true;
}

bool InkingText::SetTextColor(std::uint32_t color) noexcept {
    if (color == _data.textColor) {
        return false;
    }
    _data.textColor = color;
    MarkRepaintDirty();
    return true;
}

bool InkingText::SetFontSize(float fontSize) noexcept {
    if (fontSize <= 0.0f || fontSize == _data.fontSize) {
        return false;
    }
    _data.fontSize = fontSize;
    MarkRepaintDirty();
    return true;
}

bool InkingText::SetFontAssetId(std::uint32_t fontAssetId) noexcept {
    if (fontAssetId == _data.fontAssetId) {
        return false;
    }
    _data.fontAssetId = fontAssetId;
    MarkRepaintDirty();
    return true;
}

bool InkingText::SetAlignment(InkingTextAlignH alignH,
                              InkingTextAlignV alignV) noexcept {
    if (alignH == _data.alignH && alignV == _data.alignV) {
        return false;
    }
    _data.alignH = alignH;
    _data.alignV = alignV;
    MarkRepaintDirty();
    return true;
}

void InkingText::onRender(float pixelX, float pixelY) const {
    SDL_Renderer* renderer = inking_detail::currentRenderer();
    InkingSingleLineDrawParams p;
    p.text = _data.text;
    p.fontSize = _data.fontSize;
    p.fontAssetId = _data.fontAssetId;
    p.color = _data.textColor;
    p.alignH = _data.alignH;
    p.alignV = _data.alignV;
    p.pixelX = pixelX;
    p.pixelY = pixelY;
    p.width = GetWidth();
    p.height = GetHeight();
    InkingPaintAlignedSingleLine(renderer, p, _measureCache);
}
