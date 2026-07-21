# 机器人拍照触发服务

本分支提供一个运行在 HarmonyOS/OpenHarmony 设备上的轻量级原生 HTTP 服务，面向机器人、控制台或局域网控制程序远程触发设备拍照的场景。控制端发送一个 HTTP 请求后，服务通过设备内置的 `/bin/uinput` 执行预设触控与按键序列。

> **重要：当前实现与具体设备强绑定。** 相机目录、屏幕坐标、按键值和等待时间均为当前设备的固定配置。更换设备、屏幕分辨率、系统版本或相机界面后，必须重新验证并标定。

## 功能

- 在所有 IPv4 网卡的 `8888` 端口监听 HTTP 请求。
- 通过 `GET /trigger` 启动一次拍照流程。
- 使用独立子进程执行拍照，不让约 11 秒的固定等待阻塞 HTTP 响应。
- 使用 `flock` 文件锁和活动子进程状态防止拍照流程并发执行。
- 拍照前清理当前相机目录中的旧文件。
- 调用 `/bin/uinput` 模拟触屏点击和按键按下/抬起。
- 将清理结果、外部命令和拍照 worker 状态追加到日志文件。
- 对错误方法、错误路径、重复触发和内部错误返回明确的 HTTP 状态。

## 工作流程

```text
机器人控制端 / 局域网客户端
          │
          │ GET http://设备IP:8888/trigger
          ▼
       原生 HTTP 服务
  校验方法和路径，申请非阻塞文件锁
          │
          ├─ 已有任务：返回 400
          │
          └─ 启动 worker：立即返回 200 triggered
                         │
                         ▼
                  后台拍照 worker
            清理旧照片 → uinput 操作序列
                         │
                         ▼
              /data/photo_server.log
```

`200 OK` 和 `triggered` 只表示后台 worker 已成功启动，不表示拍照已经完成。拍照最终结果必须通过日志和相机目录确认。

## 当前设备参数

### 固定路径和端口

| 配置 | 当前值 | 用途 |
| --- | --- | --- |
| HTTP 监听端口 | `8888` | 接收远程触发请求 |
| 相机目录 | `/mnt/data/100/media_fuse/Photo/相机` | 触发前清理旧照片，并由相机写入新照片 |
| uinput 工具 | `/bin/uinput` | 模拟触控和按键 |
| 锁文件 | `/data/take_photo.lock` | 通过 `flock` 防止重复任务 |
| 日志文件 | `/data/photo_server.log` | 记录清理、命令执行和 worker 结果 |
| HTTP 请求头上限 | `8192` 字节 | 服务只读取并解析请求头 |
| 单连接接收超时 | `5` 秒 | 防止不完整请求长期占用服务 |

锁文件会保留在文件系统中；是否正在拍照由文件锁决定，不能只根据 `/data/take_photo.lock` 是否存在来判断。

### 固定操作序列

每次触发执行以下步骤：

| 顺序 | 操作 | 操作后的等待 |
| --- | --- | --- |
| 0 | 删除相机目录顶层的全部非目录条目 | 无固定等待 |
| 1 | `/bin/uinput -T -c 155 400` | 1 秒 |
| 2 | `/bin/uinput -T -c 1075 2420` | 8 秒 |
| 3 | `/bin/uinput -K -d 17 -u 17` | 1 秒 |
| 4 | `/bin/uinput -T -c 1075 2420` | 1 秒 |
| 5 | `/bin/uinput -T -c 425 2650` | 流程结束 |

代码只保存操作参数，并不知道坐标在当前界面中代表哪个控件。部署前需要在设备实际分辨率、屏幕方向、锁屏状态和相机 UI 上逐步验证。

## 编译

### 环境要求

- CMake 3.16 或更高版本。
- OpenHarmony Native SDK 及其 CMake 工具链文件。
- 与目标设备 CPU 架构和系统版本匹配的工具链配置。
- 支持 C11 和项目所用 POSIX 接口的目标环境。

### 交叉编译

先切换到本分支：

```bash
git switch native-server
```

