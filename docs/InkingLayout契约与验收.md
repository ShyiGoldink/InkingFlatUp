# InkingLayout 契约、边界与排查手册

> 2026-12-31 定稿并落代码。本文对应“为什么这样写 / 边界在哪 / 坏了怎么查”三问。

## 1. 文件与分层

| 文件 | 层 | 职责 |
| --- | --- | --- |
| `include/dataStruct/InkingLayout.h` | 纯数据 | 模式枚举、`InkingLayoutSpec`、子组件输入/输出矩形、`2px` 下限常量；不依赖 Widget |
| `include/layout/InkingLayoutSolver.h` / `src/layout/InkingLayoutSolver.cpp` | 纯算术 | `inking_layout::Solve`：纯函数，输入尺寸/配置，输出每个孩子的 `(x, y, w, h)`，不碰组件、不标脏 |
| `include/layout/InkingLayout.h` / `src/layout/InkingLayout.cpp` | 拥有者组件 | 持有 spec、订阅拥有者 `layoutDirtyEvent`、回调只标脏、`FlushIfDirty` 里写回锚点和尺寸 |
| `InkingWidget`（`layoutDirtyEvent` / `GetLayoutItemMode` / `SetSubtreeClip` / `GetLayout`） | 树与事件 | 结构脏冒泡沿途发事件、Resize 沿父链发尺寸事件、提供裁剪开关与被排列者默认选项 |
| `InkingScene`（`FlushLayouts`） | 消费时机 | `sortDrawList()` 开头（`QueryHit` / `Render` / `DispatchPointer` / `TickLogic` / `BuildDrawList` 必经）统一惰性 flush |

## 2. 定稿规格速查

### 三个概念别混
1. **排列模式 `InkingLayoutMode`**：`Horizontal` / `Vertical` / `Grid`。
2. **Layout 内部填充模式 `InkingLayoutFillMode`**：
   - `Strict` 严格 = **不允许换行换列**（横向只排 1 行、纵向只排 1 列，数量参数在严格下不关心）。
   - `Auto` 自动 = **允许换行 / 换列**（横向数量 `C > 0` 每满 `C` 个换行，`C == 0` 按自然宽试排一行放下的个数换行；纵向对称看纵向数量 `R`）。
   - 在 `Grid` 下**不关心**内部填充模式。
3. **被排列者选项 `InkingLayoutItemMode`**（在 `InkingWidget::GetLayoutItemMode()` 上，默认 `Unchanged`）：
   - `Auto`（子组件自动）= 放大缩小占满空隙，下限 **2px**；在 H/V 里只改主轴尺寸（横向改宽、纵向调高），交叉轴保持自然尺寸；在 Grid 里宽高都撑满格子。
   - `Unchanged` 不改变大小 = 布局不改它尺寸，位置放在对应槽位左上角（设置对齐后在槽位内按对齐偏移）。
4. **对齐 `horizontalAlign` / `verticalAlign`** 与 **四边内边距 `paddingLeft/Top/Right/Bottom`**（2027-01-02 新增）：
   - 内容区 = 容器去掉四边内边距（负值按 0，剩余不足按 0）；所有排列和对齐都在内容区内算，输出再平移到相对容器左上角。
   - 线性模式：主轴方向用 `horizontalAlign`（横向）/ `verticalAlign`（纵向）对齐整组（无 `Auto` 项时整体偏移；有 `Auto` 项已吃满主轴不再偏移）；交叉方向的枚举同时管**整块排的靠边/居中**与**行内每项在行交叉跨度内的对齐**（如行高 24 内 16 高的文字垂直居中）。默认 `Left` / `Top` + 零内边距 = 旧行为不变。
   - Grid：格子填满内容区；`Unchanged` 项在各自格子内按两轴对齐偏移，`Auto` 项撑满格子不偏移。
   - 内容溢出容器时居中/末尾对齐会产生负坐标（向两侧溢出），由拥有者的 `SetSubtreeClip(true)` 裁剪。

