// Практическая работа 3. Жёсткие ссылки.
// Обходит каталог, вычисляет SHA-1 каждого файла и заменяет файлы
// с одинаковым содержимым жёсткими ссылками на один экземпляр.
//
// Сборка:  g++ -std=c++17 -Wall -Wextra -pedantic -O2 -o dedup dedup.cpp
// Запуск:  ./dedup <каталог> [--dry-run]

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>
#include <sys/stat.h>

namespace fs = std::filesystem;

// ---------------------------------------------------------------
// 1. Реализация SHA-1 (RFC 3174) без внешних библиотек
// ---------------------------------------------------------------
class Sha1 {
public:
    Sha1() { reset(); }

    void update(const unsigned char* data, size_t len) {
        for (size_t i = 0; i < len; i++) {
            buffer[bufferLen++] = data[i];
            totalBits += 8;
            if (bufferLen == 64) {
                processBlock();
                bufferLen = 0;
            }
        }
    }

    std::string hexDigest() {
        // Дополнение: бит 1, нули, длина сообщения в битах (64 бита)
        uint64_t bits = totalBits;
        unsigned char one = 0x80;
        update(&one, 1);
        unsigned char zero = 0x00;
        while (bufferLen != 56)
            update(&zero, 1);
        for (int i = 7; i >= 0; i--) {
            unsigned char b = static_cast<unsigned char>(bits >> (i * 8));
            update(&b, 1);
        }
        std::ostringstream out;
        for (uint32_t v : h)
            out << std::hex << std::setw(8) << std::setfill('0') << v;
        return out.str();
    }

private:
    std::array<uint32_t, 5> h{};
    std::array<unsigned char, 64> buffer{};
    size_t bufferLen = 0;
    uint64_t totalBits = 0;

    void reset() {
        h = {0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u, 0xC3D2E1F0u};
        bufferLen = 0;
        totalBits = 0;
    }

    static uint32_t rotl(uint32_t x, int n) { return (x << n) | (x >> (32 - n)); }

    void processBlock() {
        uint32_t w[80];
        for (int i = 0; i < 16; i++)
            w[i] = (uint32_t(buffer[i * 4]) << 24) | (uint32_t(buffer[i * 4 + 1]) << 16) |
                   (uint32_t(buffer[i * 4 + 2]) << 8) | uint32_t(buffer[i * 4 + 3]);
        for (int i = 16; i < 80; i++)
            w[i] = rotl(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);

        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; i++) {
            uint32_t f, k;
            if (i < 20)      { f = (b & c) | (~b & d);           k = 0x5A827999u; }
            else if (i < 40) { f = b ^ c ^ d;                    k = 0x6ED9EBA1u; }
            else if (i < 60) { f = (b & c) | (b & d) | (c & d);  k = 0x8F1BBCDCu; }
            else             { f = b ^ c ^ d;                    k = 0xCA62C1D6u; }
            uint32_t temp = rotl(a, 5) + f + e + k + w[i];
            e = d; d = c; c = rotl(b, 30); b = a; a = temp;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
    }
};

// Хэш файла: читаем блоками по 64 КБ
static bool hashFile(const fs::path& p, std::string& result) {
    std::ifstream in(p, std::ios::binary);
    if (!in)
        return false;
    Sha1 sha;
    std::vector<char> buf(64 * 1024);
    while (in) {
        in.read(buf.data(), static_cast<std::streamsize>(buf.size()));
        std::streamsize n = in.gcount();
        if (n > 0)
            sha.update(reinterpret_cast<unsigned char*>(buf.data()), static_cast<size_t>(n));
    }
    if (in.bad())
        return false;
    result = sha.hexDigest();
    return true;
}

// Побайтовое сравнение: защита от (крайне маловероятной) коллизии хэша
static bool sameContent(const fs::path& a, const fs::path& b) {
    std::ifstream fa(a, std::ios::binary), fb(b, std::ios::binary);
    if (!fa || !fb)
        return false;
    std::vector<char> ba(64 * 1024), bb(64 * 1024);
    while (true) {
        fa.read(ba.data(), static_cast<std::streamsize>(ba.size()));
        fb.read(bb.data(), static_cast<std::streamsize>(bb.size()));
        std::streamsize na = fa.gcount(), nb = fb.gcount();
        if (na != nb || std::memcmp(ba.data(), bb.data(), static_cast<size_t>(na)) != 0)
            return false;
        if (na == 0)
            return true;
    }
}

// Сведения о файле: путь, устройство и inode
struct FileInfo {
    fs::path path;
    dev_t dev;
    ino_t ino;
    uintmax_t size;
};