设置本机 Native SDK 的绝对路径，然后配置和编译：

```bash
ohos_native_sdk=/absolute/path/to/ohos_sdk_full/linux/native

cmake -S . -B build \
  -DCMAKE_TOOLCHAIN_FILE="$ohos_native_sdk/build/cmake/ohos.toolchain.cmake"
cmake --build build --parallel
```

如果仓库就放在完整 SDK 的 `linux/photo-server-native` 目录下，也可以直接使用仓库中的相对布局：

```bash
cmake -S . -B build \
  -DCMAKE_TOOLCHAIN_FILE=../native/build/cmake/ohos.toolchain.cmake
cmake --build build --parallel
```

默认输出为：

```text
build/server
```

`CMakeLists.txt` 会在未设置工具链文件或路径不存在时直接停止，并打印相应错误。若工具链要求显式指定目标 ABI，请按实际设备和所用 SDK 的说明追加对应的 CMake 参数。

## 部署与启动

以下命令以 HDC 和 `/data/local/tmp/server` 为例。设备策略不同，允许的部署目录和进程身份也可能不同。

1. 将二进制发送到设备：

   ```bash
   hdc file send build/server /data/local/tmp/server
   hdc shell chmod 755 /data/local/tmp/server
   ```

2. 进入设备 Shell 并以前台方式启动，便于首次调试：

   ```bash
   hdc shell
   /data/local/tmp/server
   ```

   正常启动时终端输出：

   ```text
   listening on port 8888
   ```

3. 保持服务运行，在控制端使用设备局域网 IP 调用接口。下面以 `192.168.1.50` 为例：

   ```bash
   curl -i http://192.168.1.50:8888/trigger
   ```

4. 生产部署时，应使用目标系统支持的服务管理机制托管进程、限制运行身份并配置异常重启；本仓库没有提供 init 配置或守护脚本。

运行身份必须能够：

- 执行 `/bin/uinput`；
- 读取并删除 `/mnt/data/100/media_fuse/Photo/相机` 中的条目；
- 在 `/data` 下创建和写入锁文件、日志文件；
- 绑定 TCP `8888` 端口。

普通 HDC Shell 身份不一定具备上述权限。具体提权、系统签名或 SELinux 配置取决于目标设备策略，本仓库不绕过系统安全限制。

## HTTP 接口

### `GET /trigger`

请求示例：

```http
GET /trigger HTTP/1.1
Host: 192.168.1.50:8888
Connection: close

```

调用示例：

```bash
curl -i http://192.168.1.50:8888/trigger
```

成功响应：

```http
HTTP/1.1 200 OK
Content-Type: text/plain
Content-Length: 10
Connection: close

triggered
```

### 返回状态

| 状态 | 响应正文 | 含义 |
| --- | --- | --- |
| `200 OK` | `triggered` | worker 已启动；拍照尚未保证成功 |
| `400 Bad Request` | `bad request` | 请求头不完整、请求行无法解析或 HTTP 版本格式无效 |
| `400 Bad Request` | `take photo sequence already running` | 已有拍照任务持有锁 |
| `404 Not Found` | `not found` | 请求目标不是精确的 `/trigger`；附加查询参数也不匹配 |
| `405 Method Not Allowed` | `method not allowed` | 使用了 GET 以外的方法 |
| `500 Internal Server Error` | `failed to start take photo sequence: ...` | 无法打开/获取锁或无法创建 worker |

所有响应均为 `text/plain`，响应后关闭连接。服务只实现这一条接口，不提供照片下载、任务查询和健康检查。

## 日志与状态

拍照详细日志追加写入：

```text
/data/photo_server.log
```

可在设备上实时查看：

```bash
hdc shell tail -f /data/photo_server.log
```

常见日志包括：

- `camera cleanup seen=... deleted=... skipped=... failed=...`：相机目录扫描与清理统计；
- `running command: ...`、`command ok: ...`、`command failed: ...`：uinput 调用记录；
- `take photo sequence completed` 或 `take photo sequence failed`：worker 内部流程结果；
- `take photo worker exited successfully` 或退出状态/信号：父进程回收 worker 时记录的结果。

