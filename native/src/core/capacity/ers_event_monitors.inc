// Included by plans_ers_use_data.cpp inside its anonymous namespace, after EXTENSIONS.
//
// The ERS use data owner's two event monitors (Steam 1.0.145): the scenery one at +0xe8 (vtable 0x145795880) and
// VehicleToVehicleEventMonitor at +0x2e8 (vtable 0x145795970), 0x200 bytes each. Each keeps 27 entries of 0x10 bytes at
// child +0x28 (a component pointer, then a cooldown float), its u32 count at child +0x1d8 right after them, the vehicle
// list it builds from at +0x1e0, a list whose first element it appends at +0x1e8, the cooldown it starts at +0x1f0 and
// a stamp at +0x1f8. Four functions touch the entries, all shared between the two classes or written once per class:
//   - the builder (a .trace body, Steam 0x14c9cf560, reached only through the jmp thunk 0x142521ba0 from slot 11 of
//     both classes) clears the old entries' cooldowns, sets the count from the vehicle list (byte-wide), fills one
//     entry per vehicle and appends the first element of the +0x1e8 list as one more entry. With 27 vehicles the
//     append lands on the count;
//   - slot 3 (0x142521d70, shared) counts every entry's cooldown down by the frame time and stops it at 0;
//   - slot 13 of the scenery class (0x142521f80) finds the message's car (+0x10) among the entries with a walk bounded
//     by the count, reads and later restarts its cooldown;
//   - slot 13 of the pair class (0x1425226b0) finds the pair's first car (+0x19) the same way, then its second car
//     (+0x18) with no bound (drive's 28-car crash, run 20261212-212350-f1), and restarts both cooldowns.
// The same instructions serve both children, 0x200 apart, so one gap cannot move both tables: an extension of 37
// entries is 0x250 bytes. Each child gets its own extension and core code picks it by the child's vtable. The builder
// and slot 3 run in core (the hooks skip the game's bodies). The slot 13 hooks replace the walks: they find the car
// among every entry, the extension's included, and hand the game's code the entry as an offset from the child, so its
// own reads and stores of the cooldown land in the extension. The second car's offset is shifted right by 4, as the
// game shifts it back, which the extension's 16-byte alignment keeps exact.
//
// SWOFTY_CAP_ERS_USE_DATA_CHECK=1 runs the game's builder and slot 3 on a scratch copy of the child next to each core
// run, while the field fits the stock table, and compares what they wrote (`[cap] ers use data check`).

constexpr uint32_t SCENERY = 0xe8, PAIRS = 0x2e8, EVENT_SIZE = 0x200;
constexpr uint32_t EVENT_ENTRIES = 0x28, EVENT_STRIDE = 0x10, EVENT_SLOTS = 27, EVENT_COUNT = 0x1d8;
constexpr uint32_t EVENT_LIST = 0x1e0, EVENT_APPEND = 0x1e8, EVENT_COOLDOWN = 0x1f0, EVENT_STAMP = 0x1f8;
constexpr uint32_t ENTRY_COOLDOWN = 8;
static_assert(EVENT_ENTRIES + EVENT_SLOTS * EVENT_STRIDE == EVENT_COUNT);
static_assert(SCENERY + EVENT_SIZE == PAIRS && PAIRS + EVENT_SIZE <= MONITOR);

