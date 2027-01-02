# 任务书 12：InkingVideo 矩形视频组件（批 B，解耦三层 + 资源全走 InkingAssetManager）

- 制定日期：2027-01-02（15:10 修订：视频源改为 `assetId`，经 `InkingAssetManager` 读字节喂自定义 AVIO）
- 适用分支：`dev001`（不 push，不往 `main` 同步）
- 前置拍板：
  1. **只出矩形版 `InkingVideo`**（不做 `InkingShapeVideo`、不做圆角异形框），形状固定 `InkingShapeSpec::Rect()`；fit 复用现有 `InkingImageFit`（删掉旧 `InkingVideoFit` 重复枚举）。
  2. **所有资源统一从 `InkingAssetManager` 要**：视频数据只给 `assetId`，内部通过公开的 `GetAssetEntry` + `ReadAssetData(assetId)` 拿压缩字节，**组件、解码器、内核都不碰文件路径，也不自己开文件**。
- 前置依赖：任务书 11（`InkingAudio` PCM 流公开接口）已验收；FFmpeg 开发包已装（本机实测 `libavcodec 62.11.100` / FFmpeg 8 系，`/usr/bin/ffmpeg` 可用）。
- 参考素材（**只作逻辑参考，禁整份复制**）：`~/InkingUIKit/include/video/*`、`~/InkingUIKit/src/video/InkingVideo.cpp`（旧类名 `InkingStaticVideo` 作废，新名 `InkingVideo`）。

---

## 一、已核实的现状（少踩坑清单）

1. **`InkingAssetManager` 完全不用改代码**（公开接口现成）：
   - `GetAssetEntry(id, InkingAssetEntry& out)`：查条目；`entry.atlasAssetId != 0` 是图集子图（逻辑名不是真文件），视频拒绝使用并给出明确原因。
   - `ReadAssetData(id)`：返回文件完整压缩字节 `vector<uint8_t>`（子图/未注册/读取失败返回空 vector；内部查表加锁、文件 IO 在锁外，线程安全；注释明确“若以后做资产解密在此统一处理”——**走它而不是走磁盘路径，未来加解密视频也能自动受益**）。
   - `ResolveAssetPath(id)` 在头文件里明确定位是“诊断/工具用”。**业务代码禁调它**；验收探针只用它把测试 mp4 复制进资产目录摆位。
   - 业务视频资源登记：在 `src/asset/MyAssetLibrary.cpp`（或 Golden 表）`RegisterAsset({id, "video/op.mp4", "片头"})`，`id` 避开锁定的 1（图标）、2（字体）。
   - **为什么用字节 `ReadAssetData` 而非路径**：与字体 `InkingFont`（`ReadAssetData` → 内存流）和音频 `LoadFromMemory` 同一模式；压缩字节由播放实例持有，解码 worker 独占读、无跨线程流争用；代价是每个打开的片源实例在内存里常驻一份压缩字节（一般 MP4 几 MB~几十 MB，可接受；超大电影文件以后再加流式扩展也不改公开接口）。
2. **CMake 的 FFmpeg 接入已经全部做好，零改动**：
   - `pkg_check_modules(FFMPEG ...)` 查五库；找到时给 `inking` PRIVATE 链 `PkgConfig::FFMPEG` + PRIVATE 宏 `INK_HAS_FFMPEG` + SYSTEM 头；`inking_strict` 已同步补链补宏；`INK_SOURCES` 为 `GLOB_RECURSE CONFIGURE_DEPENDS`。
   - **只有 `src/video/InkingFFmpegDecoder.cpp` 一个文件允许出现 `INK_HAS_FFMPEG` 分支和 `<libav*/...>` / `<libsw*...>` 头**。没有 FFmpeg 时工厂返回的解码器 `Open` 直接返回 false 并写明“本构建未启用 FFmpeg”，**禁止做成“Open 成功但永不出画”的假空壳**。