int main(int argc, char* argv[]) {
    if (argc < 2 || argc > 3 || (argc == 3 && std::string(argv[2]) != "--dry-run")) {
        std::cerr << "Использование: " << argv[0] << " <каталог> [--dry-run]\n";
        return 1;
    }
    fs::path root = argv[1];
    bool dryRun = (argc == 3);

    std::error_code ec;
    if (!fs::is_directory(root, ec)) {
        std::cerr << "Ошибка: " << root << " не является каталогом\n";
        return 2;
    }

    // ---------------------------------------------------------------
    // 2. Обход каталога и составление списка файлов
    // ---------------------------------------------------------------
    std::vector<FileInfo> files;
    fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec);
    for (; !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        const fs::directory_entry& entry = *it;
        // Только обычные файлы; символические ссылки не трогаем
        if (!entry.is_regular_file(ec) || entry.is_symlink(ec))
            continue;
        struct stat st;
        if (lstat(entry.path().c_str(), &st) != 0)
            continue;
        files.push_back({entry.path(), st.st_dev, st.st_ino, static_cast<uintmax_t>(st.st_size)});
    }
    if (ec) {
        std::cerr << "Ошибка обхода каталога: " << ec.message() << "\n";
        return 3;
    }
    std::sort(files.begin(), files.end(),
              [](const FileInfo& a, const FileInfo& b) { return a.path < b.path; });

    std::cout << "Найдено файлов: " << files.size() << "\n";

    // ---------------------------------------------------------------
    // 3. Группировка: сначала по размеру, затем по SHA-1
    //    (файлы с уникальным размером не могут быть дубликатами,
    //     их хэш не вычисляем)
    // ---------------------------------------------------------------
    std::map<uintmax_t, std::vector<const FileInfo*>> bySize;
    for (const FileInfo& f : files)
        bySize[f.size].push_back(&f);

    std::map<std::string, std::vector<const FileInfo*>> byHash;
    size_t hashed = 0;
    for (auto& [size, group] : bySize) {
        if (group.size() < 2)
            continue;
        for (const FileInfo* f : group) {
            std::string hash;
            if (!hashFile(f->path, hash)) {
                std::cerr << "Не удалось прочитать " << f->path << "\n";
                continue;
            }
            hashed++;
            byHash[hash].push_back(f);
        }
    }
    std::cout << "Вычислено хэшей SHA-1: " << hashed << "\n";

    // ---------------------------------------------------------------
    // 4. Замена дубликатов жёсткими ссылками
    // ---------------------------------------------------------------
    size_t replaced = 0, alreadyLinked = 0, errors = 0;
    uintmax_t saved = 0;

    for (auto& [hash, group] : byHash) {
        if (group.size() < 2)
            continue;
        const FileInfo* keep = group.front();   // оставляем первый экземпляр
        // inode, место которых уже учтено как освобождённое
        std::set<std::pair<dev_t, ino_t>> counted;
        std::cout << "\nSHA-1 " << hash << "\n  оставлен: " << keep->path.string() << "\n";

        for (size_t i = 1; i < group.size(); i++) {
            const FileInfo* dup = group[i];

            if (dup->dev == keep->dev && dup->ino == keep->ino) {
                std::cout << "  уже ссылка: " << dup->path.string() << "\n";
                alreadyLinked++;
                continue;
            }
            if (dup->dev != keep->dev) {
                std::cout << "  другая файловая система, пропущен: " << dup->path.string() << "\n";
                continue;
            }
            if (!sameContent(keep->path, dup->path)) {
                std::cout << "  содержимое различается (коллизия), пропущен: " << dup->path.string() << "\n";
                continue;
            }
            if (dryRun) {
                std::cout << "  будет заменён: " << dup->path.string() << "\n";
                continue;
            }

            // Атомарная замена: создаём ссылку под временным именем,
            // затем rename() поверх дубликата
            fs::path tmp = dup->path;
            tmp += ".hardlink.tmp";
            fs::create_hard_link(keep->path, tmp, ec);
            if (!ec)
                fs::rename(tmp, dup->path, ec);
            if (ec) {
                std::cerr << "  ошибка для " << dup->path << ": " << ec.message() << "\n";
                fs::remove(tmp, ec);
                errors++;
                continue;
            }
            std::cout << "  заменён ссылкой: " << dup->path.string() << "\n";
            replaced++;
            // Место освобождается один раз на inode (у файла могли быть другие ссылки)
            if (counted.insert({dup->dev, dup->ino}).second)
                saved += dup->size;
        }
    }

    std::cout << "\nИтого: заменено " << replaced << ", уже были ссылками " << alreadyLinked
              << ", ошибок " << errors << ", освобождено байт: " << saved << "\n";
    return errors == 0 ? 0 : 4;
}
