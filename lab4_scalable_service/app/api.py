"""Управляющий сервис (API): принимает задачи по HTTP и кладёт их в очередь брокера."""
import json
import os
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlparse, parse_qs

from redis_client import Redis

REDIS_HOST = os.environ.get("REDIS_HOST", "redis")
REDIS_PORT = int(os.environ.get("REDIS_PORT", "6379"))
PORT = int(os.environ.get("API_PORT", "8080"))
QUEUE = "tasks"

local = threading.local()


def db():
    """Отдельное соединение с Redis для каждого потока сервера."""
    if getattr(local, "r", None) is None:
        local.r = Redis(REDIS_HOST, REDIS_PORT).connect()
    return local.r


class Handler(BaseHTTPRequestHandler):
    def send_json(self, code, obj):
        body = json.dumps(obj, ensure_ascii=False, indent=2).encode()
        self.send_response(code)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_POST(self):
        url = urlparse(self.path)
        if url.path != "/tasks":
            return self.send_json(404, {"error": "not found"})
        try:
            n = int(parse_qs(url.query).get("n", ["400000"])[0])
            if n < 2 or n > 10_000_000:
                raise ValueError
        except ValueError:
            return self.send_json(400, {"error": "n должно быть целым от 2 до 10000000"})
        r = db()
        task_id = r.command("INCR", "task:next_id")
        r.command("HSET", f"task:{task_id}", "n", n, "status", "queued")
        r.command("LPUSH", QUEUE, task_id)          # задача уходит в очередь брокера
        self.send_json(202, {"id": task_id, "n": n, "status": "queued"})

    def do_GET(self):
        url = urlparse(self.path)
        r = db()
        if url.path == "/":
            return self.send_json(200, {
                "service": "Подсчёт простых чисел (горизонтально масштабируемый)",
                "POST /tasks?n=N": "создать задачу: сколько простых чисел не больше N",
                "GET /tasks/<id>": "состояние и результат задачи",
                "GET /stats": "очередь и распределение задач по рабочим",
            })
        if url.path.startswith("/tasks/"):
            task = r.hgetall("task:" + url.path.split("/")[-1])
            return self.send_json(200 if task else 404, task or {"error": "нет такой задачи"})
        if url.path == "/stats":
            return self.send_json(200, {
                "в очереди": r.command("LLEN", QUEUE),
                "выполнено": int(r.command("GET", "stats:done") or 0),
                "по рабочим": {k: int(v) for k, v in r.hgetall("stats:workers").items()},
            })
        self.send_json(404, {"error": "not found"})

    def log_message(self, fmt, *args):
        print("api:", fmt % args, flush=True)


if __name__ == "__main__":
    db()  # дождаться брокера
    print(f"API слушает порт {PORT}", flush=True)
    ThreadingHTTPServer(("0.0.0.0", PORT), Handler).serve_forever()
