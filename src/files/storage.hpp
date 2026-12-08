#pragma once

#include <vector>
#include <span>
#include <map>
#include <string>
#include <concepts>
#include <type_traits>
#include <functional>
#include <cinttypes>

#include "mmap.hpp"

namespace file {
template<typename... Ts>
struct TypeList {};

template<std::size_t I, typename T, typename... Ts>
struct TypeAt: TypeAt<I - 1, Ts...> {};

template<typename T, typename... Ts>
struct TypeAt<0, T, Ts...> {
    using type = T;
};

template<std::size_t I, typename... Ts>
using TypeAt_t = typename TypeAt<I, Ts...>::type;

namespace detail {

template<typename... T>
struct overloaded: T... {
    using T::operator()...;
};

enum class PartitionTypes: std::int8_t{
    Array,
    Map,
};

struct Header {
    std::size_t size;
    std::size_t partition_size;
    std::size_t values_cnt;
    PartitionTypes type;
};

struct Offset {
    std::size_t offset;
};

}

template<class T>
concept TriviallyCopyable = std::is_trivially_copyable_v<T>;

template<TriviallyCopyable T>
struct ArrayPartition {
    using value_type = T;
};

template<TriviallyCopyable Key, TriviallyCopyable Value,
         std::strict_weak_order<const Key&, const Key&> Comparator = std::less<Key>>
struct MapPartition {
    using key_type    = Key;
    using mapped_type = Value;
    using key_compare = Comparator;   // контракт порядка ключей в файле
};


template<typename... TDatas>
void createKeyValueFile(const std::string& path, const TDatas&... data);

template<typename... Layouts>
class StorageReader{
public:
    StorageReader(const std::string& path, TypeList<Layouts...>);
    template<std::size_t I>
    auto getPartition();
private:

    template<typename Value>
    class AccessProxyArray{
    public: 
        std::span<const Value> operator[](std::size_t i); 
    private:
        template<typename... L>
        friend class StorageReader;

        AccessProxyArray(
            const detail::Header* header, 
            std::span<const detail::Offset> offsets, 
            std::span<const Value> data
        );

        const detail::Header* header_ = nullptr;
        std::span<const detail::Offset> offsets_;
        std::span<const Value> data_;
    };

    template<typename Key, typename Value, typename Comparator = std::less<Key>>
    class AccessProxyMap{
    public: 
        std::span<const Value> operator[](const Key& key);
    private:
        template<typename... L>
        friend class StorageReader;

        AccessProxyMap(
            const detail::Header* header, 
            std::span<const Key> keys, 
            std::span<const detail::Offset> offsets, 
            std::span<const Value> data
        );

        const detail::Header* header_ = nullptr;
        std::span<const Key> keys_;
        std::span<const detail::Offset> offsets_;
        std::span<const Value> data_;
        [[no_unique_address]] Comparator comp_{};
    };

    FileMappedMemory mapped_;
    std::vector<std::size_t> partition_offsets_;
};


}

#include "storage.ipp"