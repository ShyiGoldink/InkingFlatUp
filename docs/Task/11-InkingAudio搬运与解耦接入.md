# 任务书 11：InkingAudio 搬运与解耦接入（批 A，统一走 InkingAssetManager）

- 制定日期：2027-01-02（15:10 修订：资源加载统一走 `InkingAssetManager` 的 `assetId`）
- 适用分支：`dev001`（不 push，不往 `main` 同步）
- 前置拍板：
  1. 音频走**方案 A（整份搬 `InkingAudio` 并拆文件）**，BGM / SE（音效）/ Voice（语音）接口、轨道、音量通道各自独立；模块彻底解耦。
  2. **所有资源统一从 `InkingAssetManager` 要**：业务接口传 `assetId`，内部通过公开的 `GetAssetEntry` + `ReadAssetData(assetId)` 拿字节，**禁止各自拼路径或 `fopen`/`SDL_IOFromFile` 读资源**。
- 素材来源：`~/InkingUIKit/include/audio/InkingAudio.h`、`~/InkingUIKit/src/audio/InkingAudio.cpp`。
- 下一任务：`docs/Task/12-InkingVideo矩形视频组件.md`（视频只依赖本任务 PCM 流公开接口与桥接层，本任务**严禁**出现任何 video 头/符号）。

---

## 一、已核实的现状（别凭旧记忆写）

1. **`InkingAssetManager` 完全不用改代码**（接口全现成）：
   - `include/asset/InkingAssetManager.h` 公开：`GetAssetEntry(id, InkingAssetEntry& out)`（`entry.atlasAssetId != 0` 表示图集子图、仅作逻辑名，不能当独立音频文件读）、`ReadAssetData(id)`（返回完整文件字节 `vector<uint8_t>`，内部 `OpenAsset` 已处理子图拒绝、查表加锁、文件 IO 在锁外，**可从异步 worker 线程调用**；注释明确“若以后做资产解密在此统一处理”）。
   - 框架现状已核实：整个 `src/` 读资源的 `SDL_IOFromFile(..., "rb")` 只在 `InkingAssetManager.cpp` 一处；图片走 `InkingImageAsset`、字体走 `ReadAssetData` 字节 + 内存流，统一是 `assetId` 口径。
   - 音频/视频资源怎么进表：在 `src/asset/MyAssetLibrary.cpp`（`RegisterMyAssets`）或 Golden 生成表 `InkingAssetLibrary.cpp` 里 `RegisterAsset({id, "相对资源根的文件名如 audio/click.wav", "备注"})` 登记（id 避开已锁定的 1 图标、2 默认字体）。
2. **CMake 不用改链接，也不用加宏**：
   - 根 `CMakeLists.txt` 已 `find_package(SDL3_mixer CONFIG REQUIRED)` 并 `PUBLIC` 链接 `SDL3_mixer::SDL3_mixer`（3.2.6，Track API）。
   - **新仓不定义 `INK_HAS_SDL3_MIXER` 宏**（新仓四件套 SDL 库全 REQUIRED，只有 FFmpeg 有 `INK_HAS_FFMPEG`）。
   - **红线**：旧 `InkingAudio.cpp` 有 `#if defined(INK_HAS_SDL3_MIXER)` 的 `#if / #else 空壳 / #endif` 结构，直接复制会整份编进 `#else` 无声空壳且能编过！**搬运时全部删掉该宏分支，只保留 mixer 真实实现。**
3. **SDL3_mixer 内存/流式加载接口已核实**（`~/.local/include/SDL3_mixer/SDL_mixer.h`）：
   - `MIX_LoadAudioNoCopy(mixer, data, size, free_when_done=false)` 存在：零拷贝引用内存，**调用方持有的字节缓冲必须活到 `MIX_DestroyAudio` 之后**。
   - `MIX_LoadAudio_IO(mixer, io, predecode, closeio)` 存在：文档标注 `threadsafety: safe to call from any thread`；`closeio=true` 的语义是“函数返回前（无论成败）就关 io”。**为避免流式档提前关流的歧义，本任务统一传 `closeio=false`，由音频层自己管 `io` 生命周期。**
4. **Window 已留回补点**（`src/window/InkingWindow.cpp`）：
   - `Open(...)`（约 1309 行起）：窗口与 renderer 打开成功后调 `InkingAudioInit()`（忽略返回值：无声卡/打开失败返回 false 时，音频函数全部安全空转，**不得让窗口打不开**）。
   - `stepFrame()` 第 769 行：`// 回补点(音频)` 处调 `InkingAudioTick(static_cast<float>(deltaSeconds))`（变量名就是 `deltaSeconds`），放在 `drawFrame` 之前。
   - `Close()` 第 1457 行：`// 回补点(音频)` 处、**渲染器销毁之前**调 `InkingAudioShutdown()`。
