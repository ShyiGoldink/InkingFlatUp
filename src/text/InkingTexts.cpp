#include <text/InkingTexts.h>

#include <render/InkingDraw.h>

#include <cstdio>

#include "InkingTextRenderCommon.h"

namespace {

void LogWarn(const std::string& message) {
    std::fprintf(stderr, "[InkingTexts] WARN %s\n", message.c_str());
}

}

InkingTexts::InkingTexts(InkingWidget* parent, const InkingTextsData& data)
    : InkingComponent(parent, data), _data(data), _catalog(InkingTextCatalog::Shared()) {
    InitState();
}

InkingTexts::InkingTexts(InkingWidget* parent,
                         const std::vector<InkingLanguageSpec>& languages,
                         const InkingTextsData& data)
    : InkingComponent(parent, data), _data(data), _catalog(InkingTextCatalog::Shared()) {
    if (!_catalog.ConfigureLanguages(languages)) {
        LogWarn("语言配置无效，继续使用共享表现状");
    }
    InitState();
}

InkingTexts::InkingTexts(InkingWidget* parent, InkingTextCatalog& catalog,
                         const InkingTextsData& data)
    : InkingComponent(parent, data), _data(data), _catalog(catalog) {
    InitState();
}

void InkingTexts::InitState() {
    SetHitPassThrough(true);
    _keyId = _catalog.KeyFor(_data.key);
    _seenVersion = _catalog.Version();
    _resolvedText = _catalog.Lookup(_keyId);
}

bool InkingTexts::SwitchSharedLanguage(const std::string& language) {
    return InkingTextCatalog::Shared().SwitchLanguage(language);
}

bool InkingTexts::ReloadSharedLanguage() {
    return InkingTextCatalog::Shared().ReloadCurrentLanguage();
}

std::string InkingTexts::GetKey() const {
    return _catalog.KeyString(_keyId);
}

std::string InkingTexts::GetText() const {
    return _catalog.Lookup(_keyId);
}

bool InkingTexts::SetKey(const std::string& key) noexcept {
    if (_data.key == key) {
        return false;
    }
    _data.key = key;
    _keyId = _catalog.KeyFor(key);
    _resolvedText = _catalog.Lookup(_keyId);
    MarkRepaintDirty();
    return true;
}

bool InkingTexts::SetTextColor(std::uint32_t color) noexcept {
    if (color == _data.textColor) {
        return false;
    }
    _data.textColor = color;
    MarkRepaintDirty();
    return true;
}

bool InkingTexts::SetFontSize(float fontSize) noexcept {
    if (fontSize <= 0.0f || fontSize == _data.fontSize) {
        return false;
    }
    _data.fontSize = fontSize;
    MarkRepaintDirty();
    return true;
}

bool InkingTexts::SetAlignment(InkingTextAlignH alignH,
                               InkingTextAlignV alignV) noexcept {
    if (alignH == _data.alignH && alignV == _data.alignV) {
        return false;
    }
    _data.alignH = alignH;
    _data.alignV = alignV;
    MarkRepaintDirty();
    return true;
}

void InkingTexts::onRender(float pixelX, float pixelY) const {
    const std::uint64_t version = _catalog.Version();
    if (version != _seenVersion) {
        _resolvedText = _catalog.Lookup(_keyId);
        _seenVersion = version;
    }
    InkingSingleLineDrawParams p;
    p.text = _resolvedText;
    p.fontSize = _data.fontSize;
    p.fontAssetId = _catalog.CurrentFontAssetId();
    p.color = _data.textColor;
    p.alignH = _data.alignH;
    p.alignV = _data.alignV;
    p.pixelX = pixelX;
    p.pixelY = pixelY;
    p.width = GetWidth();
    p.height = GetHeight();
    InkingPaintAlignedSingleLine(inking_detail::currentRenderer(), p, _measureCache);
}