constexpr uint64_t SCENERY_VTABLE = 0x5795880, PAIRS_VTABLE = 0x5795970;
// The vehicle list's begin and end (+0x28, +0x30), the append list's (+0x30, +0x38), a list element's component
// (+0x10), a component's vehicle (+0x58) and a vehicle's id (+0xe8).
constexpr uint32_t LIST_BEGIN = 0x28, LIST_END = 0x30, APPEND_BEGIN = 0x30, APPEND_END = 0x38;
constexpr uint32_t ELEMENT_COMPONENT = 0x10, COMPONENT_VEHICLE = 0x58, VEHICLE_ID = 0xe8;
constexpr uint32_t SCENERY_CAR = 0x10, PAIR_FIRST_CAR = 0x19, PAIR_SECOND_CAR = 0x18;
// The builder's stamp (`mov r13d, 0x49c8294c; xor r13d, [0x14c361548]`), its component type test (the type node
// 0x146ceaa40 against 0x14612bca0 over the parent links at node +8 +0x10, up to 0x146c64e70) and the
// Ne_Entity_FindComponent call it makes when the test holds.
constexpr uint32_t STAMP_KEY = 0x49c8294c;
constexpr uint64_t STAMP_RVA = 0xc361548;
constexpr uint64_t CAST_FROM = 0x6ceaa40, CAST_TO = 0x612bca0, CAST_ROOT = 0x6c64e70, TYPE_LINK = 8, TYPE_PARENT = 0x10;
constexpr uint64_t FIND_COMPONENT = 0x3f9d990;
constexpr uint64_t BUILDER = 0xc9cf560;

constexpr uintptr_t BUILD_THUNK_RVA = 0x2521ba0;
constexpr uint8_t BUILD_THUNK_BYTES[] = {0xe9, 0xbb, 0xd9, 0x4a, 0x0a};
constexpr uintptr_t TICK_RVA = 0x2521d70;
constexpr uint8_t TICK_BYTES[] = {0x8b, 0x81, 0xd8, 0x01, 0x00, 0x00};
constexpr uintptr_t SCENERY_EVENT_RVA = 0x2521f89;
constexpr uint8_t SCENERY_EVENT_BYTES[] = {0x8b, 0x89, 0xd8, 0x01, 0x00, 0x00};
constexpr uintptr_t PAIR_FIRST_RVA = 0x25226c7;
constexpr uint8_t PAIR_FIRST_BYTES[] = {0x44, 0x8b, 0x81, 0xd8, 0x01, 0x00, 0x00};
constexpr uintptr_t PAIR_SECOND_RVA = 0x2522724;
constexpr uint8_t PAIR_SECOND_BYTES[] = {0x44, 0x0f, 0xb6, 0x52, 0x18};
// Where each hook leaves to: a ret (a build or tick done in core), the code after a walk, or the handler's `xor eax,
// eax` epilogue when the car has no entry.
constexpr uintptr_t BUILD_RET = 0x25212b2;
constexpr uintptr_t TICK_RET = 0x2521db8;
constexpr uintptr_t SCENERY_FOUND = 0x2521fd0, SCENERY_DONE = 0x25221bb;
constexpr uintptr_t PAIR_FIRST_FOUND = 0x2522710, PAIR_SECOND_FOUND = 0x2522767, PAIR_DONE = 0x2522961;
constexpr uint8_t RET[] = {0xc3};
constexpr uint8_t BUILDER_HEAD[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54,
                                    0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xec, 0x28};
constexpr uint8_t SCENERY_FOUND_BYTES[] = {0xc5, 0xfa, 0x10, 0x44, 0x3e, 0x30};
constexpr uint8_t PAIR_FIRST_FOUND_BYTES[] = {0xc5, 0xfa, 0x10, 0x44, 0x01, 0x30};
constexpr uint8_t PAIR_SECOND_FOUND_BYTES[] = {0x4d, 0x8b, 0x93, 0x58, 0x05, 0x00, 0x00};
constexpr uint8_t DONE_BYTES[] = {0x31, 0xc0};

uint64_t image(uintptr_t rva) { return cap::game_image() + rva; }

template <class T> T &ref(uint64_t address) { return *reinterpret_cast<T *>(address); }

bool matches(uintptr_t rva, std::span<const uint8_t> bytes)
{
    return !std::memcmp(reinterpret_cast<const void *>(image(rva)), bytes.data(), bytes.size());
}

