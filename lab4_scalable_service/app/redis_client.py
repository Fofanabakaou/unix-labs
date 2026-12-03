"""Минимальный клиент Redis (протокол RESP) только на стандартной библиотеке Python."""
import socket
import time


class Redis:
    def __init__(self, host="redis", port=6379):
        self.host, self.port = host, port
        self.sock = None
        self.file = None

    def connect(self, attempts=30):
        """Подключение с повторами: брокер может стартовать позже сервиса."""
        for _ in range(attempts):
            try:
                self.sock = socket.create_connection((self.host, self.port), timeout=None)
                self.file = self.sock.makefile("rb")
                return self
            except OSError:
                time.sleep(1)
        raise ConnectionError(f"Нет связи с Redis {self.host}:{self.port}")

    def command(self, *args):
        """Отправить команду и прочитать ответ."""
        parts = [f"*{len(args)}\r\n".encode()]
        for a in args:
            b = str(a).encode()
            parts.append(f"${len(b)}\r\n".encode() + b + b"\r\n")
        self.sock.sendall(b"".join(parts))
        return self._read()

    def _read(self):
        line = self.file.readline().rstrip(b"\r\n")
        kind, rest = line[:1], line[1:]
        if kind == b"+":
            return rest.decode()
        if kind == b"-":
            raise RuntimeError(rest.decode())
        if kind == b":":
            return int(rest)
        if kind == b"$":
            n = int(rest)
            if n == -1:
                return None
            data = self.file.read(n + 2)[:-2]
            return data.decode()
        if kind == b"*":
            n = int(rest)
            if n == -1:
                return None
            return [self._read() for _ in range(n)]
        raise RuntimeError(f"Неизвестный ответ Redis: {line!r}")

    def hgetall(self, key):
        flat = self.command("HGETALL", key) or []
        return dict(zip(flat[0::2], flat[1::2]))
