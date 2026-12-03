#!/bin/sh
# Нагрузочный тест: отправить M задач и измерить время их выполнения.
# Использование: ./bench.sh [M] [N]     например: ./bench.sh 12 400000
M=${1:-20}
N=${2:-400000}
API=${API:-http://localhost:8080}

done_before=$(curl -s "$API/stats" | sed -n 's/.*"выполнено": \([0-9]*\).*/\1/p')
target=$((done_before + M))

start=$(date +%s)
i=1
while [ "$i" -le "$M" ]; do
    curl -s -X POST "$API/tasks?n=$N" > /dev/null
    i=$((i + 1))
done
echo "Отправлено задач: $M (n=$N)"

while :; do
    done_now=$(curl -s "$API/stats" | sed -n 's/.*"выполнено": \([0-9]*\).*/\1/p')
    [ "$done_now" -ge "$target" ] && break
    sleep 0.5
done
end=$(date +%s)

echo "Все задачи выполнены за $((end - start)) с"
curl -s "$API/stats"
echo