5. **旧音频层本身零反向依赖**：不 include `InkingWindow.h`，只单向被 Window 调用。旧 `InkingAudio.h` 只 include `<cstddef> <cstdint> <string> <vector>`。

---

## 二、解耦与文件组织（行数红线：单文件尽量 <400，绝不超 600）

### 1. 公开头 `include/audio/InkingAudio.h`（1 个）
- 公开 API 名字沿用旧版（`PlayBgm`/`PlaySe`/`PlayVoice`/通道音量/PCM 流等），**只把“文件路径加载入口”改成 `assetId` 入口**：
  - `InkingSoundId InkingAudioLoad(std::uint32_t assetId, InkingAudioLoadMode mode = InkingAudioLoadMode::Auto);`
  - `InkingAudioLoadAsync(std::uint32_t assetId, InkingAudioLoadMode mode = InkingAudioLoadMode::Auto);`（返回 `InkingSoundId`）
  - `void InkingAudioPreload(const std::vector<std::uint32_t>& assetIds);`（参数从 `vector<string>` 改为 `vector<uint32_t>`）
  - `InkingAudioLoadFromMemory(const void* data, std::size_t size, const std::string& name)` 保留（内存字节直传的特殊口，与 assetId 缓存命名空间分开）。
- **公开头只 include 标准库**（禁 `<SDL3/...>`、`<SDL3_mixer/...>`，也**禁 include `<asset/InkingAssetManager.h>`**——参数就是 `uint32_t`，编译消费者不需要知道资产类）。
- 注释按 `docs/Task/00-总览与通用约定.md` 第 2 节压成单行 `//` 或无注释（禁 `/** */`、禁连续两行 `//`）。一行注释写明：`assetId` 必须在 `InkingAssetManager` 注册且为独立文件资源（非图集子图），`0` / `InkingInvalidSound` 为无效。

### 2. 内部头 `src/audio/InkingAudioState.h`（只住 `src/`）
- 放 `Sound`、`SeVoice`、`FadingBgm`、`PcmStream`、`AudioState` 结构体、`AudioState& AudioStateInstance();` 声明及跨文件共享内部函数声明。
- **资源持有与销毁顺序（内存泄漏/悬垂读取红线）**：`Sound` 扩展持有一个统一的载荷结构 `AudioPayload`（内部头定义），含四件东西：
  - `MIX_Audio* audio = nullptr;`
  - `std::vector<std::uint8_t> ownedBytes;`（压缩源字节，`MIX_LoadAudioNoCopy` 或内存流引用它）
  - `SDL_IOStream* memStream = nullptr;`（仅流式档创建的内存 IO 流，前向声明 `struct SDL_IOStream;`）
  - `float durationSeconds = 0.0f; bool streaming = false;`
  - 统一销毁函数 `DestroyAudioPayload(AudioPayload& p)`：**先 `if (p.audio) MIX_DestroyAudio(p.audio); p.audio=nullptr;` → 再 `if (p.memStream) SDL_CloseIO(p.memStream); p.memStream=nullptr;` → 最后 `p.ownedBytes.clear()/shrink`（或自然析构）**。**顺序绝不能反**（先关流或先释放字节会让 mixer 读悬垂内存）。
  - `Sound` 内嵌 `AudioPayload payload`（替代旧散落的 `sound.audio` 字段；若保留 `sound.audio` 别名易不一致，统一走 `sound.payload.audio`，拆文件时全部引用同步改）。异步完成结构 `AudioState::Completed` 直接内嵌 `AudioPayload payload`（move 移动），`generation` 失效丢弃时**必须调同一个 `DestroyAudioPayload`**，杜绝异常分支漏关流。
- 缓存键规则：资产加载用字符串键 `"asset:" + std::to_string(assetId)`（或按 `assetId` 单独哈希映射），`LoadFromMemory` 用 `"mem:" + name`，互不撞键；同键只解码一次返回同一个 `InkingSoundId`。日志可读名取 `entry.name`（拿不到就用 `"asset#<id>"`）。

### 3. 资产字节桥接文件（`src/audio/` 下唯一认识 `InkingAssetManager` 的文件）
- 新建 `src/audio/InkingAudioAssetSource.cpp`（声明放 `InkingAudioState.h`，目标 ~60 行）：
  - 内部函数 `bool ReadAudioAsset(std::uint32_t assetId, std::vector<std::uint8_t>& outBytes, std::string& outDisplayName, std::string& outError)`：
    1. `assetId == 0` → 填原因返回 false；
    2. `InkingAssetManager::Instance().GetAssetEntry(assetId, entry)`：未找到 → “资产未注册”返回 false；`entry.atlasAssetId != 0` → “图集子图不能作为独立音频资源”返回 false；`entry.name` 为空 → 拒绝。
    3. `InkingAssetManager::Instance().ReadAssetData(assetId)`：空 vector → “资产读取失败或空文件”返回 false；成功填 `outBytes`、`outDisplayName = entry.name` 返回 true。
