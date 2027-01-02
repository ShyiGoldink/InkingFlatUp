#pragma once

#include <SDL3/SDL.h>

#include <functional>

namespace inking_detail {

// "渲染器要销毁了"的清理回调：SDL3 销毁渲染器会连带销毁它名下全部纹理
using RendererCleanupCallback = std::function<void(SDL_Renderer*)>;

// 登记清理回调（键用调用方身份指针，通常 this）；只许 .cpp 引本头
void RegisterRendererCleanup(const void* key, RendererCleanupCallback callback);

// 注销；析构前必须调，防止回调打在已析构对象上
void UnregisterRendererCleanup(const void* key);

// 渲染器销毁前逐个通知（快照后锁外回调，回调里可安全 Unregister 自己）
void NotifyRendererDestroying(SDL_Renderer* renderer);

}  // namespace inking_detail