3. **FFmpeg 8 与像素格式（已核实）**：旧代码已用 `ch_layout` / `swr_alloc_set_opts2` 新 API；若遇 FFmpeg 8 已移除符号以编译器报错为准在本文件内适配。`sws_scale` 输出 `AV_PIX_FMT_BGRA`（行宽对齐 `width * 4`）↔ `SDL_PIXELFORMAT_ARGB8888` 流式纹理；音频 `swresample` 输出固定 **48kHz / 2 声道 / S16**，正好喂 `InkingAudioOpenPcmStream(48000, 2)`。
4. **新仓渲染机制**：
   - `drawFrame` 每帧全量重画，`onRender` 不会被“未脏”跳过。
   - 绘制走 `inking_detail::fillShapeTextured(renderer, InkingShapeSpec::Rect(), w, h, mag, pixelX, pixelY, InkingTransformSpec{}, texture, fitSpec, 0xFFFFFFFFu)`（`fillShapeTextured` 内部自带 `NoteImmediateDraw()`）。取 renderer 用 `inking_detail::currentRenderer()`；无画面兜底用 `inking_detail::FillDefaultRect(*this, pixelX, pixelY)`（`<widget/InkingWidget.h>`，吃 `GetColor()`）。
   - `InkingImageFit`（`Fill/Contain/Cover`）与 `InkingImageFitSpec` 在 `<dataStruct/InkingImageFit.h>`；`InkingImageFit` 枚举映射用显式 switch 映射到 fit 语义（`InkingImageFit` 本身直接赋给 `fitSpec.fit` 即可，无需再转别的枚举）。
   - `inking_detail::AddExternalTextureBytes/RemoveExternalTextureBytes`（`<render/InkingTextureCache.h>`）只记账；纹理不进 LRU 表。
   - **跨渲染器与渲染器先死两条红线**：组件记 `_textureRenderer`，`currentRenderer()` 变了或尺寸变了就走幂等的 `destroyTextureNow()` 销毁重建重传。又因为 `InkingWindow::Close()` 先 `ReleaseText()` 再 `SDL_DestroyRenderer`（SDL3 销毁 renderer 会连带销毁纹理），必须新建渲染层小回调表 `include/render/InkingRendererCleanup.h` + `src/render/InkingRendererCleanup.cpp`（namespace `inking_detail`：`Register(key, std::function<void(SDL_Renderer*)>)` / `Unregister(key)` / `NotifyRendererDestroying(SDL_Renderer*)`），`InkingWindow::Close()` 在 `ReleaseText()` 下一行加 `inking_detail::NotifyRendererDestroying(s.renderer);`（**Window 只依赖 render 小工具，绝不 include `InkingVideo.h`**）。视频组件注册回调 `[this](SDL_Renderer*) { destroyTextureNow(); }`，析构先 `Unregister` 再 `destroyTextureNow()`。`destroyTextureNow()` 幂等：非空 `SDL_DestroyTexture`、指针置空、`RemoveExternalTextureBytes(_textureBytes)` 后 `_textureBytes=0`、`_textureRenderer=nullptr`。
5. **每帧推进位置**：
   - 选帧/追帧/播完判定放 **`onAnimationTick(float deltaSeconds)`**（`TickFrame` 每帧真实间隔在非 const 成员里调）：更新当前帧缓存、置 `_textureDirty`、发 `opened`/`finished` 事件（普通 bool 成员防重发，无需 `mutable`）。
   - `onRender` 只做：`SDL_UpdateTexture`（仅 `_textureDirty`）+ `fillShapeTextured`（或失败 `FillDefaultRect`）。不在 `onRender` 里推进逻辑或发事件。
   - 首帧起钟：autoplay 时首帧首次上屏才启动本地时钟锚点，不让首帧加载耗时吃掉片头。
6. **代码规范**（同 `docs/Task/00-总览与通用约定.md` 第 2 节）：公开头零 `<SDL3/...>`、零 FFmpeg、零 `InkingAssetManager` include；禁 `/* */` / `/** */` / `///`、禁连续两行 `//`；`.cpp` 除特别困难点（AVIO 自定义释放顺序、BGRA 配对）各一行短注释外不写注释；未使用形参不写名字；日志 `std::fprintf(stderr, "[InkingVideo] WARN ...\n")`。
7. **数据链**：`InkingVideoData : public InkingAnchorData` 自持 `assetId`（不继承 `InkingImageData` 以免语义混淆；组件继承 `InkingComponent` 而不继承 `InkingImage`，避开“基类私有一份 `_data`”双数据旧坑）。

---

## 二、解耦分层与文件清单（单向依赖，严禁反向 include）

