#include <render/InkingImageSampling.h>

#include <render/InkingDraw.h>
#include <render/InkingTextureCache.h>

#include <SDL3_image/SDL_image.h>

#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace {

struct ImageState {
    inking_detail::ImageSampling sampling = inking_detail::ImageSampling::Linear;
    // 图片的固有尺寸缓存：纯 CPU 数据，不属于渲染器，释放纹理时不清
    std::unordered_map<std::string, std::pair<int, int>> imageSizes;
};

ImageState& imageState() {
    static ImageState instance;
    return instance;
}

SDL_ScaleMode ScaleModeOf(inking_detail::ImageSampling mode) {
    return mode == inking_detail::ImageSampling::Nearest ? SDL_SCALEMODE_NEAREST
                                                         : SDL_SCALEMODE_LINEAR;
}

SDL_Surface* DecodeImageRaw(const InkingImageBytes& image) {
    // 只读：SDL 不会改这块内存，const_cast 只是为了对上 SDL_IOFromMem 的签名
    SDL_IOStream* stream =
        SDL_IOFromMem(const_cast<std::uint8_t*>(image.data), image.size);
    if (stream == nullptr) {
        return nullptr;
    }
    return IMG_Load_IO(stream, true);  // true = 读完顺手把流关掉
}

// 把贴着不透明区域的那几圈透明像素的颜色渗出去（RGB 借邻近像素，alpha 不动）
// 不处理的话透明 PNG 的 RGB=0、A=0 外圈会被双线性采样混成黑边
SDL_Surface* BleedTransparentEdges(SDL_Surface* source) {
    const SDL_PixelFormatDetails* sourceDetails =
        source != nullptr ? SDL_GetPixelFormatDetails(source->format) : nullptr;
    if (source == nullptr || sourceDetails == nullptr
        || sourceDetails->Amask == 0u) {
        return nullptr;
    }
    SDL_Surface* copy = SDL_ConvertSurface(source, SDL_PIXELFORMAT_ARGB8888);
    if (copy == nullptr) {
        return nullptr;
    }
    const SDL_PixelFormatDetails* details =
        SDL_GetPixelFormatDetails(copy->format);
    if (details == nullptr || !SDL_LockSurface(copy)) {
        SDL_DestroySurface(copy);
        return nullptr;
    }
    const int width = copy->w;
    const int height = copy->h;
    auto* pixels = static_cast<std::uint32_t*>(copy->pixels);
    std::vector<std::uint32_t> front(pixels, pixels + width * height);
    std::vector<std::uint32_t> back = front;

    // 两轮 3×3 传播：双线性采样最多看到边界外一个像素，两圈足够
    for (int pass = 0; pass < 2; ++pass) {
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                const int index = y * width + x;
                std::uint8_t r = 0;
                std::uint8_t g = 0;
                std::uint8_t b = 0;
                std::uint8_t a = 0;
                SDL_GetRGBA(front[static_cast<std::size_t>(index)], details,
                            nullptr, &r, &g, &b, &a);
                if (a != 0u) {
                    continue;  // 自己有颜色：不动
                }
                int sumR = 0;
                int sumG = 0;
                int sumB = 0;
                int count = 0;
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int nx = x + dx;
                        const int ny = y + dy;
                        if (nx < 0 || ny < 0 || nx >= width || ny >= height) {
                            continue;
                        }
                        std::uint8_t nr = 0;
                        std::uint8_t ng = 0;
                        std::uint8_t nb = 0;
                        std::uint8_t na = 0;
                        SDL_GetRGBA(front[static_cast<std::size_t>(ny * width + nx)],
                                    details, nullptr, &nr, &ng, &nb, &na);
                        if (na == 0u) {
                            continue;
                        }
                        sumR += nr;
                        sumG += ng;
                        sumB += nb;
                        ++count;
                    }
                }
                if (count == 0) {
                    back[static_cast<std::size_t>(index)] =
                        front[static_cast<std::size_t>(index)];
                    continue;
                }
                // 颜色取邻居平均，alpha 仍是 0：像素依然完全透明
                back[static_cast<std::size_t>(index)] = SDL_MapRGBA(
                    details, nullptr, static_cast<std::uint8_t>(sumR / count),
                    static_cast<std::uint8_t>(sumG / count),
                    static_cast<std::uint8_t>(sumB / count), 0u);
            }
        }
        front.swap(back);
    }

    for (int i = 0; i < width * height; ++i) {
        pixels[i] = front[static_cast<std::size_t>(i)];
    }
    SDL_UnlockSurface(copy);
    return copy;
}

