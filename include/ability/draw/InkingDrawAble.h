#pragma once

// 绘制能力接口：只声明提交绘制，不持有节点、渲染器或缓存

// 前向声明
struct SDL_Renderer;

class InkingDrawAble {
public:
    virtual ~InkingDrawAble() = default;

    // 本帧是否有装饰笔要绘制
    virtual bool HasRenderDecoration() const noexcept = 0;
    // 提交本节点的自身内容，absX / absY 是设计坐标下的绝对位置
    virtual void SubmitToRenderer(SDL_Renderer* renderer, float absX, float absY) const = 0;
    // 提交本节点的装饰笔
    virtual void SubmitDecorationToRenderer(SDL_Renderer* renderer, float absX, float absY) const = 0;
};