- **硬解耦边界**：`src/audio/` 下其余任何 `.cpp` / `.h`（包括 `InkingAudioLoad.cpp`）都不 include `<asset/InkingAssetManager.h>`，只调上面的 `ReadAudioAsset` 拿纯字节；`InkingAudio` 源码里**禁止出现 `ResolveAssetPath`**。

### 4. 加载与播放实现（4 个 cpp + 上述 1 个资产桥接 cpp，GLOB 自动收）

| 文件 | 装什么 | 独占依赖 |
|---|---|---|
| `InkingAudioCore.cpp` | 状态单例（泄漏堆对象）、`Init`/`Shutdown`/`Ready`/`StatsSnapshot`/`DecoderName`、`Tick`（淡入淡出、SE/Voice 回收、异步完成 `done` 队列 drain 与 generation 守卫、`waiting` 请求投递限流）、主/通道音量、`DestroyAudioPayload` 定义与统一清理。Shutdown 清理所有 `Sound` 时先对全部 `payload` 调 `DestroyAudioPayload` 再清空容器。 | SDL3_mixer 设备与混音器生命周期 |
| `InkingAudioLoad.cpp` | `InkingAudioLoad(assetId, mode)` / `LoadAsync(assetId, mode)` / `LoadFromMemory` / `Preload(assetIds)` / `LoadStateOf` / `IsReady` / `DurationSeconds` + 内部 `QueueDecode` / `ShouldPredecode`。**加载时先调 `ReadAudioAsset` 拿字节**，再按模式构造 `AudioPayload`： | 独占 `InkingTaskQueue`（`instance().addTask`）；`doneMutex` |
| `InkingAudioChannels.cpp` | BGM（`bgmTrack` + `fading.track` 交叉淡入淡出单轨，归 `Bgm` 音量）/ SE（16 路 `seVoices` 并发音效池 `kSeTrackCount=16`，归 `Se` 音量）/ Voice（独立单轨，归 `Voice` 音量）三块分块，公开接口不混用。异步入口复用 `InkingAudioLoadAsync` 等公开函数。 | 不 include 资产头与 `TaskQueue.h` |
| `InkingAudioPcmStream.cpp` | PCM 流 9 函数（`OpenPcmStream` / `PushPcm` / `WantsData` / `SetPlaying` / `PositionSeconds` / `SetVolume` / `Volume` / `ClosePcmStream` / `Count`）。**独立 4 条流池（`kPcmStreamCount=4`），轨道增益 = `Voice` 通道音量 × 流音量**（主音量作用全局 mixer），照旧保留。Close 顺序：先 `MIX_SetTrackAudioStream(track, nullptr)` → `MIX_StopTrack` → `SDL_DestroyAudioStream` → 槽位清零。 | `SDL_AudioStream` + `MIX_SetTrackAudioStream` |
| `InkingAudioAssetSource.cpp` | 见上节（`ReadAudioAsset` 唯一实现）。 | **唯一 include `<asset/InkingAssetManager.h>` 的音频文件** |

**`LoadAudioPayload` 两种模式（同步与异步 worker 共用同一个内部函数，输入为纯字节 + mode）**：
- `mode == InMemory`，或 `Auto` 按时长阈值（`InkingStreamingThresholdSeconds=10s`，可先小预读或沿用旧按时长判断逻辑）判为非流式：把字节 move 进 `payload.ownedBytes`，调 `MIX_LoadAudioNoCopy(mixer, payload.ownedBytes.data(), payload.ownedBytes.size(), false)`，`payload.streaming=false`。成功后整个 `AudioPayload` move 进 `Sound` / `Completed`（`vector` move 不搬底层堆指针，零拷贝地址不变）。
- `Streaming`（或 `Auto` 判为长音频）：字节 move 进 `payload.ownedBytes`，建 `payload.memStream = SDL_IOFromConstMem(payload.ownedBytes.data(), payload.ownedBytes.size())`（注意 `SDL_IOFromConstMem` 尺寸参数是 `size_t`，按头文件实参类型写避免 `-Wconversion`），调 `MIX_LoadAudio_IO(mixer, payload.memStream, /*predecode=*/false, /*closeio=*/false)`，`payload.streaming=true`。任何一步失败：用 `DestroyAudioPayload` 清理已建好的部分并返回失败。