struct EventMonitor {
    uint64_t child = 0;
    uint64_t owner = 0;
    size_t x = 0;
    explicit operator bool() const { return child != 0; }
    uint64_t slot(uint32_t i) const { return reinterpret_cast<uint64_t>(cap::ext::slot(plan, x, owner, i)); }
};

EventMonitor event_monitor(uint64_t child)
{
    if (!child)
        return {};
    const uint64_t vtable = ref<uint64_t>(child);
    if (vtable == image(SCENERY_VTABLE))
        return {child, child - SCENERY, SCENERY_EXTENSION};
    if (vtable == image(PAIRS_VTABLE))
        return {child, child - PAIRS, PAIRS_EXTENSION};
    return {};
}

uint32_t entries(const EventMonitor &m) { return std::min<uint32_t>(ref<uint32_t>(m.child + EVENT_COUNT), VEHICLES); }

std::atomic<bool> said_full{}, said_unknown{}, said_pair{}, said_check{};
std::atomic<uint64_t> builds{}, ticks{}, differ{};
bool checking = false;

void unknown(const char *where, uint64_t child)
{
    if (!said_unknown.exchange(true))
        swofty::log("[cap] ers use data: %s ran on 0x%llx, not an event monitor of a grown owner; the game's code runs (logged "
                    "once)",
                    where, (unsigned long long)child);
}

uint32_t list_size(uint64_t list) { return (ref<uint32_t>(list + LIST_END) - ref<uint32_t>(list + LIST_BEGIN)) >> 3; }

bool component_cast()
{
    const uint64_t to = image(CAST_TO) + TYPE_LINK, root = image(CAST_ROOT) + TYPE_LINK;
    uint64_t node = image(CAST_FROM) + TYPE_LINK;
    for (uint32_t depth = 0; depth < 64 && node; depth++) {
        node = ref<uint64_t>(node + TYPE_PARENT);
        if (node == to)
            return true;
        if (node == root)
            return false;
    }
    return false;
}

void build(const EventMonitor &m)
{
    using Find = uint64_t (*)(uint64_t, uint64_t);
    const uint64_t c = m.child;
    ref<uint32_t>(c + EVENT_STAMP) = STAMP_KEY ^ ref<uint32_t>(image(STAMP_RVA));
    for (uint32_t i = 0, old = entries(m); i < old; i++)
        ref<float>(m.slot(i) + ENTRY_COOLDOWN) = 0.0f;
    uint32_t n = list_size(ref<uint64_t>(c + EVENT_LIST)) & 0xff;
    if (n > VEHICLES) {
        if (!said_full.exchange(true))
            swofty::log("[cap] ers use data: an event monitor's vehicle list holds %u, past the %u entries; the rest get none", n,
                        VEHICLES);
        n = VEHICLES;
    }
    ref<uint32_t>(c + EVENT_COUNT) = n;
    const bool cast = n && component_cast();
    for (uint32_t i = 0; i < n; i++) {
        const uint64_t s = m.slot(i);
        ref<float>(s + ENTRY_COOLDOWN) = ref<float>(c + EVENT_COOLDOWN);
        const uint64_t list = ref<uint64_t>(c + EVENT_LIST);
        uint64_t component = 0;
        if (uint8_t(i) < uint8_t(list_size(list))) {
            const uint64_t element = ref<uint64_t>(ref<uint64_t>(list + LIST_BEGIN) + uint64_t(i) * 8);
            if (element) {
                component = ref<uint64_t>(element + ELEMENT_COMPONENT);
                if (cast && component)
                    component = reinterpret_cast<Find>(image(FIND_COMPONENT))(component, image(CAST_FROM));
            }
        }
        ref<uint64_t>(s) = component;
    }
    const uint64_t extra = ref<uint64_t>(c + EVENT_APPEND);
    if (!extra || ref<uint64_t>(extra + APPEND_BEGIN) == ref<uint64_t>(extra + APPEND_END))
        return;
    if (n >= VEHICLES) {
        if (!said_full.exchange(true))
            swofty::log("[cap] ers use data: an event monitor has no entry left for its appended element");
        return;
    }
    const uint64_t s = m.slot(n);
    ref<float>(s + ENTRY_COOLDOWN) = ref<float>(c + EVENT_COOLDOWN);
    ref<uint64_t>(s) = ref<uint64_t>(ref<uint64_t>(extra + APPEND_BEGIN));
    ref<uint32_t>(c + EVENT_COUNT) = n + 1;
}

