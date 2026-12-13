#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "platform.hpp"

// The reflection layer over the game's UE 5.1 globals (rows ue.guobjectarray and ue.name_pool), read through the
// platform so a bad pointer is a failed read, never a fault: names out of the name pool, and objects out of the object
// array by their class's name. Layouts from the RE lane (sites.md, "UE basics").
namespace f1m {

namespace ue {
// FNamePool: Blocks after the lock, the current block and its cursor; blocks of 0x20000 bytes, entries 2-aligned.
inline constexpr uintptr_t POOL_CURRENT_BLOCK = 0x8, POOL_CURSOR = 0xc, POOL_BLOCKS = 0x10;
inline constexpr uint32_t BLOCK_BYTES = 0x20000, ENTRY_STRIDE = 2, MAX_BLOCKS = 8192;
// FUObjectArray's TUObjectArray: chunk table, element count; 64K items of 0x18 bytes per chunk.
inline constexpr uintptr_t ARRAY_OBJECTS = 0x10, ARRAY_COUNT = 0x24;
inline constexpr uint32_t CHUNK_ITEMS = 64 * 1024, ITEM_SIZE = 0x18;
// UObjectBase.
inline constexpr uintptr_t OBJ_CLASS = 0x10, OBJ_NAME = 0x18, OBJ_OUTER = 0x20;
} // namespace ue

class Reflection {
public:
    Reflection(Platform &p, uintptr_t objects, uintptr_t names) : p_(p), objects_(objects), names_(names) {}

    // The text of an FName (comparison index and number), "" when it does not read.
    std::string name(uint32_t index, uint32_t number = 0) const;
    // An object's own name and its class's name.
    std::string object_name(uintptr_t obj) const;
    std::string class_name(uintptr_t obj) const;
    // How many slots the object array has now.
    int32_t count() const;
    // The object in slot i, 0 for an empty slot or a failed read.
    uintptr_t object(int32_t i) const;
    // The first live object of the class with this name (the class's own name, without its U prefix), skipping the
    // class default object; 0 for none.
    uintptr_t find_by_class(std::string_view cls) const;
    // The comparison index of a name already in the pool, for calls that take an FName.
    std::optional<uint32_t> find_name(std::string_view text) const;

private:
    Platform &p_;
    uintptr_t objects_, names_;
};

} // namespace f1m
