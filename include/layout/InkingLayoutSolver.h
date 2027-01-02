#pragma once

/*
 * 布局纯算术求解器：只依赖 dataStruct/InkingLayout.h，不 include Widget/Scene，
 * 不碰事件、不标脏、不改组件。相同输入永远得到相同输出，可独立用数值断言验证。
 */

#include <dataStruct/InkingLayout.h>

#include <vector>

namespace inking_layout {

/**
 * 解一次容器直接子节点的位置与尺寸。
 *
 * @param spec            容器布局规则（含对齐与内边距；持有者由接线层负责）。
 * @param containerWidth  容器设计宽。
 * @param containerHeight 容器设计高。
 * @param items           参与排布的子节点（接线层已过滤不可见节点，顺序 = GetChildren() 挂接顺序）。
 * @return 与 items 等长、一一对应的矩形；相对父组件左上角（内含内边距与对齐偏移），不含 offsetX/Y。
 */
std::vector<InkingLayoutItemOutput> Solve(const InkingLayoutSpec& spec,
                                          int containerWidth,
                                          int containerHeight,
                                          const std::vector<InkingLayoutItemInput>& items);

}  // namespace inking_layout
