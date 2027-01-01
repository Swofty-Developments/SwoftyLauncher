// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
//
// The steering wheel shader system (vtable 0x1457fa270, a 0x11a0-byte owner made in Game_GameConfig_AddAllSystems)
// keeps 0xa8-byte per-car records inline from +0x70 with the count at +0x1180, room for 26. Its builder (0x142f42e40)
// walks the vehicle list, (end - begin) / 8 & 0xff, appends a record at the count and increments it with no bound, so
// from 27 vehicles the records run over the count and into the next heap block. The hook sits on the builder's loop
// exit test and keeps the walk at 26 vehicles, so the cars past 25 get no steering wheel shader record; those belong
// to a later growth of that owner.
//
// The hook also publishes the owner for the field census as `swss` (SWOFTY_FIELD_CENSUS=name:@swss:lo:hi).
//
// SWOFTY_CAP_STEERING_WHEEL_CLAMP=1 turns it on (off by default). When the steering wheel records plan applied
// (plans_steering_wheel.cpp, SWOFTY_CAP_STEERING_WHEEL=1) the owner holds 64 records and the clamp stands down.
namespace steering_wheel_clamp_attach {

constexpr const char *NAME = "steering wheel shader record clamp";
constexpr uint32_t RECORDS = 26;
constexpr uintptr_t RVA = 0x2f42fa7;
constexpr uint8_t BYTES[] = {0x0f, 0xb6, 0xc9, 0x48, 0x39, 0xcf};

std::atomic<bool> reported{};

void clamp_walk(safetyhook::Context &c)
{
    runtime::field_census::publish("swss", reinterpret_cast<const void *>(c.rsi));
    const uint32_t count = uint32_t(c.rcx) & 0xff;
    if (count <= RECORDS)
        return;
    c.rcx = RECORDS;
    if (!reported.exchange(true))
        swofty::log("[cap] %s: a vehicle list of %u, more than the %u records the system holds; the cars past "
                    "record %u get no steering wheel shader record",
                    NAME, count, RECORDS, RECORDS - 1);
}

void install()
{
    if (!exact_attach::switched_on("SWOFTY_CAP_STEERING_WHEEL_CLAMP"))
        return;
    if (cap::applied(cap::steering_wheel::plan)) {
        swofty::log("[cap] %s stands down: the steering wheel records plan holds %u records", NAME, cap::VEHICLES);
        return;
    }
    const exact_attach::ExactHook hooks[] = {{{RVA, BYTES}, clamp_walk}};
    if (!exact_attach::attach(NAME, {}, hooks, "exact Steam steering wheel shader builder loop bound"))
        return;
    swofty::log("[cap] %s attached: the builder keeps the system at %u records", NAME, RECORDS);
}

} // namespace steering_wheel_clamp_attach
