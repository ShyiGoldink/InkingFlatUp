#pragma once

//三种图片的适配模式

#include <dataStruct/InkingShapeSpec.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

//图片适配模式
enum class InkingImageFit : std::uint8_t {
    Fill = 0,  //拉伸铺满
    Contain,   //完整放进框、居中
    Cover,     //铺满框、居中、裁掉超出
};

//一次完整的图片适配计算
struct InkingImageFitSpec {
    InkingImageFit fit = InkingImageFit::Fill;
    float frameWidth = 0.0f;   //组件框宽（设备像素）
    float frameHeight = 0.0f;  //组件框高
    float imageWidth = 0.0f;   //纹理像素宽（整张）
    float imageHeight = 0.0f;  //纹理像素高（整张）

    //本帧内在纹理的像素矩形
    InkingShapeBounds srcRect{};
    //是否提供过源矩形
    bool HasSourceRect() const noexcept {
        return srcRect.width > 0.0f && srcRect.height > 0.0f;
    }
    //归一化后的像素源矩形，没提供则使用整张纹理。
    InkingShapeBounds SourceRect() const noexcept {
        if (!HasSourceRect()) {
            return InkingShapeBounds{0.0f, 0.0f, imageWidth, imageHeight};
        }
        return srcRect;
    }
    //有效输入检查，检查归一化后的像素源矩形是否能用于计算和使用
    bool Valid() const noexcept {
        return frameWidth > 0.0f && frameHeight > 0.0f && imageWidth > 0.0f
            && imageHeight > 0.0f && SourceRect().width > 0.0f
            && SourceRect().height > 0.0f;
    }
    //图片在组件矩形中实际占据的矩形
    InkingShapeBounds DrawnRect() const noexcept {
        if (!Valid()) {
            return InkingShapeBounds{0.0f, 0.0f, 0.0f, 0.0f};
        }
        const InkingShapeBounds source = SourceRect();
        float drawnWidth = frameWidth;
        float drawnHeight = frameHeight;
        if (fit != InkingImageFit::Fill) {
            const float byWidth = frameWidth / source.width;
            const float byHeight = frameHeight / source.height;
            const float scale = (fit == InkingImageFit::Contain)
                                    ? std::min(byWidth, byHeight)
                                    : std::max(byWidth, byHeight);
            drawnWidth = source.width * scale;
            drawnHeight = source.height * scale;
        }
        return InkingShapeBounds{(frameWidth - drawnWidth) * 0.5f,
                           (frameHeight - drawnHeight) * 0.5f, drawnWidth,
                           drawnHeight};
    }
    //将相对组件左上角的坐标转为纹理坐标
    void UvAt(float x, float y, float& u, float& v) const noexcept {
        const InkingShapeBounds rect = DrawnRect();
        if (rect.width <= 0.0f || rect.height <= 0.0f) {
            u = 0.0f;
            v = 0.0f;
            return;
        }
        const float u01 = (x - rect.x) / rect.width;
        const float v01 = (y - rect.y) / rect.height;
        if (!HasSourceRect()) {
            // 整张纹理，不绕(u01 × W) / W
            u = u01;
            v = v01;
            return;
        }
        const InkingShapeBounds source = srcRect;
        u = (source.x + u01 * source.width) / imageWidth;
        v = (source.y + v01 * source.height) / imageHeight;
    }
};