```
业务用户只看见：  include/video/InkingVideo.h + dataStruct/InkingVideoData.h（只出现 assetId）
                          │
                          ▼
组件胶水 InkingVideo.cpp（不 include 资产头、不 include 音频头、不 include FFmpeg）
   │ 调用资产桥接小函数          │ 持有 Player
   ▼                             ▼
InkingVideoAssetSource.cpp   InkingVideoPlayer.{h,cpp}（纯 C++，零 SDL/FFmpeg/音频/资产头）
（唯一碰 InkingAssetManager      │ 持有解码接口          │ 持有 PCM 汇接口
  的视频文件）                  ▼                       ▼
                         InkingVideoDecoder 接口   InkingPcmSink 接口
                                ▲                      ▲
                   InkingFFmpegDecoder.cpp   InkingMixerPcmSink.cpp
                   （唯一碰 FFmpeg）          （唯一 include <audio/InkingAudio.h>）
                   Open 收纯字节指针+长度，      InkingVideoAssetSource.cpp ──> InkingAssetManager
                   内部内存 AVIO 读字节
```

| 文件 | 职责与边界 | 目标行数 |
|---|---|---|
| `include/dataStruct/InkingVideoData.h` | `InkingVideoData : public InkingAnchorData`：`std::uint32_t assetId = 0;`（0=无视频画兜底色）、`fit`（`InkingImageFit` 默认 `Contain`）、`autoplay=true`、`loop=false`、`muted=false`、`volume=1.0f`、`layoutItemMode = Unchanged`。 | ~30 |
| `src/video/InkingVideoAssetSource.h` / `.cpp`（私有） | **视频侧唯一 include `<asset/InkingAssetManager.h>` 的文件**（只 `.cpp` 引，`.h` 只标准库类型）。提供两个内部函数（声明在 `.h`）：`bool IsPlayableVideoAsset(std::uint32_t id)`（id!=0、`GetAssetEntry` 找到、非图集子图、name 非空）与 `bool ReadVideoAssetBytes(std::uint32_t id, std::vector<std::uint8_t>& out, std::string& err)`（走 `ReadAssetData`，未注册/子图/空文件分别填人话错误原因）。 | 头 ~20 / cpp ~50 |
| `src/video/InkingVideoDecoder.h`（私有头） | 纯接口 + 纯数据结构（`InkingDecodedVideoFrame{ptsSeconds,width,height,bgra}`、`InkingDecodedAudioChunk{ptsSeconds,s16Bytes}`、`InkingDecodeStepResult {Video, Audio, Idle, EndOfStream, Error}`）+ 纯虚 `InkingVideoDecoder`（`Open(const std::uint8_t* data, std::size_t size, std::string& err)` / `Close()` / `Seek(double)` / `Step(...)` / 查询时长宽高音轨）+ 工厂声明 `std::unique_ptr<InkingVideoDecoder> InkingCreateVideoDecoder();`。**零 SDL/FFmpeg 头**。契约：字节缓冲由调用方持有，活到 `Close()` 返回后。 | ~85 |
| `src/video/InkingFFmpegDecoder.cpp` | 实现工厂与 FFmpeg 解码器（旧 `Impl` 的 open/seek/scaler/swr/decode 提取）。**内存 AVIO**：`opaque` 指向 `{const uint8_t* data; size_t size; size_t pos;}`（该结构体放 `Impl` 内由 Impl 持有）；read 回调 `memcpy`（剩余 0 返回 `AVERROR_EOF`）；seek 回调处理 `whence & AVSEEK_SIZE` 返回 `size`、其余按 `SEEK_SET/CUR/END` 移动 `pos`（负位置返回错误）；`avio_alloc_context`（buffer 用 `av_malloc` 分配）+ `ctx->pb` + `AVFMT_FLAG_CUSTOM_IO`，`avformat_open_input(&ctx, nullptr, nullptr, nullptr)`。**释放顺序写死**：`avformat_close_input(&ctx)` → `av_freep(&pb->buffer)` → `avio_context_free(&pb)` → `pb = nullptr`（自定义 `pb` 与字节缓冲不归 `avformat_close_input` 释放）。`#if defined(INK_HAS_FFMPEG)` 真实现，`#else` 显式失败原因。**唯一碰 FFmpeg 的文件**。 | <450 |
| `src/video/InkingPcmSink.h`（私有头） | `InkingPcmSink` 纯虚窄接口（`Open(rate,ch)`、`Push`、`WantsData`、`SetPlaying`、`PositionSeconds`、`SetVolume`、`Close`、`IsValid`）+ 工厂声明 `std::unique_ptr<InkingPcmSink> InkingCreateDefaultPcmSink();`。 | ~35 |
| `src/video/InkingMixerPcmSink.cpp` | 默认 `InkingPcmSink` 实现，一对一转发 `<audio/InkingAudio.h>` 的 8 个 PCM 流函数。**`src/video/` 下唯一 include 音频头的文件**。 | ~100 |
| `src/video/InkingVideoPlayer.h` / `.cpp`（私有） | 非 Widget 播放内核：持 `InkingVideoDecoder`（通过工厂）+ `InkingPcmSink`（默认工厂或注入）+ **当前片源字节缓冲 `_sourceBytes`（`vector<uint8_t>`）** + worker `std::thread` + mutex/cv + 有界队列（视频帧 ≤3、音频字节 ≤192000B≈1s）。不 include SDL / 音频 / 资产 / FFmpeg 头。 | 头 ~120 / cpp <450 |
| `include/video/InkingVideo.h` | 公开类声明（`class InkingVideoPlayer;` 前向声明 + `std::unique_ptr<InkingVideoPlayer>` 成员，析构在 `.cpp` 定义）；`InkingEvent<> opened; InkingEvent<> finished;`（`<event/InkingEvent.h>`）。公开头零 SDL。 | ~95 |
| `src/video/InkingVideo.cpp` | 组件胶水：`SetAssetId` 经 `ReadVideoAssetBytes` 读字节交 Player、透传播控与状态查询、`onAnimationTick` 驱动与发事件、`onRender` 纹理维护绘制/兜底（`GetMagnification()` 在 `InkingAnchor`）、`HitTest`（`InkingInverseTransform(GetSubtreeTransform(), ...)` + `InkingShapeContains(InkingShapeSpec::Rect(), ...)`，默认挡命中）、注册/注销 `InkingRendererCleanup`。不 include 资产头、音频头、FFmpeg 头。 | <300 |
| 新建 `include/render/InkingRendererCleanup.h` + `src/render/InkingRendererCleanup.cpp` | `inking_detail` 渲染器销毁清理回调表（头含 SDL，只许 `.cpp` include）。 | 头 ~25 / cpp ~45 |
| 小改 `src/window/InkingWindow.cpp` | `Close()` 里 `ReleaseText();` 下一行加 `inking_detail::NotifyRendererDestroying(s.renderer);`（补 include）。 | +2 |

