#include "ue.hpp"

namespace f1m {

std::string Reflection::name(uint32_t index, uint32_t number) const
{
    uint32_t block = index >> 16, offset = (index & 0xffff) * ue::ENTRY_STRIDE;
    if (block >= ue::MAX_BLOCKS)
        return {};
    uintptr_t base = 0;
    uint16_t header = 0;
    if (!p_.get(names_ + ue::POOL_BLOCKS + block * 8, &base) || !base || !p_.get(base + offset, &header))
        return {};
    size_t len = header >> 6;
    bool wide = header & 1;
    if (!len || offset + 2 + len * (wide ? 2 : 1) > ue::BLOCK_BYTES)
        return {};
    std::string out;
    if (wide) {
        std::u16string w(len, u'\0');
        if (!p_.read(base + offset + 2, w.data(), len * 2))
            return {};
        for (char16_t c : w)
            out.push_back(c < 0x80 ? static_cast<char>(c) : '?');
    } else {
        out.resize(len);
        if (!p_.read(base + offset + 2, out.data(), len))
            return {};
    }
    if (number)
        out += "_" + std::to_string(number - 1);
    return out;
}

std::string Reflection::object_name(uintptr_t obj) const
{
    uint32_t fname[2];
    return obj && p_.read(obj + ue::OBJ_NAME, fname, sizeof fname) ? name(fname[0], fname[1]) : std::string();
}

std::string Reflection::class_name(uintptr_t obj) const
{
    uintptr_t cls = 0;
    return obj && p_.get(obj + ue::OBJ_CLASS, &cls) && cls ? object_name(cls) : std::string();
}

int32_t Reflection::count() const
{
    int32_t n = 0;
    return p_.get(objects_ + ue::ARRAY_COUNT, &n) && n > 0 ? n : 0;
}

uintptr_t Reflection::object(int32_t i) const
{
    uintptr_t chunks = 0, chunk = 0, obj = 0;
    if (i < 0 || !p_.get(objects_ + ue::ARRAY_OBJECTS, &chunks) || !chunks)
        return 0;
    auto u = static_cast<uint32_t>(i);
    if (!p_.get(chunks + (u / ue::CHUNK_ITEMS) * 8, &chunk) || !chunk)
        return 0;
    return p_.get(chunk + (u % ue::CHUNK_ITEMS) * ue::ITEM_SIZE, &obj) ? obj : 0;
}

uintptr_t Reflection::find_by_class(std::string_view cls) const
{
    int32_t n = count();
    for (int32_t i = 0; i < n; i++) {
        uintptr_t obj = object(i);
        if (!obj || class_name(obj) != cls)
            continue;
        if (object_name(obj).rfind("Default__", 0) == 0)
            continue;
        return obj;
    }
    return 0;
}

std::optional<uint32_t> Reflection::find_name(std::string_view text) const
{
    uint32_t current = 0, cursor = 0;
    if (!p_.get(names_ + ue::POOL_CURRENT_BLOCK, &current) || !p_.get(names_ + ue::POOL_CURSOR, &cursor) ||
        current >= ue::MAX_BLOCKS)
        return std::nullopt;
    for (uint32_t b = 0; b <= current; b++) {
        uintptr_t base = 0;
        if (!p_.get(names_ + ue::POOL_BLOCKS + b * 8, &base) || !base)
            continue;
        uint32_t end = b == current ? cursor : ue::BLOCK_BYTES;
        for (uint32_t off = 0; off + 2 <= end;) {
            uint16_t header = 0;
            if (!p_.get(base + off, &header))
                break;
            size_t len = header >> 6;
            bool wide = header & 1;
            if (!len)
                break;
            size_t bytes = 2 + len * (wide ? 2 : 1);
            if (!wide && len == text.size()) {
                std::string s(len, '\0');
                if (p_.read(base + off + 2, s.data(), len) && s == text)
                    return (b << 16) | (off / ue::ENTRY_STRIDE);
            }
            off += static_cast<uint32_t>((bytes + ue::ENTRY_STRIDE - 1) & ~static_cast<size_t>(ue::ENTRY_STRIDE - 1));
        }
    }
    return std::nullopt;
}

} // namespace f1m
