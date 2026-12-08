#include "mmap.hpp"

#include <stdexcept>
#include <format>
#include <utility>

// win-api part is AI generated, unix is hand-written.
#if PLATFORM_POSIX
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#else
#include <windows.h>
#endif


namespace file {
namespace {
#if PLATFORM_POSIX
int to_posix_file(OpenFlags flags) {
    switch(flags) {
        case OpenFlags::Read:
            return O_RDONLY;
        case OpenFlags::Write:
            return O_RDWR | O_CREAT;
        case OpenFlags::WriteRead:
            return O_RDWR | O_CREAT;
    };
    std::unreachable();
}

int to_posix_mmap(OpenFlags flags) {
    switch(flags) {
        case OpenFlags::Read:
            return PROT_READ;
        case OpenFlags::Write:
            return PROT_WRITE;
        case OpenFlags::WriteRead:
            return PROT_READ | PROT_WRITE;
    };
    std::unreachable();
}

int to_posix_access(AccessPreference pref) {
    switch(pref) {
        case AccessPreference::Default:
            return MADV_NORMAL;
        case AccessPreference::Seq:
            return MADV_SEQUENTIAL;
        case AccessPreference::Random:
            return MADV_RANDOM;
        case AccessPreference::WillNeed:
            return MADV_WILLNEED;
    };
    std::unreachable();
}

#else
DWORD to_win_access(OpenFlags flags) {
    switch(flags) {
        case OpenFlags::Read:
            return GENERIC_READ;
        case OpenFlags::Write:
            return GENERIC_WRITE;
        case OpenFlags::WriteRead:
            return GENERIC_READ | GENERIC_WRITE;
    };
    std::unreachable();
}

DWORD to_win_open(OpenFlags flags) {
    return flags == OpenFlags::Read ? OPEN_EXISTING : OPEN_ALWAYS;
}

DWORD to_win_prot(OpenFlags flags) {
    switch(flags) {
        case OpenFlags::Read:
            return PAGE_READONLY;
        case OpenFlags::Write:
        case OpenFlags::WriteRead:
            return PAGE_READWRITE;
    };
    std::unreachable();
}

DWORD to_win_view(OpenFlags flags) {
    return flags == OpenFlags::Read ? FILE_MAP_READ : FILE_MAP_WRITE;
}
#endif
}
namespace detail {
#if PLATFORM_POSIX
struct MemoryHandle_t {
    void* data;
    std::size_t size;

    ~MemoryHandle_t() noexcept {
        munmap(data, size);
    }
};

struct FileHandle_t {
    int fd;
    ~FileHandle_t() noexcept {
        close(fd);
    }
};

#else
struct MemoryHandle_t {
    void* data = nullptr;
    HANDLE handle = nullptr;
    std::size_t size = 0;