（`include/asset/InkingAssetManager.h` 与 `.cpp` **零修改**。）

---

## 三、线程模型、换片语义与播控规则（写死不模糊）

1. **解码器线程独占**：`InkingVideoDecoder` 的所有方法（含 `Open`/`Close`/`Seek`/`Step`）**只在 Player 的 worker 线程执行**。包括 `_sourceBytes` 缓冲的写入/替换也只在 worker 循环里做——杜绝主线程释放字节时 worker 正在 `av_read_frame` 读的竞态。
   - 组件 `OpenBytes` / `SetAssetId` 只把新字节包（`vector<uint8_t>`）作为 pending 命令加锁放进 Player、递增请求代次并 `notify_all`；worker 醒来后在循环里执行：`decoder->Close()`（关旧）→ 关旧 `pcmSink` → `_sourceBytes = std::move(pendingBytes)` → `decoder->Open(_sourceBytes.data(), _sourceBytes.size(), err)`（开新）→ 按结果重建 `pcmSink`（有音轨且 PCM 流可用则 `Open(48000,2)`）→ 写回受锁状态（`opened/err/duration/w/h/hasAudio`），主线程通过查询函数读状态。
2. **Seek**：外部 `Seek(seconds)` 夹到 `[0, 时长]` 后加锁写 `_pendingSeekSeconds` 并 `notify_all`；worker 循环顶部执行 `decoder->Seek(t)`（内部 `avformat_seek_file` 会回调内存 AVIO 的 seek 函数跳 `pos`）、flush `avcodec_flush_buffers`、清帧队列与音频队列、递增 `_seekGeneration`。主线程只消费 `_seekGeneration` 之后的帧。
3. **`SetAssetId` 语义（对齐 `InkingImage::SetAssetId` 并写明边界）**：
   - 与 `_data.assetId` 相等：早退返回 false。
   - `assetId == 0`：清片——Player 停止并释放解码器、关 PCM 流、清当前帧，`_data.assetId=0`、清 `GetLastError()`，画面回 `GetColor()` 兜底色，返回 true。
   - 非 0：先同步调 `ReadVideoAssetBytes` 做资产检查与读字节（只在换片时读一次，非每帧）：**未注册 / 图集子图 / 读不出字节 → 拒绝切换、保留旧片旧状态**，写 `GetLastError()`、打 WARN，返回 false。字节合法 → 提交给 Player 异步换片，`_data.assetId = assetId`，清 `finished` 标记并按新 `autoplay` 设置决定自动播或暂停；若新片容器/解码器打不开，则 `IsOpened()==false`、画面退兜底色、`GetLastError()` 给解码原因（不自动回滚旧片）。
