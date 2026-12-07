"""多客户端并发测试脚本（辅助验证用）。

用法：
    python tools/stress_test.py [客户端数量] [每条消息发送次数]

脚本用纯 socket 实现与服务器相同的 JSON 行协议，不经过界面，
用于观察服务器在多个客户端同时收发时的日志与用户列表是否一致。
"""
import json
import socket
import sys
import threading
import time

HOST = "127.0.0.1"
PORT = 46000


class FakeClient(threading.Thread):
    def __init__(self, name):
        super().__init__(daemon=True)
        self.name = name
        self.sock = socket.create_connection((HOST, PORT), timeout=5)
        self.buffer = b""
        self.received = []
        self.lock = threading.Lock()

    def send(self, obj):
        data = json.dumps(obj, ensure_ascii=False, separators=(",", ":")) + "\n"
        self.sock.sendall(data.encode("utf-8"))

    def run(self):
        self.sock.settimeout(0.2)
        while True:
            try:
                chunk = self.sock.recv(4096)
            except socket.timeout:
                continue
            except OSError:
                break
            if not chunk:
                break
            self.buffer += chunk
            while b"\n" in self.buffer:
                line, self.buffer = self.buffer.split(b"\n", 1)
                if line.strip():
                    with self.lock:
                        self.received.append(json.loads(line.decode("utf-8")))

    def close(self):
        self.send({"type": "quit"})
        self.sock.close()

    def types(self):
        with self.lock:
            return [m.get("type") for m in self.received]

    def chats(self):
        with self.lock:
            return [m for m in self.received if m.get("type") == "chat"]


def main():
    count = int(sys.argv[1]) if len(sys.argv) > 1 else 5
    times = int(sys.argv[2]) if len(sys.argv) > 2 else 10

    clients = []
    for i in range(count):
        client = FakeClient(f"压测{i + 1}")
        client.start()
        client.send({"type": "login", "name": client.name})
        clients.append(client)
        time.sleep(0.05)

    time.sleep(0.5)
    for client in clients:
        acks = [m for m in client.received if m.get("type") == "login_ack"]
        users = [m for m in client.received if m.get("type") == "userlist"]
        print(f"{client.name}: login_ack={bool(acks and acks[-1]['ok'])} "
              f"最后一次用户列表人数={len(users[-1]['users']) if users else 0}")

    # 所有客户端同时连发
    for _ in range(times):
        for client in clients:
            client.send({"type": "chat", "text": f"{client.name} 的第 {_ + 1} 条消息"})
    time.sleep(1.0)

    expected = count * times
    for client in clients:
        print(f"{client.name}: 收到广播 {len(client.chats())} 条（应为 {expected} 条）")

    for client in clients:
        client.close()

    time.sleep(0.5)
    print("测试结束")


if __name__ == "__main__":
    main()
