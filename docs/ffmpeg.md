# July 的精简版 FFmpeg

July 参考 [NeriPlayer 的共享库分发方式](https://github.com/cwuom/NeriPlayer-Desktop/blob/main/src-tauri/crates/neri-playback/native/ffmpeg/README.md), 由 CMake 从 [FFmpeg 8.1.3 源码](https://ffmpeg.org/releases/ffmpeg-8.1.3.tar.xz) 构建专用共享库。构建需要 GNU Make, 无需系统 FFmpeg 开发包或 FDK-AAC。

## 音频路径

- 普通 MP4 和 M4A 由 July 解析采样表, 并按需执行 CENC 解密。
- 分片 MP4 (包括 B 站 DASH) 由 libavformat 的 MOV 解封装器通过自定义 AVIO 从 Spool 读取。网络请求和缓存仍由 July 管理。
- 两条路径都使用 libavcodec 解码 AAC, 通过 libswresample 转为交错浮点 PCM, 多声道音频混合为立体声。libavutil 提供基础数据结构和时间换算。

## 构建与分发

[构建配置](../cmake/FFmpeg.cmake) 固定了源码校验值和启用的组件。首次构建自动下载源码, 离线构建可以传入 `-DJULY_FFMPEG_ARCHIVE=/path/to/ffmpeg-8.1.3.tar.xz`。Nix 使用固定哈希预取同一份源码。

共享库名称带有 `-july` 后缀, 安装在 `<libdir>/july`。移动应用时请保留安装目录结构。可用 `ldd bin/july` 检查加载路径。

此配置使用 FFmpeg 的 LGPL 2.1 或更高版本组件。Linux 发布页随二进制包提供对应的未修改源码归档和校验值。安装包的 `share/licenses/july/ffmpeg` 目录包含许可证和构建配置。参见 [FFmpeg Legal](https://ffmpeg.org/legal.html)。
