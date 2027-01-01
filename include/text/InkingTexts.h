#pragma once

#include <component/InkingComponent.h>
#include <dataStruct/InkingTextsData.h>
#include <text/InkingTextCatalog.h>

#include <cstdint>
#include <string>
#include <vector>

class InkingTexts : public InkingComponent {
public:
    InkingTexts(InkingWidget* parent, const InkingTextsData& data);
    InkingTexts(InkingWidget* parent, const std::vector<InkingLanguageSpec>& languages,
                const InkingTextsData& data);
    InkingTexts(InkingWidget* parent, InkingTextCatalog& catalog,
                const InkingTextsData& data);

    static bool SwitchSharedLanguage(const std::string& language);
    static bool ReloadSharedLanguage();

    const InkingTextsData& GetData() const noexcept { return _data; }
    InkingTextKeyId KeyId() const noexcept { return _keyId; }
    std::string GetKey() const;
    std::string GetText() const;

    bool SetKey(const std::string& key) noexcept;
    bool SetTextColor(std::uint32_t color) noexcept;
    bool SetFontSize(float fontSize) noexcept;
    bool SetAlignment(InkingTextAlignH alignH, InkingTextAlignV alignV) noexcept;

    InkingLayoutItemMode GetLayoutItemMode() const noexcept override { return _data.layoutItemMode; }

protected:
    void onRender(float pixelX, float pixelY) const override;

private:
    void InitState();

    InkingTextsData _data;
    InkingTextCatalog& _catalog;
    InkingTextKeyId _keyId = kInvalidInkingTextKeyId;
    mutable std::uint64_t _seenVersion = 0;
    mutable std::string _resolvedText;
    mutable InkingTextMeasureCache _measureCache;
};
