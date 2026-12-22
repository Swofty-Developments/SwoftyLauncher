#include "career.hpp"

#include <array>
#include <cstring>
#include <fstream>
#include <system_error>
#include <vector>

namespace f1m {

namespace {

// TArray<uint8>.
struct ByteArray {
    uint8_t *data;
    int32_t num, max;
};

const char SQLITE_MAGIC[16] = {'S', 'Q', 'L', 'i', 't', 'e', ' ', 'f', 'o', 'r', 'm', 'a', 't', ' ', '3', '\0'};

// Frees what is left of a TUniquePtr<TArray<uint8>> as its destructor would: the data, when the array still has it, then
// the array.
void free_image(Platform &p, const CareerSites &s, ByteArray *image)
{
    ByteArray arr{};
    uintptr_t ret = 0;
    if (!image || !p.read(reinterpret_cast<uintptr_t>(image), &arr, sizeof arr))
        return;
    if (arr.data)
        p.call(s.free, reinterpret_cast<uintptr_t>(arr.data), 0, 0, &ret);
    p.call(s.free, reinterpret_cast<uintptr_t>(image), 0, 0, &ret);
}

// The image as the game's own import has it, in FMemory: LoadImage moves the data into the database manager's file store,
// which frees it with FMemory::Free when the manager goes away.
bool game_image(Platform &p, const CareerSites &s, const void *bytes, size_t size, ByteArray **out)
{
    uintptr_t data = 0, image = 0, ret = 0;
    if (!p.call(s.malloc, size, 0, 0, &data) || !data)
        return false;
    ByteArray arr{reinterpret_cast<uint8_t *>(data), static_cast<int32_t>(size), static_cast<int32_t>(size)};
    if (p.write(data, bytes, size) && p.call(s.malloc, sizeof arr, 0, 0, &image) && image) {
        if (p.write(image, &arr, sizeof arr)) {
            *out = reinterpret_cast<ByteArray *>(image);
            return true;
        }
        p.call(s.free, image, 0, 0, &ret);
    }
    p.call(s.free, data, 0, 0, &ret);
    return false;
}

// Takes the files LoadImage left out of the store: it gives each image a new temporary name and never removes it, the
// game's own loads included, so every import would keep a whole image. The game takes a file out only when nothing has it
// open.
void drop_stored(Platform &p, const CareerSites &s, uintptr_t dbm)
{
    uintptr_t store = 0, files = 0, bits = 0, ret = 0;
    int32_t num = 0;
    if (!p.get(dbm + career::DBM_STORE, &store) || !store)
        return;
    uintptr_t map = store + career::STORE_FILES;
    if (!p.get(map, &files) || !files || !p.get(map + career::MAP_NUM, &num) || num < 0 || num > career::MAX_STORE_FILES ||
        !p.get(map + career::MAP_BITS_HEAP, &bits))
        return;
    bits = bits ? bits : map + career::MAP_BITS;
    // An entry goes away with its key, so the names are copies.
    std::vector<std::u16string> names;
    for (int32_t i = 0; i < num; i++) {
        uint32_t used = 0;
        ByteArray key{};
        if (!p.get(bits + static_cast<uintptr_t>(i / 32) * 4, &used) || !(used >> (i % 32) & 1) ||
            !p.read(files + static_cast<uintptr_t>(i) * career::FILE_SIZE, &key, sizeof key) || !key.data || key.num < 5 ||
            key.num > 1024)
            continue;
        std::u16string name(static_cast<size_t>(key.num), 0);
        if (p.read(reinterpret_cast<uintptr_t>(key.data), name.data(), name.size() * sizeof(char16_t)) &&
            name.compare(name.size() - 5, 4, u".tmp") == 0)
            names.push_back(std::move(name));
    }
    for (auto &name : names) {
        int32_t n = static_cast<int32_t>(name.size());
        ByteArray key{reinterpret_cast<uint8_t *>(name.data()), n, n};
        ByteArray *taken = nullptr;
        if (p.call(s.image_take, store, reinterpret_cast<uintptr_t>(&taken), reinterpret_cast<uintptr_t>(&key), &ret))
            free_image(p, s, taken);
    }
}

Status check_image(const void *bytes, size_t size)
{
    if (!bytes || size < sizeof SQLITE_MAGIC || std::memcmp(bytes, SQLITE_MAGIC, sizeof SQLITE_MAGIC))
        return Status::refused("the bytes are not an SQLite database image");
    if (size > career::MAX_IMAGE)
        return Status::refused("the image is larger than " + std::to_string(career::MAX_IMAGE) + " bytes");
    return Status::good();
}

Status locked_out() { return Status::busy("the save handler is busy (a save, load or import holds its lock)"); }

// The handler's database manager, with the handler's lock taken. The save state is the game's own test for a save or load
// under way, which runs on past the lock.
Status open_career(Platform &p, uintptr_t handler, uintptr_t *dbm)
{
    uint8_t state = 0;
    if (!handler || !p.get(handler + career::HANDLER_DBM, dbm) || !*dbm)
        return Status::busy("no career is loaded (the save handler has no database manager)");
    if (!p.get(handler + career::HANDLER_SAVE_STATE, &state) || state != 0)
        return Status::busy(state > career::STATE_LAST_SAVE ? "the game is loading" : "the game is saving");
    return p.try_lock(handler + career::HANDLER_LOCK) ? Status::good() : locked_out();
}

Status run_save_step(Platform &p, uintptr_t handler)
{
    uintptr_t step = 0, vtable = 0, run = 0, ret = 0;
    int32_t size = 0;
    if (!p.get(handler + career::HANDLER_SAVE_STEP + 8, &size) || size == 0 ||
        !p.get(handler + career::HANDLER_SAVE_STEP, &step) || !step)
        return Status::good();
    if (!p.get(step, &vtable) || !p.get(vtable + career::DELEGATE_EXECUTE, &run) || !p.call(run, step, 0, 0, &ret))
        return Status::failed("the game's step before a save faulted");
    return Status::good();
}

Status export_image(Platform &p, const CareerSites &s, uintptr_t dbm, ByteArray **image)
{
    uintptr_t ret = 0;
    if (!p.call(s.export_image, dbm, reinterpret_cast<uintptr_t>(image), 0, &ret))
        return Status::failed("the game's export faulted");
    return *image ? Status::good() : Status::failed("the game's export gave no image");
}

Status copy_out(Platform &p, const ByteArray &arr, const std::string &what, std::string *bytes)
{
    if (arr.num <= 0 || !arr.data || static_cast<size_t>(arr.num) > career::MAX_IMAGE)
        return Status::failed(what + " gave an image of " + std::to_string(arr.num) + " bytes");
    bytes->resize(static_cast<size_t>(arr.num));
    if (p.read(reinterpret_cast<uintptr_t>(arr.data), bytes->data(), bytes->size()))
        return Status::good();
    bytes->clear();
    return Status::failed(what + " does not read");
}

// ReleaseCache, LoadImage and RebuildCache as SaveGameHandler_ImportCareer runs them. The array stays the caller's.
Status load_image(Platform &p, const CareerSites &s, uintptr_t dbm, ByteArray *image)
{
    uintptr_t ret = 0;
    if (!p.call(s.release_cache, dbm, 0, 0, &ret))
        return Status::failed("the game's ReleaseCache faulted");
    Status st = Status::good();
    if (!p.call(s.load_image, dbm, reinterpret_cast<uintptr_t>(&image), 0, &ret))
        st = Status::failed("the game's LoadImage faulted");
    else if (!(ret & 0xff))
        st = Status::failed("the game's LoadImage refused the image");
    drop_stored(p, s, dbm);
    if (!p.call(s.rebuild_cache, dbm, 0, 0, &ret) && st.ok())
        st = Status::failed("the game's RebuildCache faulted");
    return st;
}

// The career from before an import, or when even that does not load the game's own failure step.
void put_back(Platform &p, const CareerSites &s, uintptr_t handler, uintptr_t dbm, ByteArray *before, Status *st)
{
    if (load_image(p, s, dbm, before).ok()) {
        if (!st->ok())
            st->reason += "; the career is as it was";
        return;
    }
    uintptr_t ret = 0;
    p.call(s.release_cache, dbm, 0, 0, &ret);
    p.call(s.on_load_failed, dbm, 0, 0, &ret);
    p.put<uint8_t>(handler + career::HANDLER_LOADED, 0);
    p.call(s.rebuild_cache, dbm, 0, 0, &ret);
    *st = Status::failed((st->ok() ? std::string() : st->reason + "; ") + "the career from before did not load again");
}

} // namespace

Status export_career(Platform &p, const CareerSites &s, uintptr_t handler, std::string *bytes)
{
    uintptr_t dbm = 0;
    if (Status st = open_career(p, handler, &dbm); !st.ok())
        return st;
    ByteArray *image = nullptr;
    Status st = run_save_step(p, handler);
    if (st.ok())
        st = export_image(p, s, dbm, &image);
    ByteArray arr{};
    if (st.ok() && !p.read(reinterpret_cast<uintptr_t>(image), &arr, sizeof arr))
        st = Status::failed("the game's export gave no image");
    if (st.ok())
        st = copy_out(p, arr, "the game's export", bytes);
    if (s.free)
        free_image(p, s, image);
    p.unlock(handler + career::HANDLER_LOCK);
    return st;
}

Status import_career(Platform &p, const CareerSites &s, uintptr_t handler, const void *bytes, size_t size)
{
    uintptr_t dbm = 0;
    if (Status st = check_image(bytes, size); !st.ok())
        return st;
    if (Status st = open_career(p, handler, &dbm); !st.ok())
        return st;
    ByteArray *image = nullptr, *before = nullptr;
    Status st = export_image(p, s, dbm, &before);
    if (st.ok() && !game_image(p, s, bytes, size, &image))
        st = Status::failed("the game's FMemory::Malloc did not give the image memory");
    if (st.ok()) {
        st = load_image(p, s, dbm, image);
        if (!st.ok())
            put_back(p, s, handler, dbm, before, &st);
    }
    free_image(p, s, image);
    free_image(p, s, before);
    p.unlock(handler + career::HANDLER_LOCK);
    return st;
}

Status career_to_save(Platform &p, const CareerSites &s, uintptr_t handler, const void *bytes, size_t size, std::string *file)
{
    uintptr_t dbm = 0, save = 0, name = 0, ret = 0;
    if (Status st = check_image(bytes, size); !st.ok())
        return st;
    if (Status st = open_career(p, handler, &dbm); !st.ok())
        return st;
    ByteArray *image = nullptr, *before = nullptr;
    Status st = Status::good();
    if (!p.get(handler + career::HANDLER_SAVE, &save) || !save || !p.get(handler + career::HANDLER_NAME, &name) || !name)
        st = Status::busy("no career is loaded (the save handler has no save)");
    if (st.ok())
        st = export_image(p, s, dbm, &before);
    if (st.ok() && !game_image(p, s, bytes, size, &image))
        st = Status::failed("the game's FMemory::Malloc did not give the image memory");
    if (st.ok()) {
        auto refresh = [&] { return p.call(s.save_refresh, save, dbm, name + career::NAME_STRING, &ret); };
        ByteArray out{};
        st = load_image(p, s, dbm, image);
        if (st.ok() && !refresh())
            st = Status::failed("the game's save of the received career faulted");
        // The save's two backups are the running career's; none are written.
        std::array<int32_t, 2> backups{};
        for (size_t i = 0; i < backups.size(); i++) {
            p.get(save + career::SAVE_BACKUPS[i], &backups[i]);
            p.put<int32_t>(save + career::SAVE_BACKUPS[i], 0);
        }
        if (st.ok() && (!p.call(s.save_to_memory, save, reinterpret_cast<uintptr_t>(&out), 0, &ret) || !(ret & 0xff)))
            st = Status::failed("the game did not make a save file of the received career");
        for (size_t i = 0; i < backups.size(); i++)
            p.put<int32_t>(save + career::SAVE_BACKUPS[i], backups[i]);
        if (st.ok())
            st = copy_out(p, out, "the game's save file", file);
        if (st.ok() && file->compare(0, 4, "GVAS") != 0)
            st = Status::failed("the game's save file is not one");
        if (out.data)
            p.call(s.free, reinterpret_cast<uintptr_t>(out.data), 0, 0, &ret);
        // A good save file replaces the running career whether or not that one came back.
        Status back = st;
        put_back(p, s, handler, dbm, before, &back);
        refresh();
        if (!st.ok())
            st = back;
    }
    free_image(p, s, image);
    free_image(p, s, before);
    p.unlock(handler + career::HANDLER_LOCK);
    if (!st.ok())
        file->clear();
    return st;
}

void drop_loaded(Platform &p, const CareerSites &s, uintptr_t handler)
{
    uintptr_t dbm = 0;
    if (!open_career(p, handler, &dbm).ok())
        return;
    drop_stored(p, s, dbm);
    p.unlock(handler + career::HANDLER_LOCK);
}

Status AutosaveCopy::take(const std::filesystem::path &saves, const std::filesystem::path &copy)
{
    std::error_code ec;
    saves_ = saves;
    copy_.clear();
    if (!std::filesystem::exists(saves / AUTOSAVE_FILE, ec))
        return ec ? Status::failed("the player's autosave does not read: " + ec.message()) : Status::good();
    std::filesystem::create_directories(copy.parent_path(), ec);
    std::filesystem::copy_file(saves / AUTOSAVE_FILE, copy, std::filesystem::copy_options::overwrite_existing, ec);
    if (!ec)
        written_ = std::filesystem::last_write_time(saves / AUTOSAVE_FILE, ec);
    if (ec)
        return Status::failed("the player's autosave was not kept aside: " + ec.message());
    copy_ = copy;
    return Status::good();
}

Status AutosaveCopy::put_back(bool *changed)
{
    *changed = false;
    if (copy_.empty())
        return Status::good();
    std::error_code ec;
    auto copy = std::move(copy_), to = saves_ / AUTOSAVE_FILE;
    copy_.clear();
    auto now = std::filesystem::last_write_time(to, ec);
    if (ec || now != written_) {
        *changed = true;
        ec.clear();
        std::filesystem::copy_file(copy, to, std::filesystem::copy_options::overwrite_existing, ec);
        if (ec)
            return Status::failed("the player's autosave did not go back: " + ec.message() + "; it is kept in " +
                                  copy.filename().string());
        std::filesystem::last_write_time(to, written_, ec);
    }
    std::filesystem::remove(copy, ec);
    return Status::good();
}

void remove_slot(const std::filesystem::path &saves, const std::string &slot)
{
    std::error_code ec;
    std::filesystem::remove(saves / (slot + ".sav"), ec);
}

Status write_slot(const std::filesystem::path &saves, const std::string &slot, const std::string &file)
{
    std::error_code ec;
    std::filesystem::create_directories(saves, ec);
    auto to = saves / (slot + ".sav"), tmp = saves / (slot + ".sav.tmp");
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        f.write(file.data(), static_cast<std::streamsize>(file.size()));
        f.close();
        if (!f) {
            std::filesystem::remove(tmp, ec);
            return Status::failed("the save file did not write");
        }
    }
    std::filesystem::rename(tmp, to, ec);
    if (!ec)
        return Status::good();
    Status st = Status::failed("the save file did not move into place: " + ec.message());
    std::filesystem::remove(tmp, ec);
    return st;
}

