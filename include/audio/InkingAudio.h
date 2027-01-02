#pragma once

// 音频层：BGM / SE / Voice 三通道 + 交叉淡入淡出 + 三级音量（主 × 通道 × 单笔）+ 外部 PCM 流；后端 SDL3_mixer；资源一律 assetId 走 InkingAssetManager（须已注册且为独立文件资源、非图集子图；0 或 InkingInvalidSound 无效），后端不可用时全部函数安全空转

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

using InkingSoundId = std::uint32_t;
inline constexpr InkingSoundId InkingInvalidSound = 0u;

// 加载模式：Auto 按时长挑（超过阈值走流式）/ InMemory 整段解码进内存 / Streaming 边播边解
enum class InkingAudioLoadMode : std::uint8_t { Auto, InMemory, Streaming };

// Auto 的分界线：长于这个秒数走流式
inline constexpr float InkingStreamingThresholdSeconds = 10.0f;

// 播放通道：只用来分组调音量（BGM 一路、SE 一路、Voice 一路收语音与外部 PCM 流）
enum class InkingAudioChannel : std::uint8_t { Bgm = 0, Se = 1, Voice = 2 };

inline constexpr int InkingAudioChannelCount = 3;

// 一个句柄的加载状态
enum class InkingAudioLoadState : std::uint8_t { None, Loading, Ready, Failed };

// 音频层的观察口（自检与调试用）
struct InkingAudioStats {
    bool ready = false;
    std::uint32_t decoderCount = 0;
    std::uint64_t loads = 0;
    std::uint64_t loadFailures = 0;
    std::uint32_t loadsPending = 0;
    std::uint64_t loadsCompleted = 0;
    std::uint64_t decodeMicrosTotal = 0;
    std::uint32_t soundsResident = 0;
    std::uint32_t tracksActive = 0;
    std::uint64_t voicesStarted = 0;
    float masterVolume = 1.0f;
};

// 打开音频设备与混音器；可重复调（幂等），失败（无声卡 / 后端缺失）返回 false 且不打断调用方
bool InkingAudioInit();

// 关掉并释放全部已加载的声音；幂等；之后再 Init 可以重来
void InkingAudioShutdown();

bool InkingAudioReady();

InkingAudioStats InkingAudioStatsSnapshot();

// 后端第 index 个解码器名字（越界返回空串）
std::string InkingAudioDecoderName(int index);

// 从已注册资产加载（同步，阻塞到解码完）；缓存键只看 assetId，同 id 不论 mode 都命中同一句柄
InkingSoundId InkingAudioLoad(std::uint32_t assetId,
                  InkingAudioLoadMode mode = InkingAudioLoadMode::Auto);

// 异步加载：立刻返回句柄（状态 Loading），解码在后台任务做，完成那一帧变 Ready
InkingSoundId InkingAudioLoadAsync(std::uint32_t assetId,
                       InkingAudioLoadMode mode = InkingAudioLoadMode::Auto);

// 从内存字节加载（同步）；字节由音频层复制持有，缓存键 = "mem:" + name，与 assetId 空间互不相撞
InkingSoundId InkingAudioLoadFromMemory(const void* data, std::size_t size,
                            const std::string& name);

// 批量预加载（等价对每个 assetId 调一次 InkingAudioLoadAsync）
void InkingAudioPreload(const std::vector<std::uint32_t>& assetIds);

// 句柄的加载状态
InkingAudioLoadState InkingAudioLoadStateOf(InkingSoundId id);

// 能播了吗（Ready）
bool InkingAudioIsReady(InkingSoundId id);

// 时长（秒）；未知 / 流式未知长度 / 无效句柄返回 0
float InkingAudioDurationSeconds(InkingSoundId id);

// BGM：同一时刻一条，换歌 = 旧的淡出（备用轨道续响）+ 新的淡入，两条轨道同时存在
void InkingAudioPlayBgm(InkingSoundId sound, float fadeInSeconds = 0.0f,
                  float volume = 1.0f);

// 异步版：句柄未就绪时记住请求，Ready 那一帧自动起播（迟到的场景音乐要补上）
void InkingAudioPlayBgmAsync(InkingSoundId sound, float fadeInSeconds = 0.0f,
                       float volume = 1.0f);

