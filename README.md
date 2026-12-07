# ChatRoom — Qt 多线程聊天室（实验四）

东莞理工学院《Qt 应用程序开发》实验四：多线程程序设计。
服务器与客户端都是 Qt Widgets 程序，用 `SUBDIRS` 多目录工程组织，通信走自定义的 JSON 行协议。

## 目录结构

```
ChatRoom.pro          SUBDIRS 工程入口
common/               客户端与服务器共用
  protocol.pri        公共协议模块的 qmake 片段
  protocol.h/.cpp     JSON 行协议的编解码、字段拼装、昵称校验
server/               服务器
  chatserver.h/.cpp   QTcpServer 子类，监听 + 把新连接交给线程池
  clientworker.h/.cpp 每个连接一个 QRunnable，套接字只在该线程读写
  clientregistry.h/.cpp 在线用户登记表，QMutex 保护的广播/私聊/用户列表
  serverwindow.h/.cpp 服务器界面：启停、在线列表、日志
client/               客户端
  chatclient.h/.cpp   网络层：连接、登录、收发、重连
  heartbeatthread.cpp QThread 子类，3 秒一次心跳节拍
  clientwindow.h/.cpp 客户端界面
tools/stress_test.py  多客户端并发测试脚本（辅助验证用）
```

## 主要功能

- 客户机/服务器模型，支持多个客户端同时在线
- 广播消息：客户端把消息发给服务器，服务器转发给全部在线客户端
- 私聊：下拉框选择对象，或在输入框里写 `@昵称 内容`，消息经服务器中转
- 服务器启停状态明确（未启动 / 监听中 address:port），停止时通知所有客户端
- 在线用户列表由服务器统一推送，加入、退出、异常断开后保持一致
- 客户端连接失败有提示；连接中断后自动重连 3 次，失败后提示手动重连
- 心跳线程每 3 秒发一次 ping，超过 9 秒没有收到服务器数据判定链路失效
- 服务器日志带时间、线程号和事件描述，便于观察多线程调度

## 线程模型

| 线程 | 承担的任务 | 说明 |
| --- | --- | --- |
| 服务器界面线程 | 监听、界面刷新、日志显示 | 不碰任何 QTcpSocket |
| 线程池工作线程（每个连接一个） | 读套接字、解析 JSON、写回队列 | `QTcpSocket` 在 `run()` 内创建，只属于该线程 |
| 客户端界面线程 | 界面、QTcpSocket 读写 | 事件驱动，不阻塞 |
| 客户端心跳线程 | 每 3 秒发出 `tick` | 信号跨线程连接，槽在界面线程执行 |

跨线程通信方式：

1. 工作线程 → 界面线程：信号槽（`QThread` 不同，Qt 自动使用队列连接）；
2. 任意线程 → 某个客户端：调用 `ClientWorker::post()` 投递到出站队列，队列用 `QMutex` 保护、`QSemaphore` 限制长度，由该连接自己的工作线程写出；
3. 共享数据：在线用户表用一把 `QMutex` 保护，锁顺序固定为「登记表锁 → 出站队列锁」。

## 协议

一行一个 JSON 对象，`\n` 作为帧分隔。

| type | 方向 | 字段 |
| --- | --- | --- |
| `login` | C→S | `name` |
| `login_ack` | S→C | `ok`，失败时带 `reason`，附带 `users` |
| `chat` | C→S→C | `from`、`text`、`time` |
| `private` | C→S→C | `from`、`to`、`text`、`time` |
| `userlist` | S→C | `users` |
| `system` | S→C | `text`、`time` |
| `ping` / `pong` | 双向 | 无 |
| `quit` | C→S | 无，用于区分主动退出与异常断开 |

## 编译运行

环境：Qt 6.11.2（MinGW 13.1.0 64 位）、qmake、Git。

```bash
qmake ChatRoom.pro -spec win32-g++
mingw32-make -j8
```

生成 `server/release/chatserver.exe` 与 `client/release/chatclient.exe`，用 Qt Creator 直接打开 `ChatRoom.pro` 也可以。

运行顺序：先启动服务器，点「启动服务」；再启动若干客户端，填写昵称后点「连接」。
服务器默认只监听 `127.0.0.1`，同机演示不会触发系统防火墙提示；需要局域网联调时把监听地址切换为「全部网卡 0.0.0.0」。

快捷键：服务器、客户端的启停按钮均可按 `F5` 触发。

## 并发测试

服务器启动后执行：

```bash
python tools/stress_test.py 10 20     # 10 个客户端，每个发 20 条
```

脚本用相同协议建立连接，检查每个客户端收到的广播条数是否等于「客户端数 × 发送次数」，
同时可在服务器日志里核对每个连接的接入、登录、广播记录。

## 已知限制

- 昵称不重名仅在同一次运行内保证，服务器不持久化用户
- 消息不落盘，重启服务器后历史记录丢失
- 私聊不做离线消息，接收人不在线时发送方会收到错误提示
