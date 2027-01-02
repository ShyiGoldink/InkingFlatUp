#pragma once

#include <component/InkingComponent.h>
#include <dataStruct/InkingVideoData.h>
#include <event/InkingEvent.h>

#include <cstdint>
#include <memory>
#include <string>

class InkingVideoPlayer;
struct InkingVideoRenderState;

// 矩形视频组件：assetId 指向的视频按 fit 画进组件矩形，音轨走 Voice 通道的 PCM 流
//
// assetId=0 或还没解出画面时画兜底色（GetColor()）；未注册 / 图集子图拒绝换片并保留旧片；
// 没启用 FFmpeg 的构建里所有播控都是安全空转（IsOpened 恒 false，不假装在播）
class InkingVideo : public InkingComponent {
public:
    InkingVideo(InkingWidget* parent, const InkingVideoData& data);
    ~InkingVideo() override;

    InkingVideo(const InkingVideo&) = delete;
    InkingVideo& operator=(const InkingVideo&) = delete;

    // 打开成功（解码器起来了）后发一次
    InkingEvent<> opened;
    // 非循环播放到结尾且队列排空后发一次
    InkingEvent<> finished;

    const InkingVideoData& GetData() const noexcept { return _data; }
    std::uint32_t GetAssetId() const noexcept { return _data.assetId; }
    InkingImageFit GetFit() const noexcept { return _data.fit; }

    // 换片：相等返回 false；0 = 清片退兜底色；未注册 / 图集子图 / 读不出字节拒绝并保留旧片
    bool SetAssetId(std::uint32_t assetId);
    // 换适配模式：相等返回 false
    bool SetFit(InkingImageFit fit) noexcept;
    bool SetLoop(bool loop);
    void Play();
    void Pause();
    void Stop();
    // seek 到某秒（夹到 [0, 时长]）；未打开时空操作
    void Seek(float seconds);
    void SetVolume(float volume);
    void SetMuted(bool muted);

    bool IsPlaying() const;
    bool IsFinished() const;
    bool IsOpened() const;
    bool IsAtEnd() const;
    bool HasAudioTrack() const;
    // 资产在不在（assetId != 0 且已注册且非图集子图）；与 IsOpened（解码开没开成）分开
    bool AssetExists() const;
    float GetPositionSeconds() const;
    float GetDurationSeconds() const;
    int GetVideoWidth() const;
    int GetVideoHeight() const;
    std::string GetLastError() const;
    std::uint32_t GetDecodedFrameCount() const;
    std::uint32_t GetPresentedFrameCount() const;
    std::uint32_t GetDroppedFrameCount() const;

    InkingLayoutItemMode GetLayoutItemMode() const noexcept override {
        return _data.layoutItemMode;
    }
    // 视频是画面实体：落在组件矩形内就算命中
    bool HitTest(float worldX, float worldY) const override;

protected:
    void onAnimationTick(float deltaSeconds) override;
    void onRender(float pixelX, float pixelY) const override;

private:
    InkingVideoData _data;
    std::unique_ptr<InkingVideoPlayer> _player;
    std::unique_ptr<InkingVideoRenderState> _render;
    std::string _lastError;
};