// 取或解码一张图片的纹理；键 = 名字 + 字节数（同一文件多处引用共用一张）
inking_detail::TextureEntry* AcquireImageTexture(SDL_Renderer* renderer,
                                                 const InkingImageBytes& image) {
    const std::string key =
        "img|" + image.name + "|" + std::to_string(image.size);
    if (inking_detail::TextureEntry* hit =
            inking_detail::FindTexture(renderer, key)) {
        return hit;
    }
    SDL_Surface* surface = DecodeImageRaw(image);
    if (surface == nullptr) {
        return nullptr;
    }
    SDL_Surface* bled = BleedTransparentEdges(surface);
    inking_detail::TextureEntry* entry = inking_detail::InsertTexture(
        renderer, key, bled != nullptr ? bled : surface, true);
    if (bled != nullptr) {
        SDL_DestroySurface(bled);
    }
    SDL_DestroySurface(surface);
    return entry;
}

}  // namespace

namespace inking_detail {

void SetImageSampling(ImageSampling mode) noexcept {
    imageState().sampling = mode;
    SetScaleModeForImageEntries(ScaleModeOf(mode));
}

ImageSampling GetImageSampling() noexcept { return imageState().sampling; }

bool PaintImage(SDL_Renderer* renderer, const InkingImageBytes& image,
                const InkingShapeSpec& shape, int width, int height,
                float magnification, float pixelX, float pixelY,
                const InkingTransformSpec& transform, InkingImageFit fit,
                std::uint32_t tintColor, const InkingShapeBounds& srcRect,
                bool edgeFeather) {
    if (renderer == nullptr || image.Empty() || width <= 0 || height <= 0) {
        return false;
    }
    const float mag = magnification > 0.0f ? magnification : 1.0f;

    TextureEntry* entry = AcquireImageTexture(renderer, image);
    if (entry == nullptr) {
        return false;  // 解不出来：调用方退回按颜色填
    }
    // 尺寸直接用建表时记下的那份，没填才回落问 SDL
    float textureWidth = entry->width;
    float textureHeight = entry->height;
    if (textureWidth <= 0.0f || textureHeight <= 0.0f) {
        if (!SDL_GetTextureSize(entry->texture, &textureWidth, &textureHeight)) {
            return false;
        }
    }

    // 适配模式那点几何是纯计算：框、图、模式 → 绘制区域与 UV
    InkingImageFitSpec spec;
    spec.fit = fit;
    spec.frameWidth = static_cast<float>(width) * mag;
    spec.frameHeight = static_cast<float>(height) * mag;
    spec.imageWidth = textureWidth;
    spec.imageHeight = textureHeight;
    // 图集那一刀：缩放仍按整张纹理算，srcRect 只说取哪块
    spec.srcRect = srcRect;

    // 真绘制交给形状层：同一份形状网格带上 UV 与纹理
    fillShapeTextured(renderer, shape, width, height, mag, pixelX, pixelY,
                      transform, entry->texture, spec, tintColor, edgeFeather);
    return true;
}

bool ProbeImageSize(const InkingImageBytes& image, int* width, int* height) {
    if (width != nullptr) {
        *width = 0;
    }
    if (height != nullptr) {
        *height = 0;
    }
    if (image.Empty()) {
        return false;
    }

    const std::string key =
        "size|" + image.name + "|" + std::to_string(image.size);
    const auto found = imageState().imageSizes.find(key);
    if (found != imageState().imageSizes.end()) {
        if (width != nullptr) {
            *width = found->second.first;
        }
        if (height != nullptr) {
            *height = found->second.second;
        }
        return true;
    }

    SDL_Surface* surface = DecodeImageRaw(image);
    if (surface == nullptr) {
        return false;
    }
    const int surfaceWidth = surface->w;
    const int surfaceHeight = surface->h;
    SDL_DestroySurface(surface);
    if (surfaceWidth <= 0 || surfaceHeight <= 0) {
        return false;
    }

    imageState().imageSizes.emplace(key,
                                    std::make_pair(surfaceWidth, surfaceHeight));
    if (width != nullptr) {
        *width = surfaceWidth;
    }
    if (height != nullptr) {
        *height = surfaceHeight;
    }
    return true;
}

}  // namespace inking_detail