4. **播控与主时钟**：
   - `Play` / `Pause` / `Stop`（停并归零，恢复显式 `Play`）/ `SetLoop` / `SetVolume` / `SetMuted`。
   - `muted` 只把 `pcmSink.SetVolume(0)`，PCM 流照常跑继续当主时钟；**没有音轨或 PCM 流打不开**才退回本地 `steady_clock` 时钟。
   - 非循环 EOF 且队列排空：`IsFinished()=true`，`finished` 事件只发一次；finished 后再调 `Play()` 从头重播。`loop=true` 到 EOF 内部 seek(0) 循环，不发 `finished`。
   - 未打开 / 未编 FFmpeg 时所有播控调用都是安全空操作。析构：Player 析构置 `quit` + `notify_all` + `join`（worker 退出前在循环尾部自己 `decoder->Close()` 并 `pcmSink->Close()`）→ Player 释放 `_sourceBytes` → 组件析构先 `Unregister` 清理回调再 `destroyTextureNow()`。
5. **公开 API 一览**：
   - 播控：`Play` / `Pause` / `Stop` / `Seek(float)` / `SetAssetId(std::uint32_t)`（返回 `bool`）/ `SetLoop` / `SetVolume` / `SetMuted` / `SetFit(InkingImageFit)`。
   - 查询：`IsPlaying` / `IsFinished` / `IsOpened` / `IsAtEnd` / `HasAudioTrack` / `AssetExists()`（语义改为：“`assetId != 0` 且 `IsPlayableVideoAsset` 通过，即在资产表注册且非图集子图”，与 `IsOpened()` 分开：一个是资产在不在，一个是解码开没开成）/ `GetAssetId()` / `GetPositionSeconds` / `GetDurationSeconds` / `GetVideoWidth` / `GetVideoHeight` / `GetData` / `GetLastError`。
   - 观测：`GetDecodedFrameCount` / `GetPresentedFrameCount` / `GetDroppedFrameCount`。
   - 事件：`InkingEvent<> opened` / `InkingEvent<> finished`（均在 `onAnimationTick` 发）。

---

## 四、验收口径（先红后绿 + 严格门 + 解耦 grep 判据）

1. **双构建门**：`cmake -S . -B build -DCMAKE_PREFIX_PATH=$HOME/.local` 后，`inking` 与 `inking_strict` 全绿；新增公开头单头 `g++ -std=c++20 -I include -fsyntax-only` 零 SDL 通过。
2. **解耦硬判据（命令输出写进交付报告）**：
   - `grep -rl -E '#include <libav|#include <libsw' src include` → **仅** `src/video/InkingFFmpegDecoder.cpp`。
   - `grep -rl 'InkingAudio.h' src/video include/video` → **仅** `src/video/InkingMixerPcmSink.cpp`。
   - `grep -rl 'InkingAssetManager.h' src/video include/video` → **仅** `src/video/InkingVideoAssetSource.cpp`（若资产源 `.h` 也不引则只有这一行；`.h` 引了就只允许 `.h/.cpp` 且说明理由——目标口径是只 `.cpp` 引）。
   - `grep -rn -E 'ResolveAssetPath|SDL_IOFromFile|fopen' src/video include/video` → **为空**（组件与内核零文件路径 IO）。
   - `InkingVideoPlayer.cpp` 与 `InkingFFmpegDecoder.cpp` 中不出现 `InkingAssetManager` 与 `InkingAudio.h`。
   - `ldd build/libinking.so | grep -E 'libav(codec|format|util|swresample|swscale)'` 五库全在。
