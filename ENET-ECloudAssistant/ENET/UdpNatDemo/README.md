# UDP NAT 穿透 Demo（局域网）

当前版本是**单文件实现**：`UdpNatDemo.cpp`。

同一个可执行程序通过参数区分两种模式：
- `coordinator`：协调服务端
- `peer`：对等端

## 构建

在 `ENET` 目录执行：

```bash
cmake -S . -B build
cmake --build build --config Debug --target UdpNatDemo
```

## 运行

### 1) 启动协调端

```bash
./build/bin/UdpNatDemo coordinator 34780
```

### 2) 启动 Peer A

```bash
./build/bin/UdpNatDemo peer <server_ip> 34780 room1 alice
```

### 3) 启动 Peer B

```bash
./build/bin/UdpNatDemo peer <server_ip> 34780 room1 bob
```

两端进入同一个 `room` 后，协调端会互发地址，双方通过 `PUNCH/KEEP/PONG` 完成 UDP 可达性建立。

## 协议

- Peer -> Coordinator: `REG <room> <name>`
- Coordinator -> Peer:
  - `WAIT <room>`
  - `PEER <room> <peer_name> <peer_ip> <peer_port>`
- Peer <-> Peer:
  - `HELLO <name>`
  - `PUNCH <name> <seq>`
  - `KEEP <name>`
  - `PONG <name>`
