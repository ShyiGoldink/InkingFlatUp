#pragma once

/*
提交层：收集形状顶点，按纹理分批提交
连续同纹理的绘制合并为一次 SDL_RenderGeometry，顺序与调用顺序一致
*/

#include <dataStruct/InkingShapeSpec.h>
#include <dataStruct/InkingTransform.h>

#include <SDL3/SDL.h>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace inking_detail {

//一个节点的顶点缓存槽，顶点存本地设备坐标
struct VertexCacheSlot {
    std::vector<SDL_Vertex> vertices;
    std::vector<int> indices;

    //生成这批顶点时的形状参数，任一项变化就重算
    InkingShapeSpec shape{};
    int width = 0;
    int height = 0;
    float magnification = 0.0f;
    InkingTransformSpec transform{};
    //颜色也属于缓存键，顶点自带颜色
    std::uint32_t color = 0u;
    bool valid = false;
};

//提交层累计计数，自检取差值
struct BatchStats {
    std::uint64_t geometrySubmissions = 0;
    std::uint64_t vertexRebuilds = 0;
    std::uint64_t vertexReuses = 0;
    std::uint64_t textureSubmissions = 0;
    std::uint64_t batchFlushes = 0;
    std::uint64_t batchSplits = 0;
    std::uint64_t textureDraws = 0;
};

BatchStats BatchStatsSnapshot() noexcept;

//当前正在绘制的节点缓存槽
void SetCurrentNode(VertexCacheSlot* slot) noexcept;
VertexCacheSlot* CurrentNode() noexcept;

//每帧开始清空缓冲，结束把剩余顶点刷出
void BeginFrame(SDL_Renderer* renderer) noexcept;
void EndFrame() noexcept;

//立即把待提交的几何批刷出
void FlushGeometry() noexcept;

//追加本地顶点，由提交层平移到 pixelX / pixelY
void AppendLocalGeometry(const SDL_Vertex* vertices, std::size_t vertexCount,
                         const int* indices, std::size_t indexCount,
                         float pixelX, float pixelY, bool reused);

//追加带纹理的本地顶点，纹理变化时先刷出上一批
void AppendTexturedGeometry(SDL_Texture* texture, const SDL_Vertex* vertices,
                            std::size_t vertexCount, const int* indices,
                            std::size_t indexCount, float pixelX,
                            float pixelY);

//将本地顶点加上绝对位置并应用祖先仿射
void ApplyAncestorAffineToVertices(SDL_Vertex* vertices, std::size_t vertexCount,
                                   float pixelX, float pixelY) noexcept;

//矩形 Fill 图片是否并入几何批
void SetImageBatchingEnabled(bool enabled) noexcept;
bool ImageBatchingEnabled() noexcept;

//立即绘制前调用，先刷出已缓冲的几何
void NoteImmediateDraw() noexcept;

//设置设备像素裁剪矩形，会先刷出当前批次
void SetClipRect(SDL_Renderer* renderer, const InkingShapeBounds& deviceRect) noexcept;
void ClearClipRect(SDL_Renderer* renderer) noexcept;

}  // namespace inking_detail
