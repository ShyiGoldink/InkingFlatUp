#pragma once

// 图片组件两版（InkingImage / InkingShapeImage）共用的绘制、命中与赋值实现
//
// 只在 src/image 内部使用，不进公开头。抽这一层是为了两版图片不会各自演化
// 出"两个版本画得不一样"的问题（原版 G-02 重构记的就是这类教训）

#include <asset/InkingImageAsset.h>
#include <component/InkingComponent.h>
#include <dataStruct/InkingImageFit.h>
#include <dataStruct/InkingShapeSpec.h>
#include <dataStruct/InkingTransform.h>
#include <image/InkingImageData.h>
#include <render/InkingDraw.h>

//两版共用的 onRender 主体：按 assetId 画图，画不出退回占位色填充
inline void InkingPaintImageBody(const InkingComponent& host,
                                 const InkingShapeSpec& shape,
                                 const InkingImageData& data, float pixelX,
                                 float pixelY) {
    SDL_Renderer* renderer = inking_detail::currentRenderer();
    if (renderer == nullptr) {
        return;
    }
    const float mag = host.GetMagnification();
    //tint 恒 0xFFFFFFFF（不透明原色）：组件不暴露着色，按钮画底图同口径
    const bool painted = InkingPaintImageByAssetId(
        renderer, data.assetId, shape, host.GetWidth(), host.GetHeight(),
        mag > 0.0f ? mag : 1.0f, pixelX, pixelY, InkingTransformSpec{},
        data.fit, 0xFFFFFFFFu);
    if (!painted) {
        //assetId 无效 / 解码失败：按占位色填，不把画面变成洞
        inking_detail::FillDefaultRect(host, pixelX, pixelY);
    }
}

//两版共用的命中主体：世界坐标 → 本地坐标（与裁剪同一套逆变换公式）→ 形状 SDF 判定
inline bool InkingImageHitContains(const InkingComponent& host,
                                   const InkingShapeSpec& shape, float worldX,
                                   float worldY) {
    const int width = host.GetWidth();
    const int height = host.GetHeight();
    if (width <= 0 || height <= 0) {
        return false;
    }
    //与 InkingWidget.cpp 的 HitClipLocalRect 同一套换算，命中与裁剪口径一致
    const InkingVec2 local = InkingInverseTransform(
        host.GetSubtreeTransform(), worldX - host.GetAbsX(),
        worldY - host.GetAbsY(), static_cast<float>(width) * 0.5f,
        static_cast<float>(height) * 0.5f);
    return InkingShapeContains(shape, local.x, local.y, width, height);
}

//两版共用的换图入口：相等早退；0 = 清图退纯色；未注册/读取失败保留旧图
inline bool InkingImageSetAssetId(InkingWidget& host, InkingImageData& data,
                                  std::uint32_t assetId) {
    if (assetId == data.assetId) {
        return false;
    }
    if (assetId != 0 && !InkingLoadImageAsset(assetId).valid) {
        //注册表里没有或读不出来：保留旧图，调用方拿到 false 自行处理
        return false;
    }
    data.assetId = assetId;
    host.MarkRepaintDirty();  //换图只动画面，几何没变：不标命中脏
    return true;
}

//两版共用的换适配模式入口：相等早退
inline bool InkingImageSetFit(InkingWidget& host, InkingImageData& data,
                              InkingImageFit fit) noexcept {
    if (fit == data.fit) {
        return false;
    }
    data.fit = fit;
    host.MarkRepaintDirty();  //适配只动画面内的取图与摆放，几何没变
    return true;
}

//形状比较：InkingShapeSpec 是平铺 POD，逐字段比较（放这里避免给公共数据Struct加接口）
inline bool InkingShapeSpecEqual(const InkingShapeSpec& a,
                                 const InkingShapeSpec& b) noexcept {
    return a.kind == b.kind && a.radius == b.radius
        && a.thickness == b.thickness && a.cap == b.cap
        && a.sides == b.sides && a.rotation == b.rotation
        && a.points == b.points && a.innerRatio == b.innerRatio
        && a.chamfer == b.chamfer && a.exponent == b.exponent
        && a.startAngle == b.startAngle && a.sweepAngle == b.sweepAngle
        && a.pathPoints == b.pathPoints
        && a.pathPointCount == b.pathPointCount;
}
