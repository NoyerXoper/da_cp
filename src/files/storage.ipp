#include "storage.hpp"

#include <ranges>
#include <algorithm>
#include <concepts>
#include <cstring>
#include <cassert>
#include <format>
#include <stdexcept>
#include <utility>

namespace file {

namespace {
std::size_t align_up(std::size_t x, std::size_t align) {
    return (x + align - 1) / align * align;
}

template<typename Range>
concept TrivialRange = 
    std::ranges::contiguous_range<Range>
    && std::ranges::sized_range<Range>
    && TriviallyCopyable<std::ranges::range_value_t<Range>>;

template<typename Layout>
consteval detail::PartitionTypes getType() {
    constexpr bool isMap = requires {
        typename Layout::key_type;
        typename Layout::mapped_type;
    };

    constexpr bool isArray = requires {
        typename Layout::value_type;
    };

    static_assert(isArray ^ isMap && "incorrect layout");

    return isMap ? detail::PartitionTypes::Map : detail::PartitionTypes::Array;
}

template<typename Layout>
std::size_t section_values_offset(const detail::Header* header) {
    if constexpr (getType<Layout>() == detail::PartitionTypes::Map) {
        using Key   = typename Layout::key_type;
        using Value = typename Layout::mapped_type;
        return align_up(sizeof(detail::Header), alignof(Key))
             + align_up(header->size * sizeof(Key), alignof(detail::Offset))
             + align_up(header->size * sizeof(detail::Offset), alignof(Value));
    } else {
        using Value = typename Layout::value_type;
        return align_up(sizeof(detail::Header), alignof(detail::Offset))
             + align_up(header->size * sizeof(detail::Offset), alignof(Value));
    }
}
}

template<typename... TDatas>
void createKeyValueFile(const std::string& path, const TDatas&... data) {
    using namespace detail;
    FileMappedMemory mapped(path, OpenFlags::Write);
    std::vector<std::size_t> section_sizes{};
    auto size_actions = overloaded{
        [&]<typename Range, class Alloc>(
            const std::vector<Range, Alloc>& vec
        ){
            using T = std::ranges::range_value_t<Range>;
            section_sizes.push_back(align_up(sizeof(Header), alignof(Offset)));
            section_sizes.push_back(align_up(sizeof(Offset) * vec.size(), alignof(T)));
            std::size_t size_of_values = std::ranges::fold_left(vec | std::views::transform(std::ranges::size), 0ull, std::plus{});
            section_sizes.push_back(align_up(sizeof(T) * size_of_values, alignof(Header)));
        },
        [&]<TriviallyCopyable Key, TrivialRange Range, class Comparator, class Alloc>(
            const std::map<Key, Range, Comparator, Alloc>& map
        ){
            using T = std::ranges::range_value_t<Range>;
            section_sizes.push_back(align_up(sizeof(Header), alignof(Key)));
            section_sizes.push_back(align_up(sizeof(Key) * map.size(), alignof(Offset)));
            section_sizes.push_back(align_up(sizeof(Offset) * map.size(), alignof(T)));
            std::size_t size_of_values = std::ranges::fold_left(
                map | std::views::transform([](auto&& v) { return std::ranges::size(v.second); }),
                0ull, std::plus{});
            section_sizes.push_back(align_up(sizeof(T) * size_of_values, alignof(Header)));
        }
    };
    (size_actions(data), ...);
    std::size_t file_size = std::ranges::fold_left(section_sizes, 0ull, std::plus{});
    mapped.truncate(file_size);
    mapped.advice(AccessPreference::Seq, 0, file_size);
    std::byte* raw_memory = reinterpret_cast<std::byte*>(mapped.data());
    std::size_t curr_offset = 0;
    std::size_t writen = 0;
    auto write_actions = overloaded{
        [&]<TrivialRange Range, class Alloc>(
            const std::vector<Range, Alloc>& vec
        ){
            // header | offset | values
            using Value = std::ranges::range_value_t<Range>;

            std::size_t header_offset = writen;
            std::size_t offset_offset = header_offset + section_sizes[curr_offset];
            std::size_t values_offset = offset_offset + section_sizes[curr_offset + 1];

            Header* header = reinterpret_cast<Header*>(raw_memory + header_offset);
            Offset* offsets = reinterpret_cast<Offset*>(raw_memory + offset_offset);
            Value* values = reinterpret_cast<Value*>(raw_memory + values_offset);

            // header
            header->size = vec.size();

            std::size_t offset_running = 0;

            // offsets
            for(auto& r: vec) {
                offsets->offset = offset_running;
                offset_running += std::ranges::size(r);
                ++offsets;
            }
            // values
            for (auto& r: vec) {
                std::memcpy(values, std::ranges::data(r), std::ranges::size(r) * sizeof(Value));
                values += std::ranges::size(r);
            }
            std::size_t partition_size = 0;
            for (int i = 0; i < 3; ++i) {
                partition_size += section_sizes[curr_offset + i];
            }
            header->partition_size = partition_size;
            header->type = PartitionTypes::Array;
            header->values_cnt = offset_running;
            writen += partition_size;
            curr_offset += 3;
        },
        [&]<TriviallyCopyable Key, TrivialRange Range, class Comparator, class Alloc>(
            const std::map<Key, Range, Comparator, Alloc>& map
        ){
            // header | keys | offset | values
            using Value = std::ranges::range_value_t<Range>;

            std::size_t header_offset = writen;
            std::size_t keys_offset = header_offset + section_sizes[curr_offset];
            std::size_t offset_offset = keys_offset + section_sizes[curr_offset + 1];
            std::size_t values_offset = offset_offset + section_sizes[curr_offset + 2];

            Header* header = reinterpret_cast<Header*>(raw_memory + header_offset);
            Key* keys = reinterpret_cast<Key*>(raw_memory + keys_offset);
            Offset* offsets = reinterpret_cast<Offset*>(raw_memory + offset_offset);
            Value* values = reinterpret_cast<Value*>(raw_memory + values_offset);

            // header
            header->size = map.size();

            // keys
            std::size_t i = 0;
            for (auto& [key, r]: map) {
                keys[i] = key;
                ++i;
            }

            // offsets
            std::size_t offset_running = 0;
            for(auto& [key, r]: map) {
                offsets->offset = offset_running;
                offset_running += std::ranges::size(r);
                ++offsets;
            }
            
            // values
            for (auto& [key, r]: map) {
                std::memcpy(values, std::ranges::data(r), std::ranges::size(r) * sizeof(Value));
                values += std::ranges::size(r);
            }

            std::size_t partition_size = 0;
            for (int i = 0; i < 4; ++i) {
                partition_size += section_sizes[curr_offset + i];
            }
            header->partition_size = partition_size;
            header->type = PartitionTypes::Map;
            header->values_cnt = offset_running;
            writen += partition_size;
            curr_offset += 4;
        }
    };
    (write_actions(data), ...);
}

template<typename... Layouts>
StorageReader<Layouts...>::StorageReader(const std::string& path, TypeList<Layouts...>): mapped_(path, OpenFlags::Read) {
    constexpr std::array types{getType<Layouts>()...};
    const std::byte* raw_memory = reinterpret_cast<const std::byte*>(mapped_.data());
    std::size_t offset = 0;

    while(offset < mapped_.size()) {
        const std::size_t idx = partition_offsets_.size();
        if (idx >= types.size()) {
            throw std::runtime_error("Incorrect number of layouts");
        }
        const detail::Header* header = reinterpret_cast<const detail::Header*>(raw_memory + offset);
        if (types[idx] != header->type) {
            throw std::logic_error(std::format("Incorrect type of layout at {}", idx));
        }
        partition_offsets_.push_back(offset);
        offset += header->partition_size;
    }

    if (partition_offsets_.size() != sizeof...(Layouts)) {
        throw std::runtime_error("Incorrect number of layouts");
    }

    [&]<std::size_t... Is>(std::index_sequence<Is...>) {
        (
            [&]<std::size_t I>() {
                using Layout = TypeAt_t<I, Layouts...>;
                const detail::Header* header = reinterpret_cast<const detail::Header*>(
                    raw_memory + partition_offsets_[I]);

                const std::size_t values_off = section_values_offset<Layout>(header);

                mapped_.advice(AccessPreference::WillNeed,
                               partition_offsets_[I], values_off);
                mapped_.advice(AccessPreference::Random,
                               partition_offsets_[I] + values_off,
                               header->partition_size - values_off);
            }.template operator()<Is>(),
            ...
        );
    }(std::index_sequence_for<Layouts...>{});
}

template<typename... Layouts>
template<std::size_t I>
auto StorageReader<Layouts...>::getPartition() {
    using Layout = TypeAt_t<I, Layouts...>;
    const std::byte* raw_memory =
        reinterpret_cast<const std::byte*>(mapped_.data()) + partition_offsets_[I];

    if constexpr (getType<Layout>() == detail::PartitionTypes::Map) {
        using Key   = typename Layout::key_type;
        using Value = typename Layout::mapped_type;

        const detail::Header* header = reinterpret_cast<const detail::Header*>(raw_memory);

        const std::size_t header_size = align_up(sizeof(detail::Header), alignof(Key));
        const std::size_t keys_size    = align_up(header->size * sizeof(Key), alignof(detail::Offset));
        const std::size_t offsets_size = align_up(header->size * sizeof(detail::Offset), alignof(Value));

        const Key* keys =
            reinterpret_cast<const Key*>(raw_memory + header_size);
        const detail::Offset* offsets =
            reinterpret_cast<const detail::Offset*>(raw_memory + header_size + keys_size);
        const Value* values =
            reinterpret_cast<const Value*>(raw_memory + header_size + keys_size + offsets_size);

        return AccessProxyMap<Key, Value, typename Layout::key_compare>(
            header,
            std::span<const Key>(keys, header->size),
            std::span<const detail::Offset>(offsets, header->size),
            std::span<const Value>(values, header->values_cnt));
    } else {
        using Value = typename Layout::value_type;

        const detail::Header* header = reinterpret_cast<const detail::Header*>(raw_memory);

        const std::size_t header_size  = align_up(sizeof(detail::Header), alignof(detail::Offset));
        const std::size_t offsets_size = align_up(header->size * sizeof(detail::Offset), alignof(Value));

        const detail::Offset* offsets =
            reinterpret_cast<const detail::Offset*>(raw_memory + header_size);
        const Value* values =
            reinterpret_cast<const Value*>(raw_memory + header_size + offsets_size);

        return AccessProxyArray<Value>(
            header,
            std::span<const detail::Offset>(offsets, header->size),
            std::span<const Value>(values, header->values_cnt));
    }
}

template<typename... Layouts>
template<typename Value>
StorageReader<Layouts...>::AccessProxyArray<Value>::AccessProxyArray(
    const detail::Header* header,
    std::span<const detail::Offset> offsets,
    std::span<const Value> data)
    : header_(header), offsets_(offsets), data_(data) {}

template<typename... Layouts>
template<typename Value>
std::span<const Value>
StorageReader<Layouts...>::AccessProxyArray<Value>::operator[](std::size_t i) {
    if (i >= offsets_.size()) {
        throw std::out_of_range("partition index out of range");
    }
    const std::size_t begin = offsets_[i].offset;
    const std::size_t end   = (i + 1 < offsets_.size()) ? offsets_[i + 1].offset
                                                        : data_.size();
    return data_.subspan(begin, end - begin);
}

template<typename... Layouts>
template<typename Key, typename Value, typename Comparator>
StorageReader<Layouts...>::AccessProxyMap<Key, Value, Comparator>::AccessProxyMap(
    const detail::Header* header,
    std::span<const Key> keys,
    std::span<const detail::Offset> offsets,
    std::span<const Value> data)
    : header_(header), keys_(keys), offsets_(offsets), data_(data) {}

template<typename... Layouts>
template<typename Key, typename Value, typename Comparator>
std::span<const Value>
StorageReader<Layouts...>::AccessProxyMap<Key, Value, Comparator>::operator[](const Key& key) {
    const auto it = std::ranges::lower_bound(keys_, key, comp_);
    if (it == keys_.end() || comp_(key, *it)) {
        throw std::out_of_range("no such key in partition");
    }
    const std::size_t i     = static_cast<std::size_t>(it - keys_.begin());
    const std::size_t begin = offsets_[i].offset;
    const std::size_t end   = (i + 1 < offsets_.size()) ? offsets_[i + 1].offset
                                                        : data_.size();
    return data_.subspan(begin, end - begin);
}


}