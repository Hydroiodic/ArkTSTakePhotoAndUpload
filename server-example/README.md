# FastAPI 图片接收 Endpoint 示例

这个 uv 项目提供了一个与 `main` 分支 HarmonyOS 应用直接兼容的图片接收服务。应用向 `POST /upload` 发送图片原始字节；服务校验大小和文件头后，把图片保存到本地目录。

> 这是便于开发、联调的示例服务，默认没有身份认证和 TLS。只应在可信局域网使用，不要把端口直接暴露到互联网。

## 接口

| 方法与路径 | 说明 | 成功响应 |
| --- | --- | --- |
| `GET /health` | 服务健康检查 | `200 {"status":"ok"}` |
| `POST /upload` | 接收请求体中的一张原始图片 | `201` 和图片信息 JSON |

`POST /upload` 的当前约束：

- 默认最大 20 MiB；
- 支持 JPEG、PNG、GIF、WebP 和 HEIF/HEIC；
- 根据文件魔数识别格式，不依赖客户端 `Content-Type`；
- 空请求体返回 `400`；
- 请求体超过上限返回 `413`；
- 无法识别的图片格式返回 `415`；
- 服务端生成 UTC 时间戳和随机 UUID 文件名，不使用客户端输入拼接路径。

成功响应示例：

```json
{
  "filename": "20260721T090000.000000Z-0123456789abcdef0123456789abcdef.jpg",
  "size": 123456,
  "media_type": "image/jpeg"
}
```

## 环境要求

- Python 3.11 或更高版本；
- [uv](https://docs.astral.sh/uv/)；
- HarmonyOS 设备与运行本服务的电脑网络互通。

项目依赖声明在 `pyproject.toml`，具体版本由 `uv.lock` 锁定。uv 会维护独立的 `.venv`，无需手动执行 `pip install`。

## 启动服务

在仓库根目录执行：

```bash
cd server-example
uv sync
uv run fastapi run main.py --host 0.0.0.0 --port 8000
```

`0.0.0.0` 使同一局域网中的 HarmonyOS 设备能够访问此服务。首次联调时，确认操作系统防火墙允许 TCP `8000` 端口入站。

开发期间需要自动重载时，可以使用：

```bash
uv run fastapi dev main.py --host 0.0.0.0 --port 8000
```

`dev` 模式只用于本地开发；长期运行应使用 `fastapi run` 或由正式的进程管理器托管。

## 验证

健康检查：

```bash
curl http://127.0.0.1:8000/health
```

上传一张图片：

```bash
curl --data-binary @test.jpg http://127.0.0.1:8000/upload
```

服务默认把图片保存到启动目录下的 `uploads/`。该目录已加入 `.gitignore`。

在 HarmonyOS 应用中，把 Endpoint 设置为电脑的局域网地址，例如：

```text
http://192.168.1.100:8000/upload
```

请把 `192.168.1.100` 替换为电脑对 HarmonyOS 设备可达的 IP。手机或模拟器中的 `127.0.0.1` 指向设备自身，通常不能访问电脑上运行的服务。

## 配置

| 环境变量 | 默认值 | 说明 |
| --- | --- | --- |
| `PHOTO_UPLOAD_DIR` | `uploads` | 图片保存目录，可以使用绝对或相对路径 |
| `PHOTO_MAX_UPLOAD_BYTES` | `20971520` | 单次上传最大字节数，必须是正整数 |

示例：把图片保存到 `/data/robot-photos`，并把上限设为 32 MiB：

```bash
PHOTO_UPLOAD_DIR=/data/robot-photos \
PHOTO_MAX_UPLOAD_BYTES=33554432 \
uv run fastapi run main.py --host 0.0.0.0 --port 8000
```

## 测试

```bash
uv sync
uv run python -m pytest -q
```

测试覆盖健康检查、五种受支持图片格式、空请求体、未知格式和大小上限。

检查锁文件是否与项目声明一致：

```bash
uv lock --check
```

## 安全与生产部署

- 当前接口没有鉴权；知道地址且能访问端口的客户端都能写入图片。
- 当前接口不终止 TLS。跨越不可信网络时，应在前置网关配置 HTTPS 和客户端认证。
- 20 MiB 限制只约束单次请求；生产环境还需要配额、速率限制、磁盘监控和留存清理策略。
- 文件头识别只能确认基本格式特征，不等同于完整的图片解码、安全扫描或内容审核。
- 若需要机器人任务关联，应扩展经过认证的任务 ID 和元数据协议，而不是接受客户端提供的文件路径。

## 相关资料

- [uv：在项目中工作](https://docs.astral.sh/uv/guides/projects/)
- [uv：与 FastAPI 集成](https://docs.astral.sh/uv/guides/integration/fastapi/)
- [FastAPI：直接使用 Request](https://fastapi.tiangolo.com/advanced/using-request-directly/)