3. **纯逻辑内核探针（假解码器 + 假 PcmSink 注入 Player，不依赖 FFmpeg、不开窗）**：
   - 假时钟驱动：当前帧 pts 超前假 sink 位置时不换帧；假 sink 位置跳快后迟到帧被丢弃且 `dropped` 增加；`Seek(1.5)` 后旧代次帧不上屏；`Pause` 位置不动；`loop` 到 EOF 自动回 0；非循环 EOF 完成回调恒 1；连续构造析构 20 个 Player（假解码器 `Step` 带微小 sleep）全部在超时内干净退出不卡 `join`；连续投递多份 `OpenBytes` 换片只保留最新一份且旧字节安全释放。
4. **真 FFmpeg + 真实资产表端到端探针**（全程通过 `assetId` 驱动）：
   ```bash
   ffmpeg -y -f lavfi -i testsrc2=size=320x240:rate=30:duration=4 -f lavfi -i sine=frequency=440:sample_rate=48000:duration=4 -c:v mpeg4 -q:v 3 -pix_fmt yuv420p -c:a aac -shortest /tmp/ink_av_test.mp4
   ffmpeg -y -f lavfi -i testsrc2=size=320x240:rate=30:duration=2 -an -c:v mpeg4 -pix_fmt yuv420p /tmp/ink_vonly_test.mp4
   ```
   - 探针把两片用 `InkingAssetManager::Instance().RegisterAsset` 注册为测试 id（如 `900301` → `"probe_av.mp4"`、`900302` → `"probe_vonly.mp4"`、坏文本片 `900303` → `"probe_bad.mp4"`、子图 `900304` 的 `atlasAssetId = 900301`）。用公开诊断口 `ResolveAssetPath(id)` 拿落盘目标路径、`create_directories` 后把 `/tmp` 对应文件复制进去（坏片写一个普通 `.txt` 内容改名 mp4）。
   - 构造 `InkingVideoData` 分别填这些 `assetId`：
     - `900301`：驱动帧循环等 opened 后断言 `IsOpened()`、`GetVideoWidth()==320`、`GetVideoHeight()==240`、时长 `[3.8, 4.2]`、`HasAudioTrack()`；播放 1.5s `GetPresentedFrameCount() > 10`、位置前进；`Seek(2.5)` 后稳定位置在 `2.5 ± 0.15`（**此条同时验证自定义内存 AVIO 的 seek 回调真的生效**）；`SetAssetId(900301)` 相同值返回 false。
     - `900302`（无音轨）：`HasAudioTrack()==false`，按真实时钟推进至非循环 `finished` 事件恰发一次。
     - `0`、`999999`（未注册）、`900304`（图集子图）：构造或 `SetAssetId` 不崩；`999999` 与 `900304` 在已有旧片时调用 `SetAssetId` 返回 false 且**旧片继续播（`GetAssetId()` 未变）**；`AssetExists()` 对这三者均为 false。
     - `900303`（伪 mp4 坏内容）：资产检查通过（`AssetExists()==true`）但 `IsOpened()==false`、`GetLastError()` 非空、画面画兜底色不崩。
5. **组件渲染与纹理账本探针**：
   - `inking_detail::TextureCacheStatsSnapshot().textureBytes`：视频首帧上屏纹理建立后增加 `320*240*4`，析构后精确回落基线。
   - **渲染器先死探针**：让视频组件比 renderer 活得久——先 `InkingWindow::Close()`（触发 `NotifyRendererDestroying`），再析构视频组件，无二次释放崩溃、账本回基线；`RenderToPicture` 跨 renderer 切后画面正常、无跨渲染器纹理报错。
6. **规范与回归**：`grep -rn -E '/\*|///' include/video src/video include/dataStruct/InkingVideoData.h` 为空；新文件均 `<600` 行（`InkingFFmpegDecoder.cpp` <480）。回归 `/tmp` 已有按钮/图片探针。

独立提交（`git add` 只加本任务目标文件，禁 `add -A`）。交付报告附：文件与行数表、解耦 grep 输出、`ldd` 五行库、三类探针结果摘要。