### 各模式公式（全为设计坐标，相对父组件左上角）
- **横向严格**：所有可见孩子从左到右排。先扣掉 `Unchanged` 孩子的自然宽与所有横向空隙，剩余空间由 `Auto` 孩子平分，每个夹到 `≥ 2px`；若不足 2px 则全部按 2px 画，互不重叠（游标按最终宽度推进），总宽超父组件则向右溢出。
- **横向自动（换行）**：先用孩子的**自然宽度**分行（`C>0` 按个数切，`C=0` 按自然宽+横向空隙贪心装满父宽，每行至少 1 个）；行高 = 该行最大自然高，行从上到下以 `纵向空隙` 隔开，超父高往下溢出。行内再按 Strict 同规则分宽度。
- **纵向严格 / 纵向自动**：与横向完全对称（横向空隙管 X、纵向空隙管 Y 在任何模式下含义不变）。
- **网格（选 2 + 甲 + B）**：
  - 可见窗口 **C 列 × R 行**：`横向数量 > 0` 就是列数 C，`纵向数量 > 0` 就是行数 R；填 `0`（不关心）的那一项用第一个可见孩子的自然宽/高 + 对应空隙按父宽/父高推算窗口格数（至少 1，且不超过孩子数）。两个都填各自生效（不用旧的 max 规则）。
  - 格宽 = `(父宽 - 横向空隙×(C-1)) ÷ C`，格高 = `(父高 - 纵向空隙×(R-1)) ÷ R`，最小 2px（甲）。
  - **B 列优先填充**：第 `k` 个可见孩子（0 基）放在 `col = k / R`、`row = k % R` —— 每列塞满 R 个再进下一列。
  - **多余顺延到框外**：`col >= C` 的孩子自然排在第 C+1、C+2… 列，位置紧接窗口右侧并使用同一套格宽格高；父容器开裁剪后不可见也不可点。删掉前面的孩子，后面的自动按列序补进窗口。
  - 格内 `Auto` 撑满格子（≥2px）；`Unchanged` 保持原尺寸放格子左上角（设置对齐后在格子内偏移）。
- **其它统一默认**：
  - 空隙方向固定：`horizontalGap` = X（左右），`verticalGap` = Y（上下）；内容区默认占满容器（四边 `padding* = 0`）、内容默认靠左/上起排（`horizontalAlign = Left`、`verticalAlign = Top`），与旧版行为一致；对齐与内边距语义见上文第 4 条。
  - 不可见（`IsVisible() == false`）直接子节点不参与排布，自身位置尺寸不动；重新可见会经 `SetVisible` 结构脏触发重排。
  - 开启 `InkingLayout` 的拥有者自动 `SetSubtreeClip(true)`（`HasSubtreeClip()` 默认返回 `_subtreeClip`）。因此 `offset` 之外的 2px 溢出和 Grid 框外顺延**绘制被裁、线性命中和递归命中也都被裁**（本次补齐了 `InkingScene::queryHitInternal` 的祖先裁剪检查）。

## 3. 为什么这样写（三个关键决策）

1. **事件回调只置 `_dirty = true`，绝不立即 Solve**
   - 子节点析构时 `~InkingWidget` 在基类析构体里发 `Detach`，此时子对象的派生部分已析构；回调里若直接读子对象虚函数会踩半死状态。延迟到 flush 再读 `GetChildren()`，那时死节点已从 `_children` 摘掉。
   - `SetParent` 只在旧父链发 `Detach`（且在静默摘除之前）、只在新父链发 `HierarchyDirty`。所以事件挂在 `InkingWidget::onTreeBubble` **转发给父亲之前**发出（`HierarchyDirty` 与 `Detach` 两类，`SingleFocusRequest` 不发）：新父、旧父、沿途嵌套外层祖先都能收到标脏。`~InkingWidget` 开头再 `layoutDirtyEvent.Clear()` 兜底。
2. **位置只改 `traceAnchor`，尺寸走 `Resize`，不碰 `offset`**
   - 换算式：`traceAnchor.x = (rect.x + selfAnchor.x × rect.width) / parentW`（y 同理），保留原 `selfAnchor`；`GetX()` 结果 = `rect.x + offsetX`，用户 `ChangeOffset` 永远叠加在布局之上不被吞。
   - `Resize` 与 `ChangeTraceAnchor` 内部自带幂等判断与 `MarkHitDirty + MarkRepaintDirty`：结果不变时第二次 flush 返回 false，不重置重绘安静帧计数、不闪重绘。父尺寸 ≤ 0 时跳过本趟并清脏，后续容器 `Resize` 事件会再次标脏，不除零、不出 NaN。
