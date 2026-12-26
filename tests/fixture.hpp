#pragma once
#include <chrono>
#include <filesystem>
#include <fstream>
#include <nuski/core/fs.h>
#include <stdexcept>
#include <string>
#include <thread>
namespace test {
namespace fs = std::filesystem;
inline void require(bool ok, const std::string &detail) {
    if (!ok)
        throw std::runtime_error(detail);
}
struct Folder {
    fs::path dir = fs::current_path() / ("Local docs " + nuski::core::uuidV4());
    Folder() { require(fs::create_directory(dir), "create temporary folder"); }
    ~Folder() {
        std::error_code error;
        fs::remove_all(dir, error);
    }
    Folder(const Folder &) = delete;
    void write(const fs::path &name, const std::string &contents) {
        fs::create_directories((dir / name).parent_path());
        std::ofstream file(dir / name, std::ios::binary);
        file.exceptions(std::ios::badbit | std::ios::failbit);
        file << contents;
    }
};
template <class Predicate> void until(Predicate check, const std::string &failure) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(12);
    while (!check()) {
        require(std::chrono::steady_clock::now() < deadline, failure);
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }
}
} // namespace test