namespace {

// An FString in the game's own memory (FMemory::Malloc), so the game may free it: {data, num, max}, num counting the
// terminating 0.
bool game_fstring(Platform &p, const SlotSites &s, const std::string &text, uint8_t out[career::FSTRING_SIZE])
{
    std::u16string wide(text.begin(), text.end());
    wide.push_back(0);
    size_t bytes = wide.size() * sizeof(char16_t);
    uintptr_t data = 0;
    if (!p.call(s.malloc, bytes, 8, 0, &data) || !data || !p.write(data, wide.data(), bytes))
        return false;
    int32_t n = static_cast<int32_t>(wide.size());
    std::memcpy(out, &data, 8);
    std::memcpy(out + 8, &n, 4);
    std::memcpy(out + 12, &n, 4);
    return true;
}

} // namespace

std::string slot_for(std::string_view name)
{
    if (name.empty() || name.size() > career::MAX_SLOT_NAME)
        return {};
    for (char c : name)
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-'))
            return {};
    return career::SLOT_PREFIX + std::string(name);
}

Status start_save(Platform &p, const SlotSites &s, uintptr_t handler, const std::string &slot)
{
    uint8_t state = 0;
    if (!handler || !p.get(handler + career::HANDLER_SAVE_STATE, &state))
        return Status::refused("no career is loaded (the save handler does not read)");
    if (state != 0)
        return Status::busy("the game is saving");
    uint8_t name[career::OPTIONAL_STRING_SIZE] = {};
    uint8_t delegate[career::DELEGATE_SIZE] = {};
    if (!game_fstring(p, s, slot, name))
        return Status::failed("the game's FMemory::Malloc did not give the slot name memory");
    name[career::OPTIONAL_SET] = 1;
    uintptr_t ret = 0;
    if (!p.call4(s.save, handler, reinterpret_cast<uintptr_t>(name), career::SAVE_KIND_CAREER,
                 reinterpret_cast<uintptr_t>(delegate), &ret))
        return Status::failed("SaveGameHandler_SaveSlot faulted");
    if (!p.get(handler + career::HANDLER_SAVE_STATE, &state) || state == 0)
        return Status::refused("the game did not start the save");
    return Status::good();
}

Status start_load(Platform &p, const SlotSites &s, uintptr_t world, const std::string &slot)
{
    if (!world)
        return Status::refused("the game has no world to load into");
    std::vector<uint8_t> params(career::START_PARAMS_SIZE, 0);
    uint8_t name[career::FSTRING_SIZE] = {};
    if (!game_fstring(p, s, slot, name))
        return Status::failed("the game's FMemory::Malloc did not give the slot name memory");
    uintptr_t at = reinterpret_cast<uintptr_t>(params.data()), ret = 0;
    bool ok =
        p.call4(s.load_params, at, reinterpret_cast<uintptr_t>(name), 0, 0, &ret) && p.call(s.start_game, world, at, 0, &ret);
    uintptr_t data = 0;
    std::memcpy(&data, name, 8);
    p.call(s.free, data, 0, 0, &ret);
    for (uintptr_t off : career::START_PARAMS_STRINGS) {
        std::memcpy(&data, params.data() + off, 8);
        if (data)
            p.call(s.free, data, 0, 0, &ret);
    }
    return ok ? Status::good() : Status::failed("GameStartParams_InitLoad or GameFlow_StartGame faulted");
}

} // namespace f1m
