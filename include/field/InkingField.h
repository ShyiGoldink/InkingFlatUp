#pragma once

#include <widget/InkingWidget.h>

// 场地节点：场景的最底层背景容器，Tag 固定为 Tag::Field
class InkingField : public InkingWidget {
public:
    // 构造场地节点并挂到指定父节点下，不重复声明 Tag 遮蔽基类
    InkingField(InkingWidget* parent, const InkingAnchorData& data)
        : InkingWidget(parent, data, Tag::Field) {}
};