    ~MemoryHandle_t() noexcept {
        if (data)   UnmapViewOfFile(data);
        if (handle) CloseHandle(handle);
    }
};

struct FileHandle_t {
    HANDLE fd;
    ~FileHandle_t() noexcept {
        if (fd) CloseHandle(fd);
    }
};

static MemoryHandle map_view(HANDLE file, std::size_t size, OpenFlags flags) {
    MemoryHandle handle = std::make_unique<MemoryHandle_t>();   // поля обнулены
    handle->handle = CreateFileMappingA(file, nullptr, to_win_prot(flags),
                                       static_cast<DWORD>(size >> 32),
                                       static_cast<DWORD>(size), nullptr);
    if (!handle->handle) {
        throw std::runtime_error(std::format("Couldn't create file mapping: {}", GetLastError()));
    }
    handle->data = MapViewOfFile(handle->handle, to_win_view(flags), 0, 0, 0);
    if (!handle->data) {
        throw std::runtime_error(std::format("Couldn't map view of file: {}", GetLastError()));
    }
    handle->size = size;
    return handle;
}
#endif
}

FileMappedMemory::FileMappedMemory() noexcept = default;

FileMappedMemory::FileMappedMemory(const std::string& path, OpenFlags flags) {
    flags_ = flags;
#if PLATFORM_POSIX
    int file_flags = to_posix_file(flags);
    int map_flags = to_posix_mmap(flags);
    int fd = open(path.c_str(), file_flags, 0644);
    if (fd == -1) {
        throw std::runtime_error(std::format("Couldn't open the file: {}", path));
    }
    struct stat file_stat;
    if (fstat(fd, &file_stat) != 0) {
        throw std::runtime_error(std::format("Couldn't read the stats of a file: {}", path));
    }
    file_ = std::make_unique<detail::FileHandle_t>(fd);
    std::size_t size = file_stat.st_size;

    if (size == 0) {
        return;
    }

    void* memory = mmap(nullptr, size, map_flags, MAP_SHARED, fd, 0);

    if (memory == MAP_FAILED) {
        throw std::runtime_error(std::format("Couldn't mmap the file: {}", path));
    }

    memory_ = std::make_unique<detail::MemoryHandle_t>(memory, size);
    //madvise(memory, size, to_posix_access(pref_));
#else
    HANDLE hFile = CreateFileA(path.c_str(), to_win_access(flags), FILE_SHARE_READ,
                               nullptr, to_win_open(flags), FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) {
        throw std::runtime_error(std::format("Couldn't open the file: {}", GetLastError()));
    }
    file_ = std::make_unique<detail::FileHandle_t>(hFile);

    LARGE_INTEGER file_size{};
    if (!GetFileSizeEx(hFile, &file_size)) {
        throw std::runtime_error(std::format("Couldn't read the stats of a file: {}", GetLastError()));
    }
    if (file_size.QuadPart == 0) {
        return;
    }
    memory_ = detail::map_view(hFile, static_cast<std::size_t>(file_size.QuadPart), flags);
#endif
}

FileMappedMemory::~FileMappedMemory() noexcept {
    // best-effort сброс перед munmap: деструктор noexcept — об ошибке сообщить
    // некому, поэтому молчим. Гарантию durability даёт только явный sync().
    if (!memory_ || flags_ == OpenFlags::Read) {
        return;
    }
#if PLATFORM_POSIX
    ::msync(memory_->data, memory_->size, MS_SYNC);
#else
    FlushViewOfFile(memory_->data, 0);
#endif
}

FileMappedMemory::FileMappedMemory(FileMappedMemory&& moved) noexcept: 
    memory_(std::move(moved.memory_)),
    file_(std::move(moved.file_)),
    flags_(std::exchange(moved.flags_, OpenFlags::Read))
{}

FileMappedMemory& FileMappedMemory::operator=(FileMappedMemory&& moved) noexcept {
    using namespace std;
    if (this == &moved) {
        return *this;
    }
    FileMappedMemory obj = std::move(moved);
    swap(*this, obj);
    return *this;
}

void FileMappedMemory::swap(FileMappedMemory& fst, FileMappedMemory& snd) noexcept {
    std::swap(fst.memory_, snd.memory_); 
    std::swap(fst.file_, snd.file_); 
    std::swap(fst.flags_, snd.flags_); 
}

void* FileMappedMemory::data() noexcept {
    return memory_ ? memory_->data : nullptr;
}

const void* FileMappedMemory::data() const noexcept {
    return memory_ ? memory_->data : nullptr;
}

std::size_t FileMappedMemory::size() const noexcept {
    return memory_ ? memory_->size : 0;
}

void FileMappedMemory::truncate(std::size_t size) {
    if (!file_) {
        throw std::logic_error("truncate on empty/moved-from FileMappedMemory");
    }
#if PLATFORM_POSIX
    if (memory_ && size == memory_->size) {
        return;
    }

    if (size == 0) {
        // содержимое выбрасывается целиком — sync не нужен
        if (::ftruncate(file_->fd, 0) == -1) {
            throw std::runtime_error("Couldn't truncate the file.");
        }
        memory_.reset();
        return;
    }

    // уже записанное — на диск ДО ремапа. Бросок (EIO) здесь оставляет
    // состояние нетронутым: strong-guarantee сохраняется.
    sync();

    detail::MemoryHandle pending = std::make_unique<detail::MemoryHandle_t>(nullptr, 0);
    pending->data = ::mmap(nullptr, size, to_posix_mmap(flags_), MAP_SHARED, file_->fd, 0);
    if (pending->data == MAP_FAILED) {
        throw std::runtime_error("Couldn't mmap file.");
    }
    pending->size = size;

    if (::ftruncate(file_->fd, size) == -1) {
        throw std::runtime_error("Couldn't truncate the file.");
    }

    memory_ = std::move(pending);
    //::madvise(memory_->data, memory_->size, to_posix_access(pref_));
#else
    if (memory_ && flags_ != OpenFlags::Read) {
        FlushViewOfFile(memory_->data, 0);     // best-effort до пересоздания окна
    }
    memory_.reset();

    LARGE_INTEGER end{};
    end.QuadPart = static_cast<LONGLONG>(size);
    if (!SetFilePointerEx(file_->fd, end, nullptr, FILE_BEGIN) || !SetEndOfFile(file_->fd)) {
        throw std::runtime_error(std::format("Couldn't truncate the file: {}", GetLastError()));
    }
    if (size == 0) {
        return;
    }

    memory_ = detail::map_view(file_->fd, size, flags_);
#endif
}

void FileMappedMemory::sync() const {
    if (!memory_) {
        return;
    }
#if PLATFORM_POSIX
    if (::msync(memory_->data, memory_->size, MS_SYNC) == -1) {
        throw std::runtime_error("Couldn't sync the file.");
    }
#else
    if (!FlushViewOfFile(memory_->data, 0)) {
        throw std::runtime_error(std::format("Couldn't sync the file: {}", GetLastError()));
    }
#endif
}

bool FileMappedMemory::advice(AccessPreference pref, std::size_t offset, std::size_t size) const {
    if (!memory_) {
        return false;
    }
#if PLATFORM_POSIX
    const long page = ::sysconf(_SC_PAGESIZE);
    const std::size_t aoff = offset & ~static_cast<std::size_t>(page - 1);
    void* addr = static_cast<std::byte*>(memory_->data) + aoff;
    return ::madvise(addr, (offset - aoff) + size, to_posix_access(pref)) == 0;
#else
    return true;
#endif
}

}