void tick(const EventMonitor &m, float dt)
{
    for (uint32_t i = 0, n = entries(m); i < n; i++) {
        float &cooldown = ref<float>(m.slot(i) + ENTRY_COOLDOWN);
        if (cooldown == 0.0f)
            continue;
        cooldown -= dt;
        if (cooldown < 0.0f)
            cooldown = 0.0f;
    }
}

// The scratch copy a check runs the game's code on: the child with its vtable cleared (so the tick hook passes it to the
// game) and every live entry where the stock table keeps it.
struct alignas(16) Scratch {
    uint8_t bytes[EVENT_SIZE];
};

Scratch scratch_of(const EventMonitor &m)
{
    Scratch s;
    std::memcpy(s.bytes, reinterpret_cast<const void *>(m.child), EVENT_SIZE);
    std::memset(s.bytes, 0, sizeof(uint64_t));
    for (uint32_t i = 0, n = std::min(entries(m), EVENT_SLOTS); i < n; i++)
        std::memcpy(s.bytes + EVENT_ENTRIES + i * EVENT_STRIDE, reinterpret_cast<const void *>(m.slot(i)), EVENT_STRIDE);
    return s;
}

void compared(const char *what, const EventMonitor &m, const Scratch &s)
{
    const auto *stock = s.bytes;
    uint32_t n = ref<uint32_t>(uint64_t(stock) + EVENT_COUNT);
    bool same = n == ref<uint32_t>(m.child + EVENT_COUNT) &&
                !std::memcmp(stock + EVENT_STAMP, reinterpret_cast<const void *>(m.child + EVENT_STAMP), sizeof(uint32_t));
    uint32_t first = UINT32_MAX;
    for (uint32_t i = 0; same && i < std::min(n, EVENT_SLOTS); i++)
        if (std::memcmp(stock + EVENT_ENTRIES + i * EVENT_STRIDE, reinterpret_cast<const void *>(m.slot(i)), 12)) {
            same = false;
            first = i;
        }
    if (!same) {
        differ.fetch_add(1, std::memory_order_relaxed);
        if (!said_check.exchange(true))
            swofty::log("[cap] ers use data check: the %s of the event monitor at +0x%llx differs from the game's (count %u "
                        "and %u, first entry %d)",
                        what, (unsigned long long)(m.child - m.owner), n, ref<uint32_t>(m.child + EVENT_COUNT),
                        first == UINT32_MAX ? -1 : int(first));
    }
    const uint64_t k = builds.load(std::memory_order_relaxed) + ticks.load(std::memory_order_relaxed);
    if (k == 1 || k == 100 || k == 10000 || k == 1000000)
        swofty::log("[cap] ers use data check: %llu builds and %llu ticks compared, %llu differ",
                    (unsigned long long)builds.load(std::memory_order_relaxed),
                    (unsigned long long)ticks.load(std::memory_order_relaxed),
                    (unsigned long long)differ.load(std::memory_order_relaxed));
}

void on_build(safetyhook::Context &c)
{
    const EventMonitor m = event_monitor(c.rcx);
    if (!m)
        return unknown("the event monitor builder", c.rcx);
    const bool check =
        checking && entries(m) <= EVENT_SLOTS && (list_size(ref<uint64_t>(m.child + EVENT_LIST)) & 0xff) < EVENT_SLOTS;
    Scratch s;
    if (check) {
        s = scratch_of(m);
        reinterpret_cast<void (*)(void *)>(image(BUILDER))(s.bytes);
    }
    build(m);
    c.rip = image(BUILD_RET);
    if (check) {
        builds.fetch_add(1, std::memory_order_relaxed);
        compared("build", m, s);
    }
}

