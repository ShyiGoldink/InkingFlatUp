#pragma once

// 点击能力接口：在形状之上增加命中、光标和激活

#include <ability/hit/InkingShapeAble.h>
#include <input/CursorShape.h>

class InkingClickAble : public InkingShapeAble {
public:
    virtual ~InkingClickAble() = default;

    virtual InkingShapeBounds GetHitEnvelope() const = 0;
    virtual bool HitTest(float worldX, float worldY) const = 0;
    virtual InkingCursorShape GetCursorShape() const noexcept = 0;
    virtual bool Activate() = 0;
};
