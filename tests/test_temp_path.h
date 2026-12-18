#ifndef TAIYIN_TEST_TEMP_PATH_H
#define TAIYIN_TEST_TEMP_PATH_H

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <stdexcept>
#include <string>
#include <sys/stat.h>
#if defined(_WIN32)
#include <direct.h>
#include <io.h>
#include <process.h>
#else
#include <unistd.h>
#endif

namespace taiyin_test {

inline std::string temp_root() {
#if defined(_WIN32)
    const char* root = std::getenv("TEMP");
    if (!root || !*root) root = std::getenv("TMP");
    std::string path = root && *root ? root : ".";
    std::replace(path.begin(), path.end(), '\\', '/');
#else
    const char* root = std::getenv("TMPDIR");
    std::string path = root && *root ? root : "/tmp";
#endif
    if (path.back() != '/') path += '/';
    return path;
}

inline std::string next_temp_path(const std::string& prefix, const std::string& suffix) {
    static std::atomic<unsigned long> sequence(0);
#if defined(_WIN32)
    const long pid = _getpid();
#else
    const long pid = static_cast<long>(getpid());
#endif
    return temp_root() + prefix + "-" + std::to_string(pid) + "-"
        + std::to_string(sequence.fetch_add(1, std::memory_order_relaxed)) + suffix;
}

inline std::string make_temp_directory(const std::string& prefix) {
    for (int attempt = 0; attempt < 128; ++attempt) {
        const std::string path = next_temp_path(prefix, "");
#if defined(_WIN32)
        if (_mkdir(path.c_str()) == 0) return path;
#else
        if (mkdir(path.c_str(), 0700) == 0) return path;
#endif
        if (errno != EEXIST) break;
    }
    throw std::runtime_error("could not create temporary test directory: " + prefix);
}

inline std::string make_temp_file(const std::string& prefix, const std::string& suffix = "") {
    for (int attempt = 0; attempt < 128; ++attempt) {
        const std::string path = next_temp_path(prefix, suffix);
#if defined(_WIN32)
        const int fd = _open(path.c_str(), _O_CREAT | _O_EXCL | _O_WRONLY | _O_BINARY,
            _S_IREAD | _S_IWRITE);
        if (fd >= 0) { _close(fd); return path; }
#else
        const int fd = open(path.c_str(), O_CREAT | O_EXCL | O_WRONLY, 0600);
        if (fd >= 0) { close(fd); return path; }
#endif
        if (errno != EEXIST) break;
    }
    throw std::runtime_error("could not create temporary test file: " + prefix);
}

inline std::string make_unused_path(const std::string& prefix, const std::string& suffix = "") {
    const std::string path = make_temp_file(prefix, suffix);
    if (std::remove(path.c_str()) != 0) {
        throw std::runtime_error("could not remove temporary test file: " + path);
    }
    return path;
}

inline void remove_directory(const char* path) {
#if defined(_WIN32)
    _rmdir(path);
#else
    rmdir(path);
#endif
}

}  // namespace taiyin_test

#endif