3. **自然尺寸记忆（`SizeRecord`）防历史漂移**
   - 如果自动换行直接用上次被拉宽后的 `GetWidth()` 当自然宽，窗口宽度微调就会错误换行（例如自然宽 80 被拉成 93 后，父宽 360 放不下 4 个 93 就会把第 4 个误判换行）。
   - Layout 记住每个直接子节点的 `{natural, 上次 applied}`：本次读到 `GetWidth/Height` 仍等于上次写入值，说明没被外部改过，继续用原自然宽；外部显式 `Resize` 改变了它则刷新自然宽。表按 flush 重建，子节点析构后旧键只参与指针地址比较、绝不解引用。
4. **容器继承 `InkingWidget` 而非 `InkingComponent`**
   - 遵循 `docs/Todo.txt` 第 3 条（容器作为 `InkingComponent` 有焦点冲突风险），`InkingLayout` 只要求 `InkingWidget&` 拥有者（`InkingField` 也可用）。
5. **求解写回完成后发 `layoutDoneEvent`（事件槽，2027-01-02 定稿）**
   - 归属：事件挂在 `InkingLayout` 上（`InkingEvent<>` 公开槽），**不进 `InkingWidget`**——"布局完成"是布局组件的业务事件而非 widget 生命周期，虚钩子会污染基类。分类口径：状态变化类（尺寸/锚点/父/可见性）走 widget 虚钩子，组件业务类（点击 `clickedEvent`、布局脏 `layoutDirtyEvent`、布局完成 `layoutDoneEvent`）走事件槽。
   - 触发点：`FlushIfDirty()` 里**实际写回完成**（走完写回循环）才 `Emit()`；容器宽高 ≤ 0 的空转求解**不触发**。返回值语义不变（空转仍返回 true，供 Scene 判定继续趟循环）。输出与上次相同时仍走完整写回路径、仍触发，只是写回幂等不标脏。
   - 时机纪律：`Emit` 放在 `_applying` 防回路 guard 析构**之后**，订阅者内改子节点尺寸/规格能正常置脏，由同一 `FlushLayouts` 的后续趟收敛（趟数有 `kMaxLayoutPassesPerFlush` 上限，不会无限循环）；订阅者内不要同步调 `FlushNow`/`SetSpec` 自找重入。
   - 用途：**排布后适配**——格子尺寸写回后才可读，按格子尺寸调字号、按均分结果调子内容都订阅这里，不必在 Resize/开局流程里手动追调。

## 4. 接入示例（容器持有方式）

```cpp
#include <layout/InkingLayout.h>

class PanelBox : public InkingWidget {
public:
    PanelBox(InkingWidget* parent, const InkingAnchorData& data)
        : InkingWidget(parent, data),
          _layout(*this, 4, 2, InkingLayoutMode::Grid, InkingLayoutFillMode::Strict, 10.0f, 10.0f) {}
private:
    InkingLayout _layout;  // 作为成员持有：先析构退订，基类后析构，生命周期闭环
};
```
- 子组件想改选项：override `GetLayoutItemMode()` 返回自己的 Data 字段（**不要**加回 `InkingAnchorData`），默认 `Unchanged`。
- 配置改动：`_layout.SetSpec(newSpec)` 会自动标脏；也可调 `_layout.FlushNow()` 立即强制重排本层。
- 排布后适配：订阅 `_layout.layoutDoneEvent`，在格子/子项尺寸写回后按结果调整内容（如按格子尺寸调字号）；只有实际写回才触发，0 尺寸空转不触发。
- 拥有者析构时 `_layout` 成员析构会 `Unsubscribe` 并清掉 `InkingWidget::_layout` 回指指针。若把 `InkingLayout` 单独堆在别处，**必须保证它先于拥有者销毁**。

## 5. 边界在哪（明确不做什么）

