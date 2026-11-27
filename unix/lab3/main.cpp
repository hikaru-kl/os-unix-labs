#include <algorithm>
#include <openssl/evp.h>

#include <array>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <memory>
#include <string>
#include <system_error>
#include <vector>

#include <unistd.h>

namespace fs = std::filesystem;

using Digest = std::array<unsigned char, 20>;

struct DigestContextDeleter {
    void operator()(EVP_MD_CTX* ctx) const {
        EVP_MD_CTX_free(ctx);
    }
};

using DigestContext =
    std::unique_ptr<EVP_MD_CTX, DigestContextDeleter>;

bool calculate_sha1(const fs::path& path, Digest& digest) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        std::cerr << "Cannot open: " << path << '\n';
        return false;
    }

    DigestContext ctx(EVP_MD_CTX_new());
    if (!ctx ||
        EVP_DigestInit_ex(ctx.get(), EVP_sha1(), nullptr) != 1) {
        std::cerr << "Cannot initialize SHA-1\n";
        return false;
    }

    std::array<char, 65536> buffer{};

    while (file) {
        file.read(buffer.data(), buffer.size());
        const auto count = file.gcount();

        if (count > 0 &&
            EVP_DigestUpdate(ctx.get(), buffer.data(),
                             static_cast<std::size_t>(count)) != 1) {
            std::cerr << "Cannot update SHA-1\n";
            return false;
        }
    }

    if (!file.eof()) {
        std::cerr << "Error reading: " << path << '\n';
        return false;
    }

    unsigned int length = 0;
    if (EVP_DigestFinal_ex(ctx.get(), digest.data(), &length) != 1 ||
        length != digest.size()) {
        std::cerr << "Cannot finalize SHA-1\n";
        return false;
    }

    return true;
}

std::string to_hex(const Digest& digest) {
    std::string result;
    result.reserve(digest.size() * 2);

    for (unsigned char byte : digest) {
        constexpr char hex[] = "0123456789abcdef";
        result += hex[byte >> 4];
        result += hex[byte & 0x0f];
    }

    return result;
}

bool same_contents(const fs::path& first, const fs::path& second) {
    std::ifstream a(first, std::ios::binary);
    std::ifstream b(second, std::ios::binary);

    if (!a || !b) {
        return false;
    }

    std::array<char, 65536> x{};
    std::array<char, 65536> y{};

    while (true) {
        a.read(x.data(), x.size());
        b.read(y.data(), y.size());

        const auto nx = a.gcount();
        const auto ny = b.gcount();

        if (nx != ny) {
            return false;
        }

        if (nx > 0 &&
            !std::equal(x.begin(), x.begin() + nx, y.begin())) {
            return false;
        }

        if (a.eof() && b.eof()) {
            return true;
        }

        if ((!a && !a.eof()) || (!b && !b.eof())) {
            return false;
        }
    }
}

// Replace a duplicate with a hard link to the retained file.
// The temporary link is created beside the duplicate, then renamed
// over it so a failed link operation does not destroy the original.
bool replace_with_hard_link(const fs::path& original,
                            const fs::path& duplicate,
                            std::size_t& sequence) {
    std::error_code ec;

    if (fs::equivalent(original, duplicate, ec) && !ec) {
        return true;
    }

    for (int attempt = 0; attempt < 100; ++attempt) {
        fs::path temp = duplicate;
        temp += ".hardlink-tmp-" + std::to_string(getpid()) +
                "-" + std::to_string(sequence++);

        if (::link(original.c_str(), temp.c_str()) != 0) {
            if (fs::exists(temp)) {
                continue;
            }

            std::cerr << "Cannot create hard link for: "
                      << duplicate << '\n';
            return false;
        }

        fs::rename(temp, duplicate, ec);
        if (ec) {
            std::error_code cleanup_ec;
            fs::remove(temp, cleanup_ec);
            std::cerr << "Cannot replace: " << duplicate
                      << ": " << ec.message() << '\n';
            return false;
        }

        std::cout << "Hard link: " << duplicate
                  << " -> " << original << '\n';
        return true;
    }

    std::cerr << "Cannot find a free temporary name for: "
              << duplicate << '\n';
    return false;
}

int main(int argc, char* argv[]) {
    if (argc != 2) {
        std::cerr << "Usage: " << argv[0] << " DIRECTORY\n";
        return 1;
    }

    std::error_code ec;
    fs::path root = fs::canonical(argv[1], ec);

    if (ec || !fs::is_directory(root)) {
        std::cerr << "Error: not a valid directory\n";
        return 1;
    }

    std::vector<fs::path> files;

    fs::recursive_directory_iterator it(
        root, fs::directory_options::skip_permission_denied, ec);
    fs::recursive_directory_iterator end;

    for (; it != end; it.increment(ec)) {
        if (ec) {
            std::cerr << "Warning: directory traversal error: "
                      << ec.message() << '\n';
            ec.clear();
            continue;
        }

        std::error_code type_ec;
        if (it->is_regular_file(type_ec) && !type_ec) {
            files.push_back(it->path());
        }
    }

    std::map<std::string, std::vector<fs::path>> groups;

    for (const auto& path : files) {
        Digest digest{};

        if (!calculate_sha1(path, digest)) {
            continue;
        }

        groups[to_hex(digest)].push_back(path);
    }

    std::size_t sequence = 0;
    std::size_t links_created = 0;

    for (const auto& group : groups) {
        const auto& candidates = group.second;

        if (candidates.size() < 2) {
            continue;
        }

        const fs::path original = candidates.front();

        for (std::size_t i = 1; i < candidates.size(); ++i) {
            const fs::path& duplicate = candidates[i];

            if (!same_contents(original, duplicate)) {
                std::cerr << "Hash collision or changed file: "
                          << duplicate << '\n';
                continue;
            }

            if (replace_with_hard_link(
                    original, duplicate, sequence)) {
                ++links_created;
            }
        }
    }

    std::cout << "Files scanned: " << files.size() << '\n';
    std::cout << "Hard links created: " << links_created << '\n';

    return 0;
}

