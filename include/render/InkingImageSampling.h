#pragma once

// 图片层：把一张图片字节变成纹理并按形状裁剪绘制（位图，不含 SVG）
//
// 解码在首次绘制时做，进的是通用纹理缓存层；本层只管 解码 / 渗色 / 尺寸探测 / 采样模式
// 文件名 InkingImageSampling：InkingImage 这个名字让给业务组件（同 InkingTextTexture 的处理）

#include <dataStruct/InkingImageBytes.h>
#include <dataStruct/InkingImageFit.h>
#include <dataStruct/InkingShapeSpec.h>
#include <dataStruct/InkingTransform.h>

#include <SDL3/SDL.h>

#include <cstdint>

namespace inking_detail {

// 图片纹理的采样模式；进程级，不支持逐图混用
enum class ImageSampling {
    Linear,  // 双线性（默认）
    Nearest, // 最近邻（像素素材放大后硬边）
};

// 切换采样模式并立刻重设表里已建好的图片纹理（不碰字形纹理）
void SetImageSampling(ImageSampling mode) noexcept;
ImageSampling GetImageSampling() noexcept;

// 画一张图片：按形状裁剪、跟着变换走；解不出来返回 false，调用方可退回按颜色填
// srcRect 是这一帧在纹理里的像素矩形，全零 = 整张纹理
bool PaintImage(SDL_Renderer* renderer, const InkingImageBytes& image,
                const InkingShapeSpec& shape, int width, int height,
                float magnification, float pixelX, float pixelY,
                const InkingTransformSpec& transform, InkingImageFit fit,
                std::uint32_t tintColor, const InkingShapeBounds& srcRect = {},
                bool edgeFeather = true);

// 量一张图片的固有像素尺寸，不需要渲染器、不建纹理；解不出来返回 false
bool ProbeImageSize(const InkingImageBytes& image, int* width, int* height);

}  // namespace inking_detail