如果进程没有权限创建 `/data/photo_server.log`，日志函数会直接返回，此时文件可能不存在且不会在 HTTP 响应中报告该日志错误。

## 与 `main` 分支的关系

两个分支提供互补但尚未集成的能力：

| 分支 | 能力 | HTTP 协议 |
| --- | --- | --- |
| `native-server` | 接收远程命令并在设备上执行拍照流程 | 接收 `GET /trigger`，请求体不包含图片 |
| `main` | 通过界面拍照/选图并上传图片 | 向用户配置的 Endpoint 发送 POST 原始图片字节 |

本服务不接收图片数据，因此不能直接作为 `main` 应用的上传 Endpoint。要实现“控制端触发—设备拍照—照片自动上传”的闭环，需要另外设计任务标识、拍照完成检测、文件读取和上传接口；这些能力当前未实现。

查看应用分支：

```bash
git switch main
```

## 风险与适配

> **数据删除警告：每次成功启动拍照 worker 后，worker 会遍历 `/mnt/data/100/media_fuse/Photo/相机`，并尝试删除该目录顶层的所有非目录条目。此操作没有文件名、扩展名或时间范围过滤，且无法撤销。**

部署前至少完成以下检查：

1. 备份相机目录中的重要照片，在测试设备上验证清理范围。
2. 确认 `CAMERA_DIR` 与目标用户、媒体存储布局一致。
3. 逐项验证所有坐标、按键值、等待时间、屏幕方向和相机界面状态。
4. 确认 `/bin/uinput` 存在、可执行，且参数语法与当前实现一致。
5. 使用受控网络和防火墙限制能够访问 `8888` 端口的客户端。

服务绑定 `0.0.0.0:8888`，当前没有鉴权、授权、TLS、来源限制或请求频率限制。任何能连接此端口的客户端都能触发拍照和照片清理。不要将端口直接暴露到互联网；生产部署应在服务前增加认证网关、访问控制或可信网络隔离。

此外，服务为单进程、串行接收连接，最多读取 8192 字节请求头，并为每个连接设置 5 秒接收超时。它适合受控环境中的简单触发，不是通用 HTTP 服务器。

## 常见问题

### 连接被拒绝或超时

- 确认设备终端显示 `listening on port 8888`。
- 检查设备 IP、控制端与设备的网络互通、防火墙和端口策略。
- 查看进程是否因端口占用或权限问题退出。

### 返回 `400 take photo sequence already running`

已有任务仍持有锁。固定等待合计约 11 秒，外部命令还会增加少量时间。等待任务结束并查看日志后再触发。不要通过删除锁文件强行并发运行。

### 返回 `500 Internal Server Error`

响应正文会包含打开锁文件、获取文件锁或创建子进程时的错误信息。优先检查 `/data` 的写权限、系统进程限制和服务运行身份。

### 返回 `200 triggered`，但没有新照片

HTTP 响应先于实际拍照结束。等待 worker 完成，然后检查：

1. `/data/photo_server.log` 中是否有失败的 uinput 命令；
2. `/bin/uinput` 是否存在且可执行；
3. 设备是否解锁、屏幕方向和当前 UI 是否符合预期；
4. 固定坐标和按键值是否仍与设备匹配；
5. 相机目录是否正确，以及相机是否具有写入权限。

### 日志文件不存在或没有更新

确认服务身份能够在 `/data` 下创建和追加写入 `/data/photo_server.log`。日志写入失败不会阻止 HTTP 服务继续运行。

### 编译时报工具链错误

确认 `CMAKE_TOOLCHAIN_FILE` 指向实际存在的 `ohos.toolchain.cmake`，并确认 SDK 与目标设备架构匹配。项目会主动拒绝未设置或不存在的工具链路径。

## 目录结构

```text
.
├── CMakeLists.txt # 工具链校验、C11 配置和 server 目标
└── src/
    └── server.c   # HTTP 服务、并发锁、日志和拍照操作序列
```
