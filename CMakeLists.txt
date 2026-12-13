cmake_minimum_required(VERSION 3.20)

project(InkingFlatUp
    VERSION 0.1.0
    DESCRIPTION "Inking 前端（扁平化重构）"
    LANGUAGES CXX)

# ---------------------------------------------------------------------------
# 产物目录：可执行与动态库落 build/<配置>/bin，静态库落 build/<配置>/lib
#
# `CMAKE_BINARY_DIR` 由调用方决定（本仓库用 CMakePresets.json 定成
# build/<平台>-<配置>，见下），这里只管"进了构建树之后往哪放"。
#
# 为什么不直接把二进制丢在构建目录根：Windows 下 exe 按"自身目录 → PATH"
# 找依赖 DLL，exe 在 bin 而 DLL 在根目录时会一启动就静默退出（无输出、读不到
# 退出码），看着像"程序根本没跑"。同目录即免掉每次拷贝。
# ---------------------------------------------------------------------------
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")

# 给 clangd / IDE 用；文件落在构建目录内，已在 .gitignore 里
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# ---------------------------------------------------------------------------
# 语言与默认构建类型
# ---------------------------------------------------------------------------
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "构建类型" FORCE)
endif()

# ---------------------------------------------------------------------------
# 目标：动态库 `inking`（沿用 InkingUIKit 的终局形态与别名）
#
# 目标名与别名保持 `inking` / `inking::inking`，是为了"从 InkingUIKit 逐步搬运"
# 这条线不断：后续搬进来的示例、测试、下游工程里的
# `target_link_libraries(x inking::inking)` 一行都不用改。
# 若将来两个库需要在同一棵构建树里共存，把这里改成 `inking_flatup` 即可，
# 别名同步改，其余不用动。
# ---------------------------------------------------------------------------
file(GLOB_RECURSE INK_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp")

# 源列表为空时 add_library 会直接报错（"no sources given"），而现在这一步
# 仓库里还是纯头文件阶段（src/ 只有空目录）。这里生成一个空翻译单元兜底，
# 让构建系统本身可用、可被 CI 验证——它不含任何逻辑，搬进来第一个 .cpp 时
# 自动失效（GLOB 会先拿到真源，这个占位不再追加）。
if(NOT INK_SOURCES)
    message(STATUS "src/ 暂无 .cpp：用占位翻译单元维持库目标（纯头阶段）")
    file(WRITE "${CMAKE_BINARY_DIR}/inkflat_placeholder.cpp"
         "// 占位翻译单元：src/ 出现第一个 .cpp 后自动失效。\n")
    list(APPEND INK_SOURCES "${CMAKE_BINARY_DIR}/inkflat_placeholder.cpp")
endif()

add_library(inking SHARED ${INK_SOURCES})
add_library(inking::inking ALIAS inking)

target_include_directories(inking
    PUBLIC
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
        "$<INSTALL_INTERFACE:include>")

set_target_properties(inking PROPERTIES
    WINDOWS_EXPORT_ALL_SYMBOLS ON
    OUTPUT_NAME "inking")

# ---------------------------------------------------------------------------
# 按平台走不同配置
#
# 一条判据：**这台机器上编译器是谁**，而不是"谁在跑 CMake"。
# Windows 上同时存在 MSVC 与 MinGW/MSYS2(UCRT64) 两套，它们对同一句 C++ 的
# 告警与扩展容忍度不同；Linux 与 macOS 共用 GCC/Clang 那一套但产物后缀不同。
#
# 主目标**不带 -Werror**：日常构建不该被一个新编译器版本新增的告警拦住，
# 严格那条线交给下面的 `inking_strict`。
# ---------------------------------------------------------------------------
if(MSVC)
    # /utf-8 必须有：源码注释与字符串是中文，MSVC 默认按本地代码页读，
    # 缺了这个开关轻则乱码、重则把字符串字面量截断成语法错误。
    # /permissive- 关掉 MSVC 的宽松扩展，让它离标准行为近一点。
    target_compile_options(inking PRIVATE /W4 /permissive- /utf-8)
    target_compile_definitions(inking PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
elseif(MINGW)
    # MSYS2 / UCRT64 是当前唯一验证过的 Windows 工具链。
    target_compile_options(inking PRIVATE
        -Wall -Wextra -Wpedantic
        -Wno-unknown-pragmas)
elseif(APPLE)
    target_compile_options(inking PRIVATE
        -Wall -Wextra -Wpedantic
        -Wno-unknown-pragmas)
else()
    # Linux / 其他类 Unix
    target_compile_options(inking PRIVATE
        -Wall -Wextra -Wpedantic
        -Wno-unknown-pragmas)
endif()

# 平台事实打一行出来：出问题时第一件事就是确认"你以为在编哪个平台"
message(STATUS "平台: ${CMAKE_SYSTEM_NAME} | 编译器: ${CMAKE_CXX_COMPILER_ID} "
               "${CMAKE_CXX_COMPILER_VERSION} | 构建类型: ${CMAKE_BUILD_TYPE}")
message(STATUS "构建目录: ${CMAKE_BINARY_DIR}")

# ---------------------------------------------------------------------------
# 严格告警门：**同一批源、另一套 flags**，有告警即编不过
#
# 为什么是独立目标：主目标不该被 -Werror 绑住（上面那段），而这道门一次
# `cmake --build <dir> --target inking_strict` 就能跑，不拖慢日常构建。
# EXCLUDE_FROM_ALL：不进 `all`，日常 `cmake --build` 的产物与耗时不变。
#
# 现在还没有测试框架，所以先只做成可手动触发的目标；搬进 ctest 时直接
# `add_test(... --target inking_strict)` 接上即可，不必改这里的 flags。
# ---------------------------------------------------------------------------
option(INKFLAT_STRICT_WARNINGS "提供严格告警门目标 inking_strict" ON)

if(INKFLAT_STRICT_WARNINGS)
    add_library(inking_strict OBJECT ${INK_SOURCES})
    # 借 `inking` 的 usage requirements 拿 include 路径与 PUBLIC 宏，
    # 免得两处各写一份、日后漏同步（漏了就是"门验的不是真实构建"）。
    target_link_libraries(inking_strict PRIVATE inking::inking)
    if(MSVC)
        target_compile_options(inking_strict PRIVATE /W4 /permissive- /utf-8 /WX)
    else()
        target_compile_options(inking_strict PRIVATE
            -O0
            -Wall -Wextra -Wpedantic
            -Wshadow
            -Wcast-qual
            -Wuseless-cast
            -Wno-unknown-pragmas
            -Werror)
    endif()
    set_target_properties(inking_strict PROPERTIES EXCLUDE_FROM_ALL TRUE)
endif()