// 停止 BGM（fadeOutSeconds 内降到 0 再释放轨道；连未起播的待播请求一起撤）
void InkingAudioStopBgm(float fadeOutSeconds = 0.0f);

void InkingAudioPauseBgm();
void InkingAudioResumeBgm();
bool InkingAudioIsBgmPlaying();
bool InkingAudioIsBgmPaused();

// BGM 当前实际增益（通道音量与淡入淡出都算入，不含主音量）
float InkingAudioBgmVolume();

// BGM 已播位置（秒）
float InkingAudioBgmPositionSeconds();

// SE：一次性可叠加（16 路池，满抢最旧）；句柄未就绪就丢弃（迟到的音效不如不响）
void InkingAudioPlaySe(InkingSoundId sound, float volume = 1.0f);

// 与 PlaySe 同一入口（未就绪丢弃），存在只为读起来清楚
void InkingAudioPlaySeAsync(InkingSoundId sound, float volume = 1.0f);

// 当前在响的 SE 条数
std::uint32_t InkingAudioActiveSeCount();

// Voice：一句话一条、新的打断旧的、播完自动停；未就绪丢请求（要等就绪用 Async 版）
void InkingAudioPlayVoice(InkingSoundId sound, float volume = 1.0f);

// 异步版：先停上一句，未就绪记住请求等 Ready 起播，后一次覆盖前一次待播
void InkingAudioPlayVoiceAsync(InkingSoundId sound, float volume = 1.0f);

// 停掉当前语音并撤掉待播请求；幂等
void InkingAudioStopVoice();

bool InkingAudioIsVoicePlaying();

// 当前语音已播位置（秒）；没在响返回 0
float InkingAudioVoicePositionSeconds();

// 语音实际增益（通道音量与单笔都算入，不含主音量）
float InkingAudioVoiceVolume();

// 音量三级相乘：主 × 通道 × 单笔
void InkingAudioSetMasterVolume(float volume);
float InkingAudioMasterVolume();
void InkingAudioSetChannelVolume(InkingAudioChannel channel, float volume);
float InkingAudioChannelVolume(InkingAudioChannel channel);

// 外部 PCM 流：视频音轨等边解边给的 PCM 走它，音量 / 暂停 / 位置全归音频层；格式固定 S16 交错；全部主线程调
using InkingPcmStreamId = std::uint32_t;
inline constexpr InkingPcmStreamId InkingInvalidPcmStream = 0u;

// 开一条 PCM 流轨道（sampleRate / channels 为源格式，SDL 自动转设备格式）；后端不可用 / 参数非法 / 池满返回 InkingInvalidPcmStream
InkingPcmStreamId InkingAudioOpenPcmStream(int sampleRate, int channels);

// 推一段 PCM；返回没吃下的字节数（0 = 全吃下，>0 = 缓冲满，等 WantsData 再推——解码侧的背压）
std::size_t InkingAudioPushPcm(InkingPcmStreamId stream, const void* data,
                         std::size_t bytes);

// 现在还想不想要数据（排队量低于水位）
bool InkingAudioPcmStreamWantsData(InkingPcmStreamId stream);

// 播放 / 暂停；暂停时位置冻住
void InkingAudioSetPcmStreamPlaying(InkingPcmStreamId stream, bool playing);

// 已播位置（秒）——音画同步主时钟；无效句柄返回 0
float InkingAudioPcmStreamPositionSeconds(InkingPcmStreamId stream);

// 这一笔的音量（再乘 Voice 通道与主音量）
void InkingAudioSetPcmStreamVolume(InkingPcmStreamId stream, float volume);
float InkingAudioPcmStreamVolume(InkingPcmStreamId stream);

// 关掉一条流；幂等
void InkingAudioClosePcmStream(InkingPcmStreamId stream);

// 现在开着几条流（观测口）
std::uint32_t InkingAudioPcmStreamCount();

// 每帧推进：淡入淡出、消费异步结果、SE 回收、等就绪请求起播；由窗口帧循环调，deltaSeconds 用真实流逝时间
void InkingAudioTick(float deltaSeconds);
