# Общий образ для управляющего сервиса и рабочих (внешних зависимостей нет)
FROM python:3.12-slim
WORKDIR /app
COPY app/ /app/
ENV PYTHONUNBUFFERED=1
# Команда по умолчанию — рабочий; для API она переопределяется в compose.yaml
CMD ["python", "worker.py"]
