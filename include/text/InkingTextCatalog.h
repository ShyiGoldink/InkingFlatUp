#pragma once

#include <asset/InkingAssetManager.h>
#include <dataStruct/InkingTextsData.h>

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

class InkingTextCatalog {
public:
    static InkingTextCatalog& Shared() noexcept;

    bool ConfigureLanguages(const std::vector<InkingLanguageSpec>& languages);

    InkingTextKeyId KeyFor(const std::string& key);
    InkingTextKeyId FindKeyId(const std::string& key) const noexcept;
    const std::string& KeyString(InkingTextKeyId keyId) const noexcept;

    bool SwitchLanguage(const std::string& language);
    bool ReloadCurrentLanguage();

    const std::string& CurrentLanguage() const noexcept;
    std::uint32_t CurrentFontAssetId() const noexcept;
    std::uint64_t Version() const noexcept { return _version; }

    const std::string& Lookup(InkingTextKeyId keyId) const noexcept;
    std::size_t KeyCount() const noexcept { return _keys.size(); }
    std::size_t LanguageCount() const noexcept { return _languages.size(); }

private:
    bool LoadLanguageValues(const InkingLanguageSpec& spec,
                            std::vector<std::string>& outValues) const;

    std::vector<InkingLanguageSpec> _languages;
    int _currentLanguageIndex = -1;
    std::vector<std::string> _keys;
    std::unordered_map<std::string, InkingTextKeyId> _keyToId;
    std::vector<std::string> _values;
    std::uint64_t _version = 0;
};