void on_tick(safetyhook::Context &c)
{
    const EventMonitor m = event_monitor(c.rcx);
    if (!m)
        return;
    const float dt = c.xmm1.f32[0];
    const bool check = checking && entries(m) <= EVENT_SLOTS;
    Scratch s;
    if (check) {
        s = scratch_of(m);
        reinterpret_cast<void (*)(void *, float)>(image(TICK_RVA))(s.bytes, dt);
    }
    tick(m, dt);
    c.rip = image(TICK_RET);
    if (check) {
        ticks.fetch_add(1, std::memory_order_relaxed);
        compared("tick", m, s);
    }
}

// The entry of the car with id `id` among the monitor's entries, 0 when it has none; its vehicle in `vehicle`.
uint64_t entry_of(const EventMonitor &m, uint8_t id, uint64_t &vehicle)
{
    for (uint32_t i = 0, n = entries(m); i < n; i++) {
        const uint64_t s = m.slot(i);
        const uint64_t component = ref<uint64_t>(s);
        const uint64_t v = component ? ref<uint64_t>(component + COMPONENT_VEHICLE) : 0;
        if (v && ref<uint8_t>(v + VEHICLE_ID) == id) {
            vehicle = v;
            return s;
        }
    }
    return 0;
}

void on_scenery_event(safetyhook::Context &c)
{
    const EventMonitor m = event_monitor(c.rsi);
    if (!m)
        return unknown("the scenery event handler", c.rsi);
    const uint8_t id = ref<uint8_t>(c.rdx + SCENERY_CAR);
    uint64_t vehicle = 0;
    const uint64_t s = entry_of(m, id, vehicle);
    if (!s) {
        c.rip = image(SCENERY_DONE);
        return;
    }
    c.rdi = s - c.rsi - EVENT_ENTRIES;
    c.r8 = vehicle;
    c.rax = id;
    c.rcx = uint64_t(entries(m)) << 4;
    c.rip = image(SCENERY_FOUND);
}

void on_pair_first(safetyhook::Context &c)
{
    const EventMonitor m = event_monitor(c.rcx);
    if (!m)
        return unknown("the pair event handler", c.rcx);
    const uint8_t id = ref<uint8_t>(c.rdx + PAIR_FIRST_CAR);
    uint64_t vehicle = 0;
    const uint64_t s = entry_of(m, id, vehicle);
    if (!s) {
        c.rip = image(PAIR_DONE);
        return;
    }
    c.rax = s - c.rcx - EVENT_ENTRIES;
    c.r9 = vehicle;
    c.r10 = id;
    c.r8 = uint64_t(entries(m)) << 4;
    c.rip = image(PAIR_FIRST_FOUND);
}

void on_pair_second(safetyhook::Context &c)
{
    const EventMonitor m = event_monitor(c.rcx);
    if (!m)
        return unknown("the pair event handler", c.rcx);
    const uint8_t id = ref<uint8_t>(c.rdx + PAIR_SECOND_CAR);
    uint64_t vehicle = 0;
    const uint64_t s = entry_of(m, id, vehicle);
    if (!s) {
        c.rip = image(PAIR_DONE);
        if (!said_pair.exchange(true))
            swofty::log("[cap] ers use data: left a car pair message for vehicle %u alone, it has no event monitor entry "
                        "(logged once)",
                        unsigned(id));
        return;
    }
    c.r8 = uint64_t(int64_t(s - c.rcx - EVENT_ENTRIES) >> 4);
    c.r11 = vehicle;
    c.r10 = id;
    c.rip = image(PAIR_SECOND_FOUND);
}