- 不做内容测量（Measure）：自然宽/高取自 `GetWidth()/GetHeight()`；文字/图片若想按内容撑开，由组件自己先 `Resize` 到期望尺寸（会触发布局事件）。
- 排布顺序固定为 `_children` 挂接顺序（不可见跳过），不受 `zIndex` 影响；目前不支持同父内插队到中间，动态插中间需先补重排接口。
- 同一容器建议只挂一个 `InkingLayout`（后构造的会覆盖 `owner._layout` 回指，前一个的事件订阅仍在，应避免）。
- 用户 `onSizeChanged` 钩子里若直接 `delete` 拥有者本节点，属自毁式回调，不在保护范围内（普通子节点增删已用成员检查保护）。

## 6. 坏了怎么查

- **改了树不重排**：看 `layout.IsDirty()`。若 false：① 检查是否只调了 `ChangeOffset`（offset 不该触发重排）；② 子节点 `IsVisible()` 是否为 false（不可见不参与）；③ 是否手动调 `FlushNow` 后位置又被人改走。若 true 但位置没变：调用 `FlushIfDirty()`，看拥有者宽高是否 ≤ 0（0 尺寸直接跳过）。
- **位置对了但 offset 叠加不对**：确认没人绕过 setter 直接改 `_offsetX/_offsetY`，且 `parentW/parentH > 0`。
- **每帧都在重排（性能或抖动）**：看 `layout.GetSolveCount()` 增量。静置状态下 `scene.FlushLayouts()` 连调多次增量必须为 0；若持续 >0，检查是否外部每帧 `Resize` 子节点（或三态组件每帧改自然尺寸）且与布局结果互相改变输入。
- **超出的孩子还能看见/点到**：检查拥有者 `HasSubtreeClip()`（或外层容器是否覆盖 `HasSubtreeClip` 返回 false 忽略了 `_subtreeClip`），以及场景渲染是否开了裁剪；`InkingLayout` 默认已调 `SetSubtreeClip(true)`。
- **`layoutDoneEvent` 没触发**：① 本层是否真的执行了写回——脏位为 false 时 `FlushIfDirty` 直接返回（没求解不触发）；② 拥有者宽高是否 ≤ 0（空转求解不触发）；③ 订阅是否挂在**持有布局的那份 `InkingLayout`** 上（另拷/另挂的不算）。注意输出与上次相同时仍走完整写回路径、仍会触发，只是写回幂等不标脏。

## 7. 本次验证记录

- 2027-01-02 `layoutDoneEvent`（初版为 `InkingWidget::onLayoutDone` 虚钩子，当日按归属口径改事件槽并撤销虚函数）：`inking` + `inking_strict` 全绿零告警；既有 `InkingButtonDemo` / `InkingButtonAddDemo` 与新增 `InkingMineDemo` 重编回归自测全绿（扫雷字号跟随即该事件的验收用例：窗口 720→480→360→720，字号 26→26→17.5→26 全由订阅回调驱动，Resize 流程无手动调用）。
- 2027-01-02 对齐/内边距字段：`inking` + `inking_strict` 全量重建零告警；`/tmp/ink_layout_probe/probe` 全绿（默认行为不变、仅 padding、双向居中、右/下对齐溢出负坐标、横向 Auto 换行整排居中、纵向居中、Grid 格子内居中+padding、场景 FlushLayouts 写回与 SetSpec 重排）。既有示例 `InkingButtonDemo` / `InkingButtonAddDemo` 自测重编通过。

- 官方严格门：CMake `inking_strict` 干净全量重建通过（GCC 15.2，`-O0 -Wall -Wextra -Wpedantic -Wshadow -Wcast-qual -Wuseless-cast -Werror`），`libinking.so` 构建通过。
- 纯算术探针（UBSan）：93 项断言 0 失败。
- 集成探针（全库源码 UBSan 插桩 + 动态链接 `libinking.so` 各跑一次）：83 项断言 0 失败，覆盖 B 缩水、offset 微调保留、回调惰性只标脏、幂等不刷重绘/命中脏、换父旧父补位、析构清理、嵌套尺寸冒泡与收敛、可见性开关、Grid B/甲/多余顺延、自动 flush 与线性命中裁剪、SDL 软件渲染像素裁剪、拥有者先析构等生命周期用例。
- 既有渲染探针 `/tmp/probe_scene_render.cpp` 回归通过（红/绿像素原样）。
