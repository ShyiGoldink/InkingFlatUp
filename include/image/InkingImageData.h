#pragma once

#include <dataStruct/InkingAnchorData.h>
#include <dataStruct/InkingImageFit.h>
#include <dataStruct/InkingLayout.h>
#include <dataStruct/InkingShapeSpec.h>

#include <cstdint>

//图片组件的数据：换图只有 assetId 一个入口（图集子图就是一个 assetId，桥接层自动展开 srcRect）
//
//原版 UIKit 里图片数据继承按钮数据（"img 是没写 onClicked 的 button"，同构可复用烘法）；
//扁平化按钮数据还没定型，这里先自持字段，等 InkingButton 数据定了再对齐继承关系
struct InkingImageData : InkingAnchorData {
    //资源编号，0 = 无图（按占位色填充）
    std::uint32_t assetId = 0;
    //图片在组件矩形里的适配模式
    InkingImageFit fit = InkingImageFit::Fill;
    InkingLayoutItemMode layoutItemMode = InkingLayoutItemMode::Unchanged;
};

//形状版图片的数据：图片数据 + 一份形状；InkingShapeAble::GetShape 返回 shape 的引用
struct InkingShapeImageData : InkingImageData {
    //PolygonPath 的顶点表是借用指针，调用方须保证生命周期覆盖所有使用者
    InkingShapeSpec shape = InkingShapeSpec::Rect();
};
