#pragma once

#include <component/InkingComponent.h>
#include <dataStruct/InkingTextData.h>

#include <cstdint>
#include <string>

class InkingText : public InkingComponent {
public:
    InkingText(InkingWidget* parent, const InkingTextData& data);

    const InkingTextData& GetData() const noexcept { return _data; }
    const std::string& GetText() const noexcept { return _data.text; }

    bool SetText(std::string text) noexcept;
    bool SetTextColor(std::uint32_t color) noexcept;
    bool SetFontSize(float fontSize) noexcept;
    bool SetFontAssetId(std::uint32_t fontAssetId) noexcept;
    bool SetAlignment(InkingTextAlignH alignH, InkingTextAlignV alignV) noexcept;

    InkingLayoutItemMode GetLayoutItemMode() const noexcept override { return _data.layoutItemMode; }

protected:
    void onRender(float pixelX, float pixelY) const override;

private:
    InkingTextData _data;
    mutable InkingTextMeasureCache _measureCache;
};
