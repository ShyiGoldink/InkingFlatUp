#pragma once

#include <dataStruct/InkingColor.h>
#include <dataStruct/InkingAffine.h>
#include <dataStruct/InkingImageFit.h>
#include <dataStruct/InkingShapeSpec.h>
#include <dataStruct/InkingTransform.h>

#include <SDL3/SDL.h>

#include <cstdint>

namespace inking_detail {

//当前渲染器的槽位
SDL_Renderer*& currentRendererSlot();

//当前渲染器，不得在提交过程中时为nullptr
inline SDL_Renderer* currentRenderer() {
    return currentRendererSlot();
}
//当前节点的相似仿射变换槽位
InkingAffine& currentAncestorAffineSlot();
//获取当前的相似仿射变换
inline InkingAffine currentAncestorAffine() {
    return currentAncestorAffineSlot();
}
//将InkingFlatUp的颜色转换为SDL实际使用的颜色
inline void setDrawColor(SDL_Renderer* renderer, std::uint32_t color) {
    SDL_SetRenderDrawColor(renderer, InkingColorRed(color), InkingColorGreen(color),
                           InkingColorBlue(color), InkingColorAlpha(color));
}
//唯一的形状填充入口，边缘抗锯齿，基于提交的形状作为唯一真相
void fillShape(SDL_Renderer* renderer, const InkingShapeSpec& shape, int width,
               int height, float magnification, float pixelX, float pixelY,
               const InkingTransformSpec& transform, std::uint32_t color);

//沿着形状边界绘制描边，描边居中，一半在形状外，一半在形状内
void strokeShape(SDL_Renderer* renderer, const InkingShapeSpec& shape, int width,
                 int height, float magnification, float pixelX, float pixelY,
                 const InkingTransformSpec& transform, float strokeWidth,
                 std::uint32_t color);
//按照形状填充纹理，形状的变换与纹理相同
void fillShapeTextured(SDL_Renderer* renderer, const InkingShapeSpec& shape, int width,
                       int height, float magnification, float pixelX,
                       float pixelY, const InkingTransformSpec& transform,
                       SDL_Texture* texture, const InkingImageFitSpec& fit,
                       std::uint32_t tintColor,
                       bool edgeFeather = true);

// 把一张纹理画到组件本地 (offsetX, offsetY) 处，画出来是 drawWidth × drawHeight
// 变换绕组件中心，与形状同一套语义，祖先仿射一起应用
// source 为空画整张纹理；非空只取该矩形（字形图集那一格）
void drawTextureTransformed(SDL_Renderer* renderer, SDL_Texture* texture,
                            float offsetX, float offsetY, float drawWidth,
                            float drawHeight, int width, int height,
                            float magnification, float pixelX, float pixelY,
                            const InkingTransformSpec& transform,
                            const SDL_FRect* source = nullptr);

}  // namespace inking_detail
