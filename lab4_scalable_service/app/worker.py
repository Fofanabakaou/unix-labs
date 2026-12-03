"""Рабочий: забирает задачи из очереди брокера и выполняет их. Запускается во многих репликах."""
import os
import signal
import socket
import time

from redis_client import Redis

REDIS_HOST = os.environ.get("REDIS_HOST", "redis")
REDIS_PORT = int(os.environ.get("REDIS_PORT", "6379"))
NAME = os.environ.get("WORKER_NAME") or socket.gethostname()   # имя реплики
QUEUE = "tasks"

running = True


def stop(signum, frame):
    """docker stop посылает SIGTERM: доделать текущую задачу и выйти."""
    global running
    running = False


signal.signal(signal.SIGTERM, stop)
signal.signal(signal.SIGINT, stop)


def count_primes(n):
    """Намеренно «тяжёлая» задача для процессора: перебор делителей."""
    count = 0
    for k in range(2, n + 1):
        d = 2
        while d * d <= k:
            if k % d == 0:
                break
            d += 1
        else:
            count += 1
    return count


def main():
    r = Redis(REDIS_HOST, REDIS_PORT).connect()
    print(f"Рабочий {NAME} запущен", flush=True)
    while running:
        # Блокирующее извлечение из очереди с таймаутом 1 с, чтобы проверять флаг остановки.
        # Каждую задачу получает ровно один свободный рабочий — так распределяется нагрузка.
        item = r.command("BRPOP", QUEUE, 1)
        if item is None:
            continue
        task_id = item[1]
        key = f"task:{task_id}"
        n = int(r.command("HGET", key, "n"))
        r.command("HSET", key, "status", "running", "worker", NAME)
        start = time.time()
        result = count_primes(n)
        seconds = round(time.time() - start, 3)
        r.command("HSET", key, "status", "done", "result", result, "seconds", seconds)
        r.command("HINCRBY", "stats:workers", NAME, 1)
        r.command("INCR", "stats:done")
        print(f"{NAME}: задача {task_id} (n={n}) -> {result} за {seconds} с", flush=True)
    print(f"Рабочий {NAME} остановлен", flush=True)


if __name__ == "__main__":
    main()
