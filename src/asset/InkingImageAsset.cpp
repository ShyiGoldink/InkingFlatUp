#include <asset/InkingImageAsset.h>

#include <asset/InkingAssetManager.h>

#include <render/InkingImageSampling.h>

#include <SDL3/SDL.h>

#include <cstdio>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

void LogWarn(const std::string& message) {
    std::fprintf(stderr, "[InkingImageAsset] WARN %s\n", message.c_str());
}

using ImageByteCache = std::unordered_map<std::uint32_t, std::vector<std::uint8_t>>;

//函数内静态缓存：键是真实图像文件 id（普通图自身，子图是图集页），vector 一旦插入不再改动
ImageByteCache& imageByteCache() {
    static ImageByteCache cache;
    return cache;
}

std::mutex& imageByteCacheMutex() {
    static std::mutex mutex;
    return mutex;
}

//取真实图像文件的字节缓存，未命中时经资产层读取；失败返回 nullptr
const std::vector<std::uint8_t>* LoadFileBytesCached(std::uint32_t fileAssetId) {
    {
        std::lock_guard<std::mutex> guard(imageByteCacheMutex());
        const auto found = imageByteCache().find(fileAssetId);
        if (found != imageByteCache().end()) {
            return &found->second;
        }
    }
    //IO 与加载都在锁外做
    std::vector<std::uint8_t> loaded =
        InkingAssetManager::Instance().ReadAssetData(fileAssetId);
    if (loaded.empty()) {
        LogWarn("资产 " + std::to_string(fileAssetId) + " 图片字节为空");
        return nullptr;
    }
    std::lock_guard<std::mutex> guard(imageByteCacheMutex());
    //并发时另一线程可能先插入：emplace 不覆盖先到项
    const auto inserted = imageByteCache().emplace(fileAssetId, std::move(loaded));
    return &inserted.first->second;
}

InkingImageBytes MakeImageBytes(std::uint32_t fileAssetId,
                                const std::vector<std::uint8_t>& bytes) {
    //name 按真实图像文件 id 编码：同页几百个子图共享同一张纹理缓存键
    return InkingImageBytes{bytes.data(), bytes.size(),
                            "asset-image/" + std::to_string(fileAssetId)};
}

}  // namespace

InkingLoadedImage InkingLoadImageAsset(std::uint32_t assetId) {
    InkingLoadedImage loaded;
    if (assetId == 0) {
        return loaded;
    }
    InkingAssetEntry entry;
    if (!InkingAssetManager::Instance().GetAssetEntry(assetId, entry)) {
        return loaded;
    }
    if (entry.atlasAssetId == 0) {
        //独立文件资源（含图集页自身）
        const std::vector<std::uint8_t>* bytes = LoadFileBytesCached(assetId);
        if (bytes == nullptr) {
            return loaded;
        }
        loaded.image = MakeImageBytes(assetId, *bytes);
        //尺寸探测内部按 name+size 缓存，同一文件只解一次
        inking_detail::ProbeImageSize(loaded.image, &loaded.naturalWidth,
                                      &loaded.naturalHeight);
        loaded.valid = !loaded.image.Empty();
        return loaded;
    }

    //图集子图：校验矩形与页引用
    if (entry.atlasX < 0 || entry.atlasY < 0 || entry.atlasW <= 0
        || entry.atlasH <= 0) {
        LogWarn("图集子图 " + std::to_string(assetId) + " 矩形非法");
        return loaded;
    }
    InkingAssetEntry pageEntry;
    if (!InkingAssetManager::Instance().GetAssetEntry(entry.atlasAssetId,
                                                      pageEntry)
        || pageEntry.atlasAssetId != 0) {
        LogWarn("图集子图 " + std::to_string(assetId) + " 指向的页 "
                + std::to_string(entry.atlasAssetId) + " 不存在或仍是子图");
        return loaded;
    }
    const std::vector<std::uint8_t>* pageBytes =
        LoadFileBytesCached(entry.atlasAssetId);
    if (pageBytes == nullptr) {
        return loaded;
    }
    loaded.image = MakeImageBytes(entry.atlasAssetId, *pageBytes);
    loaded.srcRect = InkingShapeBounds{static_cast<float>(entry.atlasX),
                                       static_cast<float>(entry.atlasY),
                                       static_cast<float>(entry.atlasW),
                                       static_cast<float>(entry.atlasH)};
    loaded.naturalWidth = entry.atlasW;
    loaded.naturalHeight = entry.atlasH;
    loaded.valid = !loaded.image.Empty();
    return loaded;
}

bool InkingPaintImageByAssetId(SDL_Renderer* renderer, std::uint32_t assetId,
                               const InkingShapeSpec& shape, int width,
                               int height, float magnification, float pixelX,
                               float pixelY,
                               const InkingTransformSpec& transform,
                               InkingImageFit fit, std::uint32_t tintColor) {
    if (renderer == nullptr) {
        return false;
    }
    const InkingLoadedImage loaded = InkingLoadImageAsset(assetId);
    if (!loaded.valid) {
        return false;
    }
    return inking_detail::PaintImage(renderer, loaded.image, shape, width,
                                     height, magnification, pixelX, pixelY,
                                     transform, fit, tintColor, loaded.srcRect);
}