### 5. 代码规范硬约束（验收必查）
- 公开头零 SDL/mixer/资产头 include。
- `<detail/InkLog.h>` 删掉：旧代码里的 `INK_LOG_WARN("Audio", ...)` / `INK_LOG_ERROR(...)` 全部替换为内部 `LogWarn`/`LogError` 小函数（`std::fprintf(stderr, "[InkingAudio] ...\n")`），**源码中不得残留 `INK_LOG_`**。
- 禁连续两行 `//`，禁 `/* ... */`、`/** ... */`；`.cpp` 除少数特别困难点（泄漏 `state` 原因、`MIX_GetTrackPlaybackPosition` 返回采样帧、`MIX_DestroyAudio` 必须先于关流/释放字节）各留一行短注释外不写注释。
- 未使用形参不写名字；清干净 C 风格强转与 shadow 变量以过 `inking_strict`。

---

## 三、验收口径（先红后绿探针 + 严格门）

1. **编译门**：重新 configure 后 `inking` 与 `inking_strict` 全绿；公开头单头 `g++ -std=c++20 -I include -fsyntax-only` 通过。
2. **解耦 grep 判据（输出写进报告）**：
   - `grep -rl 'InkingAssetManager.h' src/audio` **只输出** `src/audio/InkingAudioAssetSource.cpp`（内部头若写声明只用标准库类型，不引资产头）。
   - `grep -rn -E 'ResolveAssetPath|SDL_IOFromFile|fopen|InkLog|INK_LOG_|INK_HAS_SDL3_MIXER' include/audio src/audio` 输出为空（代码内无 `INK_HAS_SDL3_MIXER` 分支）。
   - `nm -C build/libinking.so | grep -i video` 无音频耦合到 video 的符号；`readelf -d build/libinking.so` 含 `libSDL3_mixer`。
3. **无窗口纯 API 探针**（`/tmp/ink_audio_probe.cpp`）：
   - 准备测试资产：用 `/usr/bin/ffmpeg` 生成 `/tmp/test_tone.wav`（`-f lavfi -i sine=frequency=440:sample_rate=48000:duration=1`）。测试探针向 `InkingAssetManager::Instance().RegisterAsset({900101, "probe_tone.wav", "音频探针"})` 注册；为了把文件摆进资产目录，探针用公开的诊断接口 `ResolveAssetPath(900101)` 取目标绝对路径，`std::filesystem::create_directories(parent)` 后把 `/tmp/test_tone.wav` 复制过去（**仅此测试摆文件步骤用路径**，被测音频代码走 `ReadAssetData` 字节）。再注册 `900102` 为图集子图（`atlasAssetId = 900101`）。
   - 未 Init 调全套函数安全空转；`Load(0)` / `Load(999999)`（未注册）/ `Load(900102)`（图集子图）均返回 `InkingInvalidSound`（0）不崩。
   - `SDL_AUDIODRIVER=dummy` 下 `InkingAudioInit()` true 且幂等：`InkingAudioLoad(900101)` 返回非 0 `id1` 且 `IsReady(id1)`；再次 `Load(900101)` 返回同一个 `id1`；`Load(900101, InkingAudioLoadMode::Streaming)` 也返回同一个 `id1`（口径写死：**同 assetId 不管 mode 都命中同一已加载缓存**，缓存键只看 assetId，避免同一资源解两份）。
   - 流式路径专项：另注册 `900103` 指向同一 wav 内容（不同资产 id 以绕开缓存），`InkingAudioLoad(900103, InkingAudioLoadMode::Streaming)` 必须返回非 0（覆盖 `SDL_IOFromConstMem` + `MIX_LoadAudio_IO(predecode=false)` 分支），`PlayBgm` / `StopBgm` 正常；`LoadAsync(900104)`（再注册一个）返回即时非 0 Loading 句柄，轮询 `Tick` 3 秒内变 Ready（或如实记录 `TaskQueue` 调度结果）。最后 `Shutdown()` 对含流式 `memStream` 的 `Sound` 执行无崩溃无泄漏，二次 `Shutdown` 幂等，`Init` 可重来。
   - PCM 流探针照旧：`OpenPcmStream(48000, 2)` 非 0、推 0.5s 静音验证背压、`ClosePcmStream` 后幂等安全（位置时钟在 dummy 驱动下的实测表现如实写入报告）。
4. **Window 集成回归**：窗口 `Open` → 帧循环 → `Close()` 重复两轮，`InkingAudioReady()` 关窗后归 false，无崩溃。
5. **规范与行数**：`grep -rn -E '/\*|///' include/audio src/audio` 为空；所有新文件 `<600` 行。

交付汇报须带：文件清单与行数、上述解耦 grep 输出、`ldd/readelf` 结果、探针全绿结果。独立提交，`git add` 只加目标文件（禁 `add -A`）。
