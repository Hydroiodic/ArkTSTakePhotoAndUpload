# main README 与图片接收 Endpoint 设计

## 目标

在 `main` 分支补充 `PhotoPickerComponent` 的隐私安全边界和 HarmonyOS NetworkKit HTTP 常见错误码，并在 `server-example/` 提供一个由 uv 管理、可直接接收本应用原始图片请求体的 FastAPI 示例服务。

## 官方资料结论

### PhotoPickerComponent

OpenHarmony 官方 API 文档说明：应用使用 `PhotoPickerComponent` 选择媒体时无需申请图库读取权限；用户选择媒体后，应用才获得对所选图片或视频的只读访问。`onItemClicked` 对未勾选的图片返回不选中时，URI 不授权。

README 使用“用户明确选择的 URI 才进入应用可访问范围”这一表述。系统并非把整个图库交给应用，也不保证把选中资源物理复制到应用私有目录；当前代码是收到 URI 后通过 `fileIo.openSync()` 读取内容。

资料：

- <https://github.com/openharmony/docs/blob/master/zh-cn/application-dev/reference/apis-media-library-kit/ohos-file-PhotoPickerComponent.md>

### HTTP 错误码

当前页面把 `http.request()` 拒绝时的 `BusinessError.code` 直接插入 Toast。README 列出与上传最相关的权限、参数、URL、DNS、连接、上传、内存、超时、发送/接收和 TLS 错误，并注明同一个“无网络”现象可能根据失败阶段映射为不同网络错误码。

资料：

- <https://gitee.com/openharmony/docs/blob/8c92d73b0ffbae3d411fe66d83765401e3dbb2b1/zh-cn/application-dev/reference/errorcodes/errorcode-net-http.md>

## FastAPI 示例设计

### 文件结构

- `server-example/pyproject.toml`：项目元数据、Python 版本、运行依赖和测试依赖。
- `server-example/uv.lock`：uv 解析生成的可复现依赖锁。
- `server-example/main.py`：应用工厂、图片格式识别、落盘逻辑、健康检查和上传接口。
- `server-example/tests/test_main.py`：使用 FastAPI `TestClient` 验证真实路由行为。
- `server-example/README.md`：uv 同步、启动、验证、配置和安全说明。
- `server-example/.gitignore`：排除 `.venv`、缓存和上传产物。

### HTTP 接口

- `GET /health` 返回 `200` 和 `{"status":"ok"}`。
- `POST /upload` 直接读取原始请求体，与 ArkTS 客户端的 `extraData: ArrayBuffer` 匹配。
- 默认最大请求体为 20 MiB，可通过 `PHOTO_MAX_UPLOAD_BYTES` 调整。
- 识别 JPEG、PNG、GIF、WebP 和 HEIF/HEIC 文件头；不信任客户端未显式设置的 Content-Type。
- 空请求体返回 `400`，超限返回 `413`，无法识别的图片返回 `415`。
- 服务端生成 UTC 时间戳和随机 UUID 文件名，避免使用用户输入构造路径。
- 成功时返回 `201`，JSON 中包含文件名、字节数和识别出的媒体类型。
- 默认写入当前工作目录下的 `uploads/`，可通过 `PHOTO_UPLOAD_DIR` 调整。

## 测试策略

严格按 TDD 执行：先创建测试和项目声明，用 `uv run pytest` 观察测试因 `main` 模块不存在而失败；再实现最小服务，使健康检查、JPEG/PNG 上传、空请求体、未知格式和超限请求测试通过。最后运行 `uv lock --check`、完整 pytest、Python 编译检查和 `git diff --check`。

## README 更新

- 在功能之后增加“照片访问的隐私与安全”章节，引用官方 PhotoPickerComponent 文档。
- 在 Endpoint 部分增加仓库内 FastAPI 示例的启动和配置步骤。
- 在 HTTP 常见问题中解释前端 Toast 的错误码来源，并用表格列出常见代码、含义和排查方式。
- 更新目录结构，加入 `server-example/`。
