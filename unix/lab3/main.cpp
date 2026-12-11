#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

#include <openssl/sha.h>

namespace fs = std::filesystem;

int main(int argc, char* argv[]) {
    if (argc != 2) {
        std::cerr << "Использование: " << argv[0] << " КАТАЛОГ\n";
        return 1;
    }

    try {
        std::vector<fs::path> files;
        for (const auto& entry : fs::recursive_directory_iterator(argv[1]))
            if (fs::is_regular_file(entry.symlink_status()))
                files.push_back(entry.path());

        std::map<std::string, fs::path> originals;

        for (const auto& file : files) {
            std::ifstream in(file, std::ios::binary);
            if (!in) {
                std::cerr << "Не удалось открыть " << file << '\n';
                continue;
            }
            std::string data{std::istreambuf_iterator<char>(in), {}};

            unsigned char digest[SHA_DIGEST_LENGTH];
            SHA1(reinterpret_cast<const unsigned char*>(data.data()),
                 data.size(), digest);
            std::string hash(reinterpret_cast<char*>(digest), SHA_DIGEST_LENGTH);

            auto [it, inserted] = originals.emplace(hash, file);
            if (inserted || fs::equivalent(it->second, file)) continue;

            fs::path temp = file;
            temp += ".tmp";
            fs::create_hard_link(it->second, temp);
            fs::rename(temp, file);

            std::cout << file << " -> " << it->second << '\n';
        }
    }
    catch (const std::exception& e) {
        std::cerr << "Ошибка: " << e.what() << '\n';
        return 1;
    }
}