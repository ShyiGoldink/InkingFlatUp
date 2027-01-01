#pragma once

// 形状能力接口：只提供形状，裁剪与命中共用这一份形状

#include <dataStruct/InkingShapeSpec.h>

class InkingShapeAble {
public:
    virtual ~InkingShapeAble() = default;

    // 形状本身。绘制裁剪和命中判定都从这里取同一份形状。
    virtual const InkingShapeSpec& GetShape() const noexcept = 0;
};
