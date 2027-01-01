#pragma once

// 一张图片外观的字节视图：不拥有数据，只是指向一段内存的只读窗口

#include <cstddef>
#include <cstdint>
#include <string>

struct InkingImageBytes {
    const std::uint8_t* data = nullptr;
    std::size_t size = 0;
    // 配置里写的那个路径，只用来做缓存键与日志：同一文件被多处引用时共用一张纹理
    std::string name;

    bool Empty() const noexcept { return data == nullptr || size == 0; }
};
