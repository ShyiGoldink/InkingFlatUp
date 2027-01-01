#pragma once

#include <dataStruct/InkingImageBytes.h>
#include <dataStruct/InkingImageFit.h>
#include <dataStruct/InkingShapeSpec.h>
#include <dataStruct/InkingTransform.h>

#include <cstdint>

//前向声明，避免公共头把 SDL3 拖进来
struct SDL_Renderer;

//一次按资产编号取图的结果，已把图集子图展开成"页字节视图 + 页内像素矩形"
struct InkingLoadedImage {
    //实际图像来源（独立图自身 或 图集页）的字节视图，非拥有
    InkingImageBytes image;
    //子图在大图里的像素矩形；非图集子图时为全 0（表示整张）
    InkingShapeBounds srcRect{};
    //原始自然宽（普通图由文件尺寸探测得到，子图直接为 atlasW）
    int naturalWidth = 0;
    //原始自然高（普通图由文件尺寸探测得到，子图直接为 atlasH）
    int naturalHeight = 0;
    bool valid = false;
};

//按资产编号加载图片：普通图与图集子图内部自动区分，业务不感知
//返回非拥有视图，字节缓存在进程内长期有效；assetId 为 0、未注册、读取失败、子图矩形非法或空文件时 valid=false
InkingLoadedImage InkingLoadImageAsset(std::uint32_t assetId);

//按资产编号画一张图片：普通图与图集子图内部自动区分；失败返回 false，调用方可退回纯色填充
bool InkingPaintImageByAssetId(SDL_Renderer* renderer, std::uint32_t assetId,
                               const InkingShapeSpec& shape, int width,
                               int height, float magnification, float pixelX,
                               float pixelY,
                               const InkingTransformSpec& transform,
                               InkingImageFit fit,
                               std::uint32_t tintColor = 0xFFFFFFFFu);
