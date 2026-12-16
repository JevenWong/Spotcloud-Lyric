# spotcloud-lyric

一个轻量级、零第三方运行库依赖的 Windows 原生桌面悬浮歌词与歌曲热评挂件，基于 Modern C++20、Win32/Direct2D 与 Windows SMTC（System Media Transport Controls）构建。

## 功能特性

- **系统媒体自动同步（SMTC）**：自动监听 Windows 当前播放的音乐会话（内置常见国内外音乐播放器白名单，支持 Spotify、网易云音乐、QQ 音乐、Apple Music、foobar2000、MusicBee 等，避免浏览器或视频播放器误触发）。
- **实时歌词与热评联动**：自动匹配当前曲目并同步显示当前歌词，同时轮播/展示网易云音乐热评、最新评论与楼中楼回复（支持 QQ 音乐歌词回退）。
- **原生 Direct2D 渲染**：采用分层窗口（Layered Window）+ Direct2D / DirectWrite / WIC 渲染，支持 Per-Monitor V2 高 DPI 缩放、专辑封面取色（“常规 / 多彩”两套色彩方案）及 4 档面板透明度预设。
- **单文件便携构建**：Release 默认静态链接 CRT（`/MT`），仅依赖 Windows 系统组件，编译后生成单个 `spotcloud-lyric.exe`。

## 交互与操作说明

- **收起胶囊模式**：
  - 单击评论区域的左半区 / 右半区：切换上一条 / 下一条评论。
  - 顶部控制栏：上一曲 / 播放暂停 / 下一曲、换源（手动选择候选匹配歌曲）、置顶锁定、展开/收起面板。
  - 双击专辑封面：隐藏悬浮面板（可通过托盘恢复）。
  - 双击歌曲名：在默认浏览器中打开对应的歌曲网页。
- **展开卡片模式**：
  - 切换 **热评 / 最新评论** 标签页，鼠标滚轮滚动加载更多评论。
  - 点击任意评论卡片可进入楼中楼回复抽屉。
- **全局快捷键**：`Ctrl + Shift + L` 切换面板锁定/置顶状态。
- **系统托盘菜单**：右键托盘图标可控制显示/隐藏、**面板穿透**（鼠标穿透）、状态刷新、色彩方案（常规 / 多彩）、透明度（`I` ~ `IIII`）及退出程序。
- **配置文件位置**：`%APPDATA%\spotcloud-lyric\config.json`

## 环境要求

- **操作系统**：Windows 10（Build 19041 及以上）或 Windows 11（x64）
- **构建工具**：
  - Visual Studio 2022（MSVC，支持 C++20 `/std:c++20`）及 Windows 10/11 SDK
  - CMake 3.20 或更高版本

## 从源码构建

本项目除已内置的 header-only 库 [`nlohmann/json`](src/vendor/nlohmann/json.hpp) 外，无需安装任何第三方依赖。

```powershell
# 1. 配置构建目录
cmake -B build

# 2. 编译 Release 版本
cmake --build build --config Release
```

编译完成后，主程序位于 `build/Release/spotcloud-lyric.exe`（或对应多配置生成器输出目录）。

### 运行单元测试

```powershell
ctest --test-dir build -C Release --output-on-failure
```

> 注：仓库中的 `test_netease_live` 为可选的联网探测目标，未注册到默认离线 `ctest` 套件中，可按需单独运行。

## 第三方开源组件

- [nlohmann/json](https://github.com/nlohmann/json)（v3.11.3，MIT License）：位于 `src/vendor/nlohmann/json.hpp`。

## 免责声明

- 本项目仅用于 **个人学习与技术交流**，与 Spotify、网易云音乐、QQ 音乐及相关平台官方无任何从属或合作关系。
- 歌词及评论检索依赖第三方平台公开/非官方接口，接口规则或可用性可能随时变化。
- 请勿将本项目用于商业用途、高频爬取或任何违反相关平台服务条款的行为；因使用本项目产生的一切风险与责任由使用者自行承担。

## 开源协议

本项目基于 [MIT License](LICENSE) 开源。
