#include <text/InkingTextCatalog.h>

#include <util/InkingJson.h>

#include <cstdio>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace {

void LogWarn(const std::string& message) {
    std::fprintf(stderr, "[InkingTextCatalog] WARN %s\n", message.c_str());
}

const std::string& EmptyString() {
    static const std::string empty;
    return empty;
}

}

InkingTextCatalog& InkingTextCatalog::Shared() noexcept {
    static InkingTextCatalog* inst = new InkingTextCatalog();
    return *inst;
}

bool InkingTextCatalog::ConfigureLanguages(
    const std::vector<InkingLanguageSpec>& languages) {
    if (languages.empty()) {
        LogWarn("语言配置为空，保持现状");
        return false;
    }
    std::unordered_set<std::string> seen;
    for (const InkingLanguageSpec& spec : languages) {
        if (spec.language.empty()) {
            LogWarn("语言配置中存在空语言码");
            return false;
        }
        if (spec.jsonAssetId == 0) {
            LogWarn("语言 " + spec.language + " 的 jsonAssetId 为 0");
            return false;
        }
        if (!seen.insert(spec.language).second) {
            LogWarn("语言码重复：" + spec.language);
            return false;
        }
    }
    const std::string oldLang = CurrentLanguage();
    _languages = languages;
    int keptIndex = -1;
    if (!oldLang.empty()) {
        for (std::size_t index = 0; index < _languages.size(); ++index) {
            if (_languages[index].language == oldLang) {
                keptIndex = static_cast<int>(index);
                break;
            }
        }
    }
    if (keptIndex >= 0) {
        _currentLanguageIndex = keptIndex;
    } else {
        _currentLanguageIndex = -1;
        _values.assign(_keys.size(), std::string());
    }
    ++_version;
    return true;
}

InkingTextKeyId InkingTextCatalog::KeyFor(const std::string& key) {
    const auto found = _keyToId.find(key);
    if (found != _keyToId.end()) {
        return found->second;
    }
    if (_keys.size() >= static_cast<std::size_t>(kInvalidInkingTextKeyId)) {
        LogWarn("静态 Key 表已满，无法登记新 key");
        return kInvalidInkingTextKeyId;
    }
    const InkingTextKeyId id = static_cast<InkingTextKeyId>(_keys.size());
    _keys.push_back(key);
    _keyToId.emplace(key, id);
    if (_values.size() != _keys.size()) {
        _values.resize(_keys.size());
    }
    return id;
}

InkingTextKeyId InkingTextCatalog::FindKeyId(const std::string& key) const noexcept {
    const auto found = _keyToId.find(key);
    if (found == _keyToId.end()) {
        return kInvalidInkingTextKeyId;
    }
    return found->second;
}

const std::string& InkingTextCatalog::KeyString(
    InkingTextKeyId keyId) const noexcept {
    if (static_cast<std::size_t>(keyId) < _keys.size()) {
        return _keys[keyId];
    }
    return EmptyString();
}

const std::string& InkingTextCatalog::Lookup(InkingTextKeyId keyId) const noexcept {
    if (static_cast<std::size_t>(keyId) >= _keys.size()) {
        return EmptyString();
    }
    if (static_cast<std::size_t>(keyId) < _values.size()
        && !_values[keyId].empty()) {
        return _values[keyId];
    }
    return _keys[keyId];
}

const std::string& InkingTextCatalog::CurrentLanguage() const noexcept {
    if (_currentLanguageIndex >= 0
        && static_cast<std::size_t>(_currentLanguageIndex) < _languages.size()) {
        return _languages[static_cast<std::size_t>(_currentLanguageIndex)].language;
    }
    return EmptyString();
}

std::uint32_t InkingTextCatalog::CurrentFontAssetId() const noexcept {
    if (_currentLanguageIndex >= 0
        && static_cast<std::size_t>(_currentLanguageIndex) < _languages.size()) {
        const std::uint32_t fontId =
            _languages[static_cast<std::size_t>(_currentLanguageIndex)].fontAssetId;
        if (fontId != 0) {
            return fontId;
        }
    }
    return kInkingDefaultFontAssetId;
}

bool InkingTextCatalog::LoadLanguageValues(
    const InkingLanguageSpec& spec, std::vector<std::string>& outValues) const {
    const std::vector<std::uint8_t> bytes =
        InkingAssetManager::Instance().ReadAssetData(spec.jsonAssetId);
    if (bytes.empty()) {
        LogWarn("语言 " + spec.language + " 的 JSON 读取失败或为空：assetId="
                + std::to_string(spec.jsonAssetId));
        return false;
    }
    const std::string raw(bytes.begin(), bytes.end());
    const inking_json::Result parsed = inking_json::Parse(raw);
    if (!parsed.ok || !parsed.value.IsObject()) {
        LogWarn("语言 JSON 解析失败或非对象：语言=" + spec.language + " 错误="
                + parsed.error);
        return false;
    }
    std::vector<std::string> nextValues(_keys.size(), std::string());
    std::size_t unknownCount = 0;
    for (const auto& field : parsed.value.fields) {
        if (!field.second.IsString()) {
            LogWarn("语言 " + spec.language + " 的字段 " + field.first
                    + " 不是字符串（实际类型：" + field.second.KindName() + "）");
            return false;
        }
        const auto found = _keyToId.find(field.first);
        if (found == _keyToId.end()) {
            ++unknownCount;
            continue;
        }
        if (!field.second.text.empty()) {
            nextValues[found->second] = field.second.text;
        }
    }
    outValues = std::move(nextValues);
    if (unknownCount > 0) {
        LogWarn("语言 " + spec.language + " 有 " + std::to_string(unknownCount)
                + " 个未登记的 key 已忽略");
    }
    return true;
}

bool InkingTextCatalog::SwitchLanguage(const std::string& language) {
    int foundIndex = -1;
    for (std::size_t index = 0; index < _languages.size(); ++index) {
        if (_languages[index].language == language) {
            foundIndex = static_cast<int>(index);
            break;
        }
    }
    if (foundIndex < 0) {
        LogWarn("未知语言码：" + language);
        return false;
    }
    std::vector<std::string> nextValues;
    if (!LoadLanguageValues(_languages[static_cast<std::size_t>(foundIndex)],
                            nextValues)) {
        return false;
    }
    _values.swap(nextValues);
    _currentLanguageIndex = foundIndex;
    ++_version;
    return true;
}

bool InkingTextCatalog::ReloadCurrentLanguage() {
    if (_currentLanguageIndex < 0
        || static_cast<std::size_t>(_currentLanguageIndex) >= _languages.size()) {
        LogWarn("尚未设置当前语言，无法重载");
        return false;
    }
    const std::string lang = CurrentLanguage();
    return SwitchLanguage(lang);
}
