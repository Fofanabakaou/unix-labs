#!/bin/sh
# Создаёт тестовый каталог test_data с дубликатами для проверки программы.
set -e
rm -rf test_data
mkdir -p test_data/docs/old test_data/photos
printf 'hello world\n'  > test_data/docs/a.txt
cp test_data/docs/a.txt   test_data/docs/old/a_copy.txt
cp test_data/docs/a.txt   test_data/photos/a_again.txt
printf 'HELLO WORLD\n'  > test_data/docs/same_size_other.txt
head -c 200000 /dev/urandom > test_data/photos/img.bin
cp test_data/photos/img.bin test_data/photos/img_copy.bin
printf 'unique\n'       > test_data/unique.txt
echo "Тестовый каталог test_data создан"
