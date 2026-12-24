# 第三方依赖

保留历史依赖 nlohmann/json **v3.12.0** 的官方单头文件和 MIT 许可证，供核对原版来源。手写数据结构分支的 CMake 构建不再添加该头文件目录。

- 官方版本：[v3.12.0](https://github.com/nlohmann/json/releases/tag/v3.12.0)
- 原始头文件：[json.hpp](https://raw.githubusercontent.com/nlohmann/json/v3.12.0/single_include/nlohmann/json.hpp)
- 许可证：[LICENSE.MIT](https://raw.githubusercontent.com/nlohmann/json/v3.12.0/LICENSE.MIT)
- 已核验官方 SHA-256：`aaf127c04cb31c406e5b04a63f1ae89369fccde6d8fa7cdda1ed4f32dfc5de63`

由于本次 GitHub 文件下载连接不稳定，头文件通过 jsDelivr 的同版本 GitHub 镜像取得，与上述官方摘要一致。未修改第三方代码。当前配置和网页命令均由 [ConfigJson](../src/config/ConfigJson.cpp) 解析，网页响应由 [Json](../ui/Json.cpp) 编码。