struct Site {
    uintptr_t rva;
    std::span<const uint8_t> bytes;
    safetyhook::MidHookFn fn;
    const char *what;
};
constexpr Site SITES[] = {
    {BUILD_THUNK_RVA, BUILD_THUNK_BYTES, on_build, "event monitor build thunk"},
    {TICK_RVA, TICK_BYTES, on_tick, "event monitor slot 3"},
    {SCENERY_EVENT_RVA, SCENERY_EVENT_BYTES, on_scenery_event, "scenery event monitor slot 13+0x9"},
    {PAIR_FIRST_RVA, PAIR_FIRST_BYTES, on_pair_first, "vehicle event monitor slot 13+0x17"},
    {PAIR_SECOND_RVA, PAIR_SECOND_BYTES, on_pair_second, "vehicle event monitor slot 13+0x74"},
};
struct Target {
    uintptr_t rva;
    std::span<const uint8_t> bytes;
};
constexpr Target TARGETS[] = {
    {BUILD_RET, RET},
    {TICK_RET, RET},
    {BUILDER, BUILDER_HEAD},
    {SCENERY_FOUND, SCENERY_FOUND_BYTES},
    {SCENERY_DONE, DONE_BYTES},
    {PAIR_FIRST_FOUND, PAIR_FIRST_FOUND_BYTES},
    {PAIR_SECOND_FOUND, PAIR_SECOND_FOUND_BYTES},
    {PAIR_DONE, DONE_BYTES},
};

std::optional<safetyhook::MidHook> *event_hooks = nullptr;

// Creates the event monitor hooks, disabled, and claims their bytes. False, logged, when a site or a target differs,
// an extension's gap breaks the second car's shift, or a hook does not install.
bool event_hooks_made()
{
    for (const Target &t : TARGETS)
        if (!matches(t.rva, t.bytes)) {
            swofty::log("[cap] ers use data: the event monitor code at 0x%llx differs", (unsigned long long)image(t.rva));
            return false;
        }
    for (size_t x : {SCENERY_EXTENSION, PAIRS_EXTENSION}) {
        int64_t gap = 0;
        uint64_t *stray = nullptr;
        if (!cap::finishing_extension(plan, x, gap, stray) || (gap & 15)) {
            swofty::log("[cap] ers use data: the %s extension's gap is not a multiple of 16", EXTENSIONS[x].name);
            return false;
        }
    }
    std::optional<safetyhook::MidHook> made[std::size(SITES)];
    for (size_t i = 0; i < std::size(SITES); i++) {
        const Site &s = SITES[i];
        const uint64_t at = image(s.rva);
        if (!matches(s.rva, s.bytes)) {
            swofty::log("[cap] ers use data: the code at %s (0x%llx) differs", s.what, (unsigned long long)at);
            return false;
        }
        auto hook = safetyhook::MidHook::create(reinterpret_cast<void *>(at), s.fn, safetyhook::MidHook::StartDisabled);
        if (!hook || hook->original_bytes().size() != s.bytes.size() || !cap::claim_hook(plan, s.what, at, s.bytes.size())) {
            swofty::log("[cap] ers use data: the hook at %s (0x%llx) did not install over %zu bytes", s.what,
                        (unsigned long long)at, s.bytes.size());
            return false;
        }
        made[i] = std::move(*hook);
    }
    event_hooks = new std::optional<safetyhook::MidHook>[std::size(SITES)];
    for (size_t i = 0; i < std::size(SITES); i++)
        event_hooks[i] = std::move(made[i]);
    return true;
}

// A worker can be in an enabled hook's trampoline, so the hooks stay allocated.
void event_hooks_disabled()
{
    for (size_t i = 0; i < std::size(SITES); i++)
        (void)event_hooks[i]->disable();
}

bool event_hooks_enabled()
{
    for (size_t i = 0; i < std::size(SITES); i++)
        if (!event_hooks[i]->enable()) {
            swofty::log("[cap] ers use data: the hook at %s did not enable", SITES[i].what);
            event_hooks_disabled();
            return false;
        }
    return true;
}
