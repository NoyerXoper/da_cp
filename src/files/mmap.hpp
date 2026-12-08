#pragma once

#include <memory>
#include <string>

#if defined(__unix__) || (defined(__APPLE__) && defined(__MACH__))
#define PLATFORM_POSIX 1
#elif defined(_WIN32)
#define PLATFORM_POSIX 0
#else
#error "Unsupported platform"
#endif

namespace file {

namespace detail {

struct MemoryHandle_t;
using MemoryHandle = std::unique_ptr<MemoryHandle_t>;

struct FileHandle_t;
using FileHandle = std::unique_ptr<FileHandle_t>;

}

enum class OpenFlags: int{
    Read = 1,
    Write = 2,
    WriteRead = 3
};

enum class AccessPreference: int {
    Default,
    Seq,
    Random,
    WillNeed
};

class FileMappedMemory {
public:
    FileMappedMemory() noexcept;

    FileMappedMemory(const FileMappedMemory&) = delete;
    FileMappedMemory(FileMappedMemory&& moved) noexcept;

    FileMappedMemory(const std::string& path, OpenFlags flags);

    FileMappedMemory& operator=(const FileMappedMemory&) = delete;
    FileMappedMemory& operator=(FileMappedMemory&& moved) noexcept;

    void* data() noexcept;
    const void* data() const noexcept;

    std::size_t size() const noexcept;

    void truncate(std::size_t size);

    void sync() const;

    bool advice(AccessPreference pref, std::size_t offset, std::size_t size) const;

    ~FileMappedMemory() noexcept;

    static void swap(FileMappedMemory& fst, FileMappedMemory& snd) noexcept;

private:
    detail::MemoryHandle memory_;
    detail::FileHandle file_;
    OpenFlags flags_ = OpenFlags::Read;
};

};