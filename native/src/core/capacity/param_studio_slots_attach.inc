// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
//
// Parameter studio slots on Steam 1.0.145 (core/guards/engine/param_studio_slots_logic.hpp). The ParameterStudioSystem
// (0x52b0 bytes, Game_GameConfig_AddAllSystems) keeps one 0x290-byte slot per car at +0xa0, 32 of them, then a 0x10
// tail that .data1 code reads in place. The plan allocates it with the slots of ids 32 to VEHICLES - 1 after the tail
// and fills them from slot 0 once the ctor returns, and every .tls$ site that reaches a slot takes the grown layout:
//
// - Game_ParameterStudioSystem_UpdateVehicles_QueueRenderRecords: the slot of the car's id (0x1445ab820), the matrix
//   pointer of the car's table position (r14, stepped at 0x1445ab7f0) and the walk over the slots (0x1445abb30).
// - Game_ParameterStudioSystem_FlushTyreShredFlags_ReleaseRefs: its walk over the slots (0x1445ab2b0).
// - The brake lights and car light state writes (the studio is [RacingVehicles 0x146ce92b8]+0xf0): eight id bounds
//   (`cmp id, 0x1f`) and six slot multiplies.
// - Game_GameRendererModule_Slot58, Render_CarVfx_UpdateWiperNodes, Game_Vfx_BuildWheelParamRecord and
//   Game_Vfx_UpdateWheelTyreInstance: the slot of the renderer's car index.
//
// The game assigns and releases slots in .data1 code (0x1545c8300 and 0x1545ab240, reached through the .tls$ thunks
// 0x1445afe20 and 0x1445ab0c0) that walks the first 32 table positions only. The core runs the same steps for the
// positions past them, reading the cars from cap::live_vehicle_table(): around the assignment call (0x1433896d4) and
// before the two release calls (0x1433896c4, 0x1445ab033).
//
// Six more brake light and light state updates run in .data1 code behind .tls$ thunks (vtable slots at 0x1457fa948,
// 0x1457fa950, 0x1457fa9c8, 0x1457fb030, 0x1457fb098, 0x1457fb0a0) with the same `cmp id, 0x1f` bound, so they skip
// ids past 31. An inline hook on each thunk runs the game's update, then writes the same slot fields for the cars whose
// id has an added slot: each port reads only what the game's update leaves in place. The .data1 bodies the core copies
// are pinned by their FNV-1a hash.
//
// A site on a system that was not made grown keeps the game's 32 slots. SWOFTY_CAP_PARAM_STUDIO_SLOTS=1 turns it on (off
// by default); once attached, the slot guard and the slot clamp stand down and the renderer car slots follow its slots.
namespace param_studio_slots_attach {

namespace ps = runtime::param_studio_slots;
using C = safetyhook::Context;

constexpr const char *NAME = "parameter studio slots";

constexpr uint8_t ALLOC_SIZE[] = {0xba, 0xb0, 0x52, 0x00, 0x00};
constexpr uint8_t ALLOC_CALL[] = {0x41, 0xb8, 0x10, 0x00, 0x00, 0x00, 0xff, 0x50, 0x18};
constexpr uint8_t CTOR_CALL[] = {0xe8, 0xec, 0x30, 0xdc, 0x03};
constexpr uint8_t BUILT[] = {0xc7, 0x43, 0x18, 0x7f, 0xff, 0xff, 0x7f};
constexpr uint8_t CTOR_THUNK[] = {0xe9, 0xeb, 0xfe, 0xff, 0x0f};
constexpr uint8_t CTOR_SLOTS_END[] = {0x48, 0x8d, 0x9e, 0xa0, 0x52, 0x00, 0x00};
constexpr uint8_t CTOR_SLOT_STEP[] = {0x49, 0x81, 0xc6, 0x90, 0x02, 0x00, 0x00, 0x48,
                                      0x39, 0xd8, 0x0f, 0x85, 0x70, 0xfe, 0xff, 0xff};

constexpr uint8_t POSITION_FIRST[] = {0x4c, 0x8d, 0xb6, 0x50, 0x02, 0x00, 0x00};
constexpr uint8_t LOOP_NEXT[] = {0x49, 0xff, 0xc4, 0x49, 0x81, 0xc6, 0x90, 0x02, 0x00, 0x00};
constexpr uint8_t LOOP_NEXT_TAIL[] = {0x49, 0x83, 0xc7, 0x08, 0x4c, 0x39, 0xe3, 0x0f, 0x84, 0xec, 0x02, 0x00, 0x00};
constexpr uint8_t ID_READ[] = {0x41, 0x0f, 0xb6, 0x85, 0xe8, 0x00, 0x00, 0x00};
constexpr uint8_t SLOT_INDEX[] = {0x48, 0x69, 0xe8, 0x90, 0x02, 0x00, 0x00};
constexpr uint8_t SLOT_TEST[] = {0x48, 0x83, 0xbc, 0x2e, 0xa8, 0x00, 0x00, 0x00, 0x00};
constexpr uint8_t POSITION_USE[] = {0x49, 0x8d, 0x56, 0xc0, 0x80, 0xbe, 0xa0, 0x52, 0x00, 0x00, 0x00, 0x49, 0x0f, 0x44, 0xd6};
constexpr uint8_t WALK_FIRST[] = {0xbb, 0x25, 0x03, 0x00, 0x00};
constexpr uint8_t WALK_STEP[] = {0x48, 0x81, 0xc3, 0x90, 0x02, 0x00, 0x00};
constexpr uint8_t WALK_END[] = {0x48, 0x81, 0xfb, 0x25, 0x55, 0x00, 0x00, 0x74, 0x20};
constexpr uint8_t WALK_BODY[] = {0x80, 0x3c, 0x1e, 0x00};

constexpr uint8_t FLUSH_FIRST[] = {0x4c, 0x8d, 0xb6, 0xa0, 0x00, 0x00, 0x00, 0x41, 0xbf, 0x7c, 0x03, 0x00, 0x00};
constexpr uint8_t FLUSH_STEP[] = {0x49, 0xff, 0xc4, 0x49, 0x81, 0xc7, 0x80, 0x03, 0x00, 0x00};
constexpr uint8_t FLUSH_SLOT_STEP[] = {0x49, 0x81, 0xc6, 0x90, 0x02, 0x00, 0x00};
constexpr uint8_t FLUSH_END[] = {0x49, 0x81, 0xff, 0x7c, 0x73, 0x00, 0x00, 0x74, 0x45};
constexpr uint8_t FLUSH_BODY[] = {0x41, 0x80, 0xbe, 0x85, 0x02, 0x00, 0x00, 0x00};

constexpr uint8_t RELEASE_THUNK[] = {0xe9, 0x7b, 0x01, 0x00, 0x10};
constexpr uint8_t ASSIGN_THUNK[] = {0xe9, 0xdb, 0x84, 0x01, 0x10};
constexpr uint8_t RELEASE_BOUND[] = {0x49, 0x83, 0xfc, 0x20, 0x0f, 0x84, 0xe4, 0x00, 0x00, 0x00};
constexpr uint8_t RELEASE_SLOT[] = {0x49, 0x69, 0xec, 0x90, 0x02, 0x00, 0x00, 0x80, 0xbc, 0x2e, 0x25, 0x03, 0x00, 0x00, 0x00};
constexpr uint8_t RELEASE_CLEAR[] = {0x41, 0xc7, 0x45, 0x00, 0x00, 0x00, 0x00, 0x00, 0xc5, 0xf8, 0x29, 0x33, 0x48, 0xc7, 0x43,
                                     0x10, 0x00, 0x00, 0x00, 0x00, 0xc5, 0xfa, 0x7f, 0xbc, 0x2e, 0x14, 0x03, 0x00, 0x00};
constexpr uint8_t RELEASE_SHRED[] = {0x49, 0x69, 0xcc, 0x80, 0x03, 0x00, 0x00, 0x80, 0xbc, 0x08, 0x7c, 0x03, 0x00, 0x00, 0x00};
constexpr uint8_t RELEASE_FLAME[] = {0xc6, 0x44, 0x24, 0x38, 0x00, 0x4b, 0x8b, 0x04, 0xf7, 0x48, 0x89, 0x44, 0x24,
                                     0x30, 0x48, 0x8b, 0x4e, 0x58, 0x48, 0x89, 0xfa, 0xe8, 0x96, 0xba, 0x58, 0xef};
constexpr uint8_t ASSIGN_RELEASE[] = {0xe8, 0xa5, 0x2d, 0xfe, 0xef};
constexpr uint8_t ASSIGN_BOUND[] = {0x40, 0x38, 0x3d, 0x2b, 0x23, 0x72, 0xf2, 0x76, 0xcd, 0x48, 0x83,
                                    0xff, 0x1f, 0x77, 0xc7, 0x49, 0x8b, 0x44, 0xfd, 0x00, 0x48, 0x85};
constexpr uint8_t ASSIGN_SLOT[] = {0x4c, 0x69, 0xf7, 0x90, 0x02, 0x00, 0x00, 0x42, 0xc6, 0x84, 0x36, 0x25,
                                   0x03, 0x00, 0x00, 0x01, 0x4a, 0x89, 0x84, 0x36, 0xa0, 0x00, 0x00, 0x00};
constexpr uint8_t ASSIGN_LIGHTS[] = {0x4c, 0x8b, 0x60, 0x08, 0x4c, 0x89, 0xe1, 0x4c, 0x89, 0xfa, 0xe8, 0x9f, 0x55, 0x9d, 0xef};
constexpr uint8_t ASSIGN_LIGHTS_NAME[] = {0x49, 0xb9, 0x4c, 0x69, 0x67, 0x68, 0x74, 0x73, 0x00, 0x00};
constexpr uint8_t ASSIGN_FLAMES_NAME[] = {0x48, 0xba, 0x70, 0x66, 0x78, 0x66, 0x6c, 0x61, 0x6d, 0x65,
                                          0x49, 0x39, 0x14, 0x24, 0x75, 0xe0, 0x49, 0x83, 0x7c, 0x24,
                                          0x08, 0x73, 0x75, 0xd8, 0x4d, 0x8b, 0x6c, 0x24, 0x18, 0x4d};
constexpr uint8_t ASSIGN_FLAME_LIMIT[] = {0x49, 0x83, 0xff, 0x08, 0x0f, 0x84, 0xd8, 0x00, 0x00, 0x00};
constexpr uint8_t ASSIGN_FLAME_STORE[] = {0x49, 0x8b, 0x45, 0x00, 0x4a, 0x8d, 0x0c, 0x36, 0x4a, 0x89,
                                          0x84, 0xf9, 0xc8, 0x00, 0x00, 0x00, 0x48, 0x85, 0xc0, 0x74};
constexpr uint8_t ASSIGN_FLAME_COUNT[] = {0x46, 0x89, 0xbc, 0x36, 0x10, 0x03, 0x00, 0x00};
constexpr uint8_t ASSIGN_REGISTER[] = {0xe8, 0x02, 0xe8, 0x56, 0xef};
constexpr uint8_t ASSIGN_REGISTERED[] = {0xff, 0x80, 0xfc, 0x02, 0x00, 0x00};
constexpr uint8_t ASSIGN_NAME_LIMIT[] = {0x48, 0x83, 0xc1, 0x03, 0x48, 0x83, 0xf9, 0x3f, 0x75, 0xc2};

constexpr uint8_t STUDIO_ARG[] = {0x48, 0x8b, 0x4f, 0x30};
constexpr uint8_t RELEASE_CALL[] = {0xe8, 0xf7, 0x19, 0x22, 0x01};
constexpr uint8_t ASSIGN_CALL[] = {0xe8, 0x47, 0x67, 0x22, 0x01};
constexpr uint8_t ASSIGN_DONE[] = {0xc7, 0x87, 0x98, 0x00, 0x00, 0x00, 0xff, 0xff, 0xff, 0xff};
constexpr uint8_t DISABLE_ARG[] = {0x48, 0x89, 0xce, 0xc6, 0x41, 0x71, 0x00};
constexpr uint8_t DISABLE_RELEASE_CALL[] = {0xe8, 0x88, 0x00, 0x00, 0x00};

constexpr uint8_t BRAKE_A_STUDIO[] = {0x4d, 0x8b, 0x88, 0xf0, 0x00, 0x00, 0x00};
constexpr uint8_t BRAKE_A_ID[] = {0x45, 0x0f, 0xb6, 0x92, 0xe8, 0x00, 0x00, 0x00};
constexpr uint8_t BRAKE_A_ABOVE[] = {0x41, 0x80, 0xfa, 0x1f, 0x77, 0xaa};
constexpr uint8_t BRAKE_A_WITHIN[] = {0x41, 0x80, 0xfa, 0x1f, 0x0f, 0x86, 0x72, 0xff, 0xff, 0xff};
constexpr uint8_t BRAKE_A_SLOT[] = {0x4d, 0x69, 0xc2, 0x90, 0x02, 0x00, 0x00};
constexpr uint8_t BRAKE_BC_STUDIO[] = {0x4d, 0x8b, 0x92, 0xf0, 0x00, 0x00, 0x00};
constexpr uint8_t BRAKE_BC_ID[] = {0x45, 0x0f, 0xb6, 0x9b, 0xe8, 0x00, 0x00, 0x00};
constexpr uint8_t BRAKE_B_ABOVE[] = {0x41, 0x80, 0xfb, 0x1f, 0x0f, 0x87, 0x5a, 0xff, 0xff, 0xff};
constexpr uint8_t BRAKE_B_WITHIN[] = {0x41, 0x80, 0xfb, 0x1f, 0x0f, 0x86, 0x1f, 0xff, 0xff, 0xff};
constexpr uint8_t BRAKE_BC_SLOT[] = {0x4d, 0x69, 0xcb, 0x90, 0x02, 0x00, 0x00};
constexpr uint8_t BRAKE_C_ABOVE[] = {0x41, 0x80, 0xfb, 0x1f, 0x0f, 0x87, 0x71, 0xff, 0xff, 0xff};
constexpr uint8_t BRAKE_C_WITHIN[] = {0x41, 0x80, 0xfb, 0x1f, 0x0f, 0x86, 0x32, 0xff, 0xff, 0xff};
constexpr uint8_t LIGHT_STUDIO[] = {0x48, 0x8b, 0x80, 0xf0, 0x00, 0x00, 0x00};
constexpr uint8_t LIGHT_ID[] = {0x45, 0x0f, 0xb6, 0x89, 0xe8, 0x00, 0x00, 0x00};
constexpr uint8_t LIGHT_ON_ABOVE[] = {0x41, 0x80, 0xf9, 0x1f, 0x0f, 0x87, 0x80, 0x00, 0x00, 0x00};
constexpr uint8_t LIGHT_OFF_ABOVE[] = {0x41, 0x80, 0xf9, 0x1f, 0x0f, 0x87, 0x86, 0x00, 0x00, 0x00};
constexpr uint8_t LIGHT_SLOT[] = {0x49, 0x69, 0xd1, 0x90, 0x02, 0x00, 0x00};

constexpr uint8_t SLOT58_STUDIO[] = {0x4c, 0x8b, 0x68, 0x68};
constexpr uint8_t SLOT58_SLOT[] = {0x48, 0x69, 0xf3, 0x90, 0x02, 0x00, 0x00};
constexpr uint8_t SLOT58_LIVE[] = {0x41, 0x80, 0xbc, 0x35, 0x25, 0x03, 0x00, 0x00, 0x00, 0x0f, 0x84, 0x89, 0x01, 0x00, 0x00};
constexpr uint8_t WIPER_INDEX[] = {0x41, 0x0f, 0xb6, 0xc0};
constexpr uint8_t WIPER_TAIL[] = {0x80, 0xb9, 0xa0, 0x52, 0x00, 0x00, 0x00};
constexpr uint8_t WIPER_SLOT[] = {0x4c, 0x69, 0xf8, 0x90, 0x02, 0x00, 0x00};
constexpr uint8_t WHEEL_TAIL[] = {0x80, 0xbe, 0xa0, 0x52, 0x00, 0x00, 0x00};
constexpr uint8_t WHEEL_SLOT[] = {0x49, 0x69, 0xce, 0x90, 0x02, 0x00, 0x00};
constexpr uint8_t TYRE_TAIL[] = {0x41, 0x80, 0xbc, 0x24, 0xa0, 0x52, 0x00, 0x00, 0x00};
constexpr uint8_t TYRE_SLOT[] = {0x48, 0x69, 0xbc, 0x24, 0xb0, 0x00, 0x00, 0x00, 0x90, 0x02, 0x00, 0x00};

constexpr uintptr_t LOOP_NEXT_RVA = 0x45ab7f0, LOOP_NEXT_TAIL_RVA = 0x45ab7fa, SLOT_TEST_RVA = 0x45ab827;
constexpr uintptr_t WALK_BODY_RVA = 0x45abb40, WALK_EXIT_RVA = 0x45abb60;
constexpr uintptr_t FLUSH_BODY_RVA = 0x45ab2ca, FLUSH_EXIT_RVA = 0x45ab30f;
constexpr uintptr_t ALLOC_CALL_RVA = 0x7e75d8, ASSIGN_DONE_RVA = 0x33896d9, ASSIGN_THUNK_RVA = 0x45afe20;
constexpr uintptr_t BRAKE_A_SKIP = 0x2f4a9a1, BRAKE_A_RUN = 0x2f4a980, BRAKE_A_ON = 0x2f4a9f7, BRAKE_A_OFF = 0x2f4aa0e;
constexpr uintptr_t BRAKE_B_SKIP = 0x2f4ab90, BRAKE_B_RUN = 0x2f4ab6e, BRAKE_B_ON = 0x2f4ac36, BRAKE_B_OFF = 0x2f4ac4f;
constexpr uintptr_t BRAKE_C_SKIP = 0x2f4af30, BRAKE_C_RUN = 0x2f4af0a, BRAKE_C_ON = 0x2f4afbf, BRAKE_C_OFF = 0x2f4afd8;
constexpr uintptr_t LIGHT_ON_SKIP = 0x2f51bbb, LIGHT_ON_RUN = 0x2f51b3b, LIGHT_OFF_SKIP = 0x2f51c1b, LIGHT_OFF_RUN = 0x2f51b95;
constexpr uintptr_t BRAKE_A_NEXT = 0x2f4a987, BRAKE_B_NEXT = 0x2f4ab75, BRAKE_C_NEXT = 0x2f4af11;
constexpr uintptr_t LIGHT_ON_NEXT = 0x2f51b66, LIGHT_OFF_NEXT = 0x2f51b9c, LIGHT_SET_NEXT = 0x2f51bae;
constexpr uintptr_t SLOT58_NEXT = 0x173e78, SLOT58_SKIP = 0x174010;
constexpr uintptr_t WIPER_NEXT = 0x45ad64d, WHEEL_NEXT = 0x45aebfc, TYRE_NEXT = 0x45af97f;
constexpr uint64_t TYRE_INDEX = 0xb0;

constexpr uintptr_t FIND_COMPONENT_RVA = 0x3f9d990, LIGHTS_TYPE_RVA = 0x6cb9b98, EFFECTS_TYPE_RVA = 0x6ce8620;
constexpr uintptr_t FILTER_CONTEXT_RVA = 0x6cc65a8, FILTER_RVA = 0x6cc65a0;
constexpr uintptr_t REGISTER_FLAME_RVA = 0x3b36d20, UNREGISTER_FLAME_RVA = 0x3b36e30, NAME_VTABLE_RVA = 0x5615548;
constexpr uintptr_t QUEUE_SHRED_RVA = 0x4653940, SHRED_EVENT_RVA = 0x45ab390;
constexpr uint64_t SYSTEM_ENABLED = 0x71, SYSTEM_WORLD = 0x58, SYSTEM_SHRED = 0x78, SHRED_VECTOR = 0x8;
constexpr uint64_t WORLD_FLAMES = 0x2fc, CAR_ENTITY = 0xe0, ENTITY_COMPONENTS = 0x8;
constexpr uint64_t COMPONENT_ENTRIES = 0x80, COMPONENT_ENTRIES_END = 0x88, VECTOR_BEGIN = 0x8, VECTOR_END = 0x10;

using FindComponent = uint64_t (*)(uint64_t components, uint64_t type);
using Filter = bool (*)(uint64_t context, uint32_t index);
using RegisterFlame = void (*)(uint64_t world, ps::FlameRecord *record);
using UnregisterFlame = void (*)(uint64_t world, ps::FlameRelease *record);
using QueueShred = void (*)(uint64_t car, const uint64_t *event);
using Assign = uint64_t (*)(uint64_t system);
using Twin = void (*)(uint64_t self, uint64_t arg);

constexpr uintptr_t RACING_VEHICLES_RVA = 0x6ce92b8, BRAKE_CONFIG_RVA = 0x60977f8, LIGHT_CONFIG_RVA = 0x6097b60;
constexpr uintptr_t LIGHT_THRESHOLD_RVA = 0x53840e8;
constexpr uint64_t VEHICLES_STUDIO = 0xf0, ENTRY_CAR = 0x18, CAR_ID = 0xe8;
constexpr uint64_t BRAKE_LIST = 0x30, STREAM_LIST = 0x10, LIGHT_LIST = 0x40, LIGHT_SOURCE = 0x28, SOURCE_LEVEL = 0x318;
constexpr uint64_t BRAKE_ON = 0x20, BRAKE_WAS = 0x21, LIGHT_ON = 0x30, BRAKE_LEVEL = 0x54;
constexpr uint64_t LIGHT_HIGH = 0x60, LIGHT_LOW = 0x68, LIGHT_SECOND = 0x4;
constexpr uint64_t SLOT_BRAKE = 0xb8, SLOT_LIGHT = 0xc0, SLOT_LIGHT_SECOND = 0xc4, SLOT_LIGHT_SET = 0x324;
constexpr float LIGHT_FULL = 1000.0f;

struct Body {
    uintptr_t rva;
    uint32_t size;
    uint64_t fnv;
};

constexpr Body BODIES[] = {{0x145ab240, 0x196, 0x36f58ed14d35694full}, {0x145c8300, 0x33c, 0xd6e44b248e8d1e30ull},
                           {0xf3e8390, 0xad, 0x357227eb0fac4114ull},   {0xf3eb4b0, 0xad, 0xbbc3eefd46bb35c9ull},
                           {0xf3ee120, 0xee, 0x003706a33e2f1168ull},   {0xf45ec20, 0x186, 0xef7e78a0baa88760ull},
                           {0xf463790, 0x10b, 0x9ab92463174353adull},  {0xf464120, 0x10b, 0x9c6db9e50279dba0ull}};

constexpr uint8_t BRAKE_ON_THUNK[] = {0xe9, 0x2b, 0xd7, 0x49, 0x0c};
constexpr uint8_t BRAKE_OFF_THUNK[] = {0xe9, 0x9b, 0x07, 0x4a, 0x0c};
constexpr uint8_t BRAKE_STREAM_THUNK[] = {0xe9, 0x1b, 0x33, 0x4a, 0x0c};
constexpr uint8_t LIGHT_RESET_THUNK[] = {0xe9, 0x8b, 0xcb, 0x50, 0x0c};
constexpr uint8_t LIGHT_ON_THUNK[] = {0xe9, 0xbb, 0x11, 0x51, 0x0c};
constexpr uint8_t LIGHT_OFF_THUNK[] = {0xe9, 0x3b, 0x1a, 0x51, 0x0c};

constinit ps::Grown<> systems;
std::atomic<bool> built_said{}, skip_said{}, assign_said{};

template <typename T> T &at(uint64_t address) { return *reinterpret_cast<T *>(address); }

uint64_t slot_of(uint64_t system, uint32_t id) { return system + ps::FIRST_SLOT + ps::slot_offset(id); }

void alloc_size(C &c)
{
    c.rdx = ps::GROWN_SIZE;
    c.rip = image_base() + ALLOC_CALL_RVA;
}

void built(C &c)
{
    const uint64_t system = c.rbx;
    if (!system)
        return;
    for (uint32_t id = ps::GAME_SLOTS; id < ps::SLOTS; id++)
        std::memcpy(reinterpret_cast<void *>(slot_of(system, id)), reinterpret_cast<const void *>(slot_of(system, 0)),
                    ps::SLOT_SIZE);
    systems.add(system);
    if (!built_said.exchange(true))
        swofty::log("[cap] %s: system 0x%llx made with %u vehicle slots (0x%x bytes, the game's 0x%x; logged once)", NAME,
                    (unsigned long long)system, ps::SLOTS, ps::GROWN_SIZE, ps::GAME_SIZE);
}

void slot_index(C &c)
{
    const bool grown = systems.has(c.rsi);
    const uint32_t id = uint8_t(c.rax);
    if (ps::has_slot(id, grown) && c.r12 < ps::slots_for(grown)) {
        c.rbp = ps::slot_offset(id);
        c.rip = image_base() + SLOT_TEST_RVA;
        return;
    }
    c.rip = image_base() + LOOP_NEXT_RVA;
    if (!skip_said.exchange(true))
        swofty::log("[cap] %s: car id %u at position %llu has no slot in system 0x%llx (%u slots); it queues no light or "
                    "flame records (logged once)",
                    NAME, id, (unsigned long long)c.r12, (unsigned long long)c.rsi, ps::slots_for(grown));
}

void loop_next(C &c)
{
    c.r12 += 1;
    c.r14 = systems.has(c.rsi) ? ps::position_pointer(c.rsi, c.r12) : c.r14 + ps::SLOT_SIZE;
    c.rip = image_base() + LOOP_NEXT_TAIL_RVA;
}

void walk_step(C &c)
{
    const ps::WalkStep step = ps::walk_step(c.rbx + ps::SLOT_SIZE, systems.has(c.rsi));
    c.rbx = step.rbx;
    c.rip = image_base() + (step.done ? WALK_EXIT_RVA : WALK_BODY_RVA);
}

void flush_step(C &c)
{
    c.r12 += 1;
    c.r15 += ps::SHRED_STRIDE;
    const ps::FlushStep step = ps::flush_step(c.r15, systems.has(c.rsi));
    c.r14 += ps::SLOT_SIZE + step.r14_add;
    c.rip = image_base() + (step.done ? FLUSH_EXIT_RVA : FLUSH_BODY_RVA);
}

void release_added(uint64_t system)
{
    if (!systems.has(system))
        return;
    const uintptr_t base = image_base();
    const uint64_t pool = at<uint64_t>(system + SYSTEM_SHRED);
    const uint64_t shred = pool ? at<uint64_t>(pool + SHRED_VECTOR) : 0;
    const uint64_t world = at<uint64_t>(system + SYSTEM_WORLD);
    for (uint32_t id = ps::GAME_SLOTS; id < ps::SLOTS; id++) {
        const uint64_t slot = slot_of(system, id);
        if (!at<uint8_t>(slot + ps::SLOT_LIVE))
            continue;
        at<uint8_t>(slot + ps::SLOT_LIVE) = 0;
        if (shred) {
            const uint64_t begin = at<uint64_t>(shred + VECTOR_BEGIN), end = at<uint64_t>(shred + VECTOR_END);
            const uint64_t flag = begin + id * ps::SHRED_STRIDE + ps::SHRED_FLAG;
            if (ps::shred_entries(begin, end) > id && at<uint8_t>(flag)) {
                at<uint8_t>(flag) = 0;
                const uint64_t event[2] = {base + SHRED_EVENT_RVA, system};
                reinterpret_cast<QueueShred>(base + QUEUE_SHRED_RVA)(at<uint64_t>(slot + ps::SLOT_CAR), event);
            }
        }
        const uint32_t flames = at<uint32_t>(slot + ps::SLOT_FLAME_COUNT);
        for (uint32_t i = 0; i < flames; i++) {
            ps::FlameRelease release{at<uint64_t>(slot + ps::SLOT_FLAMES + i * sizeof(uint64_t)), 0};
            reinterpret_cast<UnregisterFlame>(base + UNREGISTER_FLAME_RVA)(world, &release);
        }
        at<uint32_t>(slot + ps::SLOT_FLAME_COUNT) = 0;
        std::memset(reinterpret_cast<void *>(slot), 0, ps::CLEARED_SIZE);
        std::memset(reinterpret_cast<void *>(slot + ps::SLOT_RELEASED), 0xff, ps::RELEASED_SIZE);
    }
}

uint32_t assign_flames(uint64_t slot, uint64_t entry, uint64_t world, uintptr_t base)
{
    const uint64_t first = at<uint64_t>(entry + ps::ENTRY_NODES), end = at<uint64_t>(entry + ps::ENTRY_NODES_END);
    const uint32_t kept = ps::flames_kept((end - first) / sizeof(uint64_t));
    uint32_t registered = 0;
    for (uint32_t i = 0; i < kept; i++) {
        const uint64_t flame = at<uint64_t>(first + i * sizeof(uint64_t));
        at<uint64_t>(slot + ps::SLOT_FLAMES + i * sizeof(uint64_t)) = flame;
        if (!flame)
            continue;
        ps::FlameRecord record{};
        record.entry = flame;
        record.name_vtable = base + NAME_VTABLE_RVA;
        record.capacity = ps::NAME_SIZE;
        record.name = record.buffer;
        ps::copy_name(reinterpret_cast<const char *>(flame + ps::FLAME_NAME), record.buffer);
        reinterpret_cast<RegisterFlame>(base + REGISTER_FLAME_RVA)(world, &record);
        at<uint32_t>(world + WORLD_FLAMES) += 1;
        registered++;
    }
    at<uint32_t>(slot + ps::SLOT_FLAME_COUNT) = kept;
    return registered;
}

void assign_added(uint64_t system)
{
    if (!systems.has(system))
        return;
    release_added(system);
    if (!at<uint8_t>(system + SYSTEM_ENABLED))
        return;
    const cap::VehicleTable live = cap::live_vehicle_table();
    if (!live.table || !live.count)
        return;
    const uintptr_t base = image_base();
    const auto find = reinterpret_cast<FindComponent>(base + FIND_COMPONENT_RVA);
    const uint64_t context = at<uint64_t>(base + FILTER_CONTEXT_RVA), filter = at<uint64_t>(base + FILTER_RVA);
    const uint64_t world = at<uint64_t>(system + SYSTEM_WORLD);
    const uint32_t count = std::min<uint32_t>(at<uint8_t>(live.count), ps::SLOTS);
    uint32_t taken = 0, lit = 0, flames = 0;
    for (uint32_t id = ps::GAME_SLOTS; id < count; id++) {
        if (filter && !reinterpret_cast<Filter>(filter)(context, id))
            continue;
        const uint64_t car = at<uint64_t>(live.table + id * sizeof(uint64_t));
        const uint64_t entity = car ? at<uint64_t>(car + CAR_ENTITY) : 0;
        if (!entity)
            continue;
        const uint64_t slot = slot_of(system, id), components = at<uint64_t>(entity + ENTITY_COMPONENTS);
        at<uint8_t>(slot + ps::SLOT_LIVE) = 1;
        at<uint64_t>(slot + ps::SLOT_CAR) = car;
        at<uint64_t>(slot + ps::SLOT_LIGHTS) = find(components, base + LIGHTS_TYPE_RVA);
        taken++;
        const uint64_t effects = find(components, base + EFFECTS_TYPE_RVA);
        if (!effects)
            continue;
        const auto *begin = reinterpret_cast<const uint64_t *>(at<uint64_t>(effects + COMPONENT_ENTRIES));
        const auto *end = reinterpret_cast<const uint64_t *>(at<uint64_t>(effects + COMPONENT_ENTRIES_END));
        if (const uint64_t lights = ps::find_named(begin, end, ps::LIGHTS_NAME)) {
            const uint64_t first = at<uint64_t>(lights + ps::ENTRY_NODES);
            if (first != at<uint64_t>(lights + ps::ENTRY_NODES_END)) {
                at<uint64_t>(slot + ps::SLOT_LIGHTS_NODE) = at<uint64_t>(first);
                lit++;
            }
        }
        if (const uint64_t entry = ps::find_named(begin, end, ps::FLAMES_NAME))
            flames += assign_flames(slot, entry, world, base);
    }
    if (taken && !assign_said.exchange(true))
        swofty::log("[cap] %s: %u cars past the game's %u slots took added slots in system 0x%llx (%u with a lights node, "
                    "%u flame entries registered; logged once)",
                    NAME, taken, ps::GAME_SLOTS, (unsigned long long)system, lit, flames);
}

void release_call(C &c) { release_added(c.rcx); }

void assign_call(C &c)
{
    const uint64_t system = c.rcx;
    c.rax = reinterpret_cast<Assign>(image_base() + ASSIGN_THUNK_RVA)(system);
    assign_added(system);
    c.rip = image_base() + ASSIGN_DONE_RVA;
}

template <uintptr_t C::*Studio, uintptr_t C::*Id, uintptr_t Within, uintptr_t Above> void id_bound(C &c)
{
    const bool within = uint8_t(c.*Id) <= ps::id_bound(systems.has(c.*Studio));
    c.rip = image_base() + (within ? Within : Above);
}

template <uintptr_t C::*Offset, uintptr_t C::*Id, uintptr_t Next> void slot_offset(C &c)
{
    c.*Offset = ps::index_offset(c.*Id);
    c.rip = image_base() + Next;
}

void slot58_slot(C &c)
{
    if (c.rbx >= ps::GAME_SLOTS && !systems.has(c.r13)) {
        c.rip = image_base() + SLOT58_SKIP;
        return;
    }
    c.rsi = ps::index_offset(c.rbx);
    c.rip = image_base() + SLOT58_NEXT;
}

void tyre_slot(C &c)
{
    c.rdi = ps::index_offset(at<uint64_t>(c.rsp + TYRE_INDEX));
    c.rip = image_base() + TYRE_NEXT;
}

uint64_t fnv1a(const uint8_t *bytes, size_t size)
{
    uint64_t h = 0xcbf29ce484222325ull;
    for (size_t i = 0; i < size; i++)
        h = (h ^ bytes[i]) * 0x100000001b3ull;
    return h;
}

bool bodies_match()
{
    for (const Body &b : BODIES) {
        const uintptr_t at = image_base() + b.rva;
        if (!swofty::mem::readable(at, b.size) || fnv1a(reinterpret_cast<const uint8_t *>(at), b.size) != b.fnv) {
            swofty::log("[cap] %s refused: the protected body at 0x%llx (0x%x bytes) differs from the one the core copies", NAME,
                        (unsigned long long)at, b.size);
            return false;
        }
    }
    return true;
}

uint64_t grown_studio()
{
    const uint64_t vehicles = at<uint64_t>(image_base() + RACING_VEHICLES_RVA);
    const uint64_t studio = vehicles ? at<uint64_t>(vehicles + VEHICLES_STUDIO) : 0;
    return systems.has(studio) ? studio : 0;
}

template <typename Write> void each_added_car(uint64_t list, Write &&write)
{
    const uint64_t studio = grown_studio();
    if (!studio)
        return;
    const auto *entry = reinterpret_cast<const uint64_t *>(at<uint64_t>(list));
    const auto *end = reinterpret_cast<const uint64_t *>(at<uint64_t>(list + sizeof(uint64_t)));
    for (; entry != end; ++entry) {
        const uint64_t car = at<uint64_t>(*entry + ENTRY_CAR);
        if (!car)
            continue;
        const uint32_t id = at<uint8_t>(car + CAR_ID);
        if (id >= ps::GAME_SLOTS && id < ps::SLOTS)
            write(*entry, studio + ps::index_offset(id));
    }
}

void brake_value(uint64_t entry, uint64_t slot)
{
    at<float>(slot + SLOT_BRAKE) =
        at<uint8_t>(entry + BRAKE_ON) ? at<float>(at<uint64_t>(image_base() + BRAKE_CONFIG_RVA) + BRAKE_LEVEL) : 0.0f;
    at<uint8_t>(slot + SLOT_LIGHT_SET) = 0;
}

void light_value(uint64_t self, uint64_t entry, uint64_t slot)
{
    if (at<uint8_t>(entry + LIGHT_ON)) {
        const uint64_t config = at<uint64_t>(image_base() + LIGHT_CONFIG_RVA);
        const float source = at<float>(at<uint64_t>(self + LIGHT_SOURCE) + SOURCE_LEVEL);
        const uint64_t pick = source > at<float>(image_base() + LIGHT_THRESHOLD_RVA) ? LIGHT_HIGH : LIGHT_LOW;
        at<float>(slot + SLOT_LIGHT) = at<float>(config + pick);
        at<float>(slot + SLOT_BRAKE) = LIGHT_FULL;
        at<float>(slot + SLOT_LIGHT_SECOND) = at<float>(config + pick + LIGHT_SECOND);
    } else {
        at<float>(slot + SLOT_BRAKE) = 0.0f;
    }
    at<uint8_t>(slot + SLOT_LIGHT_SET) = 1;
}

constexpr size_t TWIN_COUNT = 6;
safetyhook::InlineHook *twins[TWIN_COUNT] = {};

void game_twin(size_t i, uint64_t self, uint64_t arg)
{
    if (twins[i])
        twins[i]->unsafe_call<void>(self, arg);
}

void brake_on_twin(uint64_t self, uint64_t arg)
{
    game_twin(0, self, arg);
    each_added_car(self + BRAKE_LIST, brake_value);
}

void brake_off_twin(uint64_t self, uint64_t arg)
{
    game_twin(1, self, arg);
    each_added_car(self + BRAKE_LIST, brake_value);
}

void brake_stream_twin(uint64_t self, uint64_t arg)
{
    game_twin(2, self, arg);
    each_added_car(self + STREAM_LIST, [](uint64_t entry, uint64_t slot) {
        if (at<uint8_t>(entry + BRAKE_ON) != at<uint8_t>(entry + BRAKE_WAS))
            brake_value(entry, slot);
    });
}

void light_reset_twin(uint64_t self, uint64_t arg)
{
    game_twin(3, self, arg);
    each_added_car(self + LIGHT_LIST, [](uint64_t, uint64_t slot) {
        at<float>(slot + SLOT_BRAKE) = 0.0f;
        at<uint8_t>(slot + SLOT_LIGHT_SET) = 1;
    });
}

void light_twin(size_t i, uint64_t self, uint64_t arg)
{
    game_twin(i, self, arg);
    each_added_car(self + LIGHT_LIST, [self](uint64_t entry, uint64_t slot) { light_value(self, entry, slot); });
}

void light_on_twin(uint64_t self, uint64_t arg) { light_twin(4, self, arg); }

void light_off_twin(uint64_t self, uint64_t arg) { light_twin(5, self, arg); }

struct TwinThunk {
    uintptr_t rva;
    std::span<const uint8_t> bytes;
    Twin detour;
};

constexpr TwinThunk TWINS[] = {
    {0x2f4ac60, BRAKE_ON_THUNK, brake_on_twin},         {0x2f4ad10, BRAKE_OFF_THUNK, brake_off_twin},
    {0x2f4ae00, BRAKE_STREAM_THUNK, brake_stream_twin}, {0x2f52090, LIGHT_RESET_THUNK, light_reset_twin},
    {0x2f525d0, LIGHT_ON_THUNK, light_on_twin},         {0x2f526e0, LIGHT_OFF_THUNK, light_off_twin}};
static_assert(std::size(TWINS) == TWIN_COUNT);

bool stage_twins()
{
    for (size_t i = 0; i < std::size(TWINS); i++) {
        const TwinThunk &t = TWINS[i];
        const cap::hooked::Extent extent{image_base() + t.rva, uint32_t(t.bytes.size()), 0};
        size_t a = 0, b = 0;
        if (!exact_attach::matches({t.rva, t.bytes}) || cap::hooked::overlap(std::span(&extent, 1), claims().extents, a, b)) {
            swofty::log("[cap] %s refused: the thunk 0x%llx differs or is claimed", NAME, (unsigned long long)extent.at);
            return false;
        }
        auto hook = safetyhook::InlineHook::create(reinterpret_cast<void *>(extent.at), reinterpret_cast<void *>(t.detour),
                                                   safetyhook::InlineHook::StartDisabled);
        if (!hook || hook->original_bytes().size() != t.bytes.size()) {
            swofty::log("[cap] %s refused: the detour at 0x%llx failed or covers more than the thunk", NAME,
                        (unsigned long long)extent.at);
            return false;
        }
        twins[i] = new safetyhook::InlineHook(std::move(*hook));
    }
    return true;
}

void drop_twins()
{
    for (auto *&hook : twins) {
        delete hook;
        hook = nullptr;
    }
}

size_t enable_twins()
{
    size_t enabled = 0;
    for (size_t i = 0; i < std::size(TWINS); i++) {
        if (!twins[i]->enable()) {
            swofty::log("[cap] %s: the thunk 0x%llx did not enable; ids past %u miss that light update", NAME,
                        (unsigned long long)(image_base() + TWINS[i].rva), ps::GAME_SLOTS - 1);
            continue;
        }
        claims().add(NAME, "exact Steam parameter studio light thunk",
                     {image_base() + TWINS[i].rva, uint32_t(TWINS[i].bytes.size()), 0});
        enabled++;
    }
    return enabled;
}

constexpr std::array<exact_attach::ExactHook, 27> SITES{{
    {{0x7e75d3, ALLOC_SIZE}, alloc_size},
    {{0x7e75f4, BUILT}, built},
    {{0x45ab820, SLOT_INDEX}, slot_index},
    {{0x45ab7f0, LOOP_NEXT}, loop_next},
    {{0x45abb30, WALK_STEP}, walk_step},
    {{0x45ab2b0, FLUSH_STEP}, flush_step},
    {{0x33896c4, RELEASE_CALL}, release_call},
    {{0x45ab033, DISABLE_RELEASE_CALL}, release_call},
    {{0x33896d4, ASSIGN_CALL}, assign_call},
    {{0x2f4a9f1, BRAKE_A_ABOVE}, id_bound<&C::r9, &C::r10, BRAKE_A_ON, BRAKE_A_SKIP>},
    {{0x2f4aa04, BRAKE_A_WITHIN}, id_bound<&C::r9, &C::r10, BRAKE_A_RUN, BRAKE_A_OFF>},
    {{0x2f4a980, BRAKE_A_SLOT}, slot_offset<&C::r8, &C::r10, BRAKE_A_NEXT>},
    {{0x2f4ac2c, BRAKE_B_ABOVE}, id_bound<&C::r10, &C::r11, BRAKE_B_ON, BRAKE_B_SKIP>},
    {{0x2f4ac45, BRAKE_B_WITHIN}, id_bound<&C::r10, &C::r11, BRAKE_B_RUN, BRAKE_B_OFF>},
    {{0x2f4ab6e, BRAKE_BC_SLOT}, slot_offset<&C::r9, &C::r11, BRAKE_B_NEXT>},
    {{0x2f4afb5, BRAKE_C_ABOVE}, id_bound<&C::r10, &C::r11, BRAKE_C_ON, BRAKE_C_SKIP>},
    {{0x2f4afce, BRAKE_C_WITHIN}, id_bound<&C::r10, &C::r11, BRAKE_C_RUN, BRAKE_C_OFF>},
    {{0x2f4af0a, BRAKE_BC_SLOT}, slot_offset<&C::r9, &C::r11, BRAKE_C_NEXT>},
    {{0x2f51b31, LIGHT_ON_ABOVE}, id_bound<&C::rax, &C::r9, LIGHT_ON_RUN, LIGHT_ON_SKIP>},
    {{0x2f51b8b, LIGHT_OFF_ABOVE}, id_bound<&C::rax, &C::r9, LIGHT_OFF_RUN, LIGHT_OFF_SKIP>},
    {{0x2f51b5f, LIGHT_SLOT}, slot_offset<&C::rdx, &C::r9, LIGHT_ON_NEXT>},
    {{0x2f51b95, LIGHT_SLOT}, slot_offset<&C::rdx, &C::r9, LIGHT_OFF_NEXT>},
    {{0x2f51ba7, LIGHT_SLOT}, slot_offset<&C::rdx, &C::r9, LIGHT_SET_NEXT>},
    {{0x173e71, SLOT58_SLOT}, slot58_slot},
    {{0x45ad646, WIPER_SLOT}, slot_offset<&C::r15, &C::rax, WIPER_NEXT>},
    {{0x45aebf5, WHEEL_SLOT}, slot_offset<&C::rcx, &C::r14, WHEEL_NEXT>},
    {{0x45af973, TYRE_SLOT}, tyre_slot},
}};

void install()
{
    if (!exact_attach::switched_on("SWOFTY_CAP_PARAM_STUDIO_SLOTS"))
        return;
    const exact_attach::ExactBytes checks[] = {{0x7e75d8, ALLOC_CALL},           {0x7e75ef, CTOR_CALL},
                                               {0x45aa6e0, CTOR_THUNK},          {0x145aa68d, CTOR_SLOTS_END},
                                               {0x145aa880, CTOR_SLOT_STEP},     {0x45ab792, POSITION_FIRST},
                                               {0x45ab7fa, LOOP_NEXT_TAIL},      {0x45ab818, ID_READ},
                                               {0x45ab827, SLOT_TEST},           {0x45ab8ea, POSITION_USE},
                                               {0x45abb1d, WALK_FIRST},          {0x45abb37, WALK_END},
                                               {0x45abb40, WALK_BODY},           {0x45ab283, FLUSH_FIRST},
                                               {0x45ab2ba, FLUSH_SLOT_STEP},     {0x45ab2c1, FLUSH_END},
                                               {0x45ab2ca, FLUSH_BODY},          {0x45ab0c0, RELEASE_THUNK},
                                               {0x45afe20, ASSIGN_THUNK},        {0x145ab2bd, RELEASE_BOUND},
                                               {0x145ab2c7, RELEASE_SLOT},       {0x145ab296, RELEASE_CLEAR},
                                               {0x145ab319, RELEASE_SHRED},      {0x145ab380, RELEASE_FLAME},
                                               {0x145c8316, ASSIGN_RELEASE},     {0x145c83aa, ASSIGN_BOUND},
                                               {0x145c83c3, ASSIGN_SLOT},        {0x145c83e2, ASSIGN_LIGHTS},
                                               {0x145c8422, ASSIGN_LIGHTS_NAME}, {0x145c8480, ASSIGN_FLAMES_NAME},
                                               {0x145c853b, ASSIGN_FLAME_LIMIT}, {0x145c8545, ASSIGN_FLAME_STORE},
                                               {0x145c836c, ASSIGN_FLAME_COUNT}, {0x145c8519, ASSIGN_REGISTER},
                                               {0x145c8523, ASSIGN_REGISTERED},  {0x145c85f4, ASSIGN_NAME_LIMIT},
                                               {0x33896c0, STUDIO_ARG},          {0x33896d0, STUDIO_ARG},
                                               {0x33896d9, ASSIGN_DONE},         {0x45ab02c, DISABLE_ARG},
                                               {0x2f4a9ca, BRAKE_A_STUDIO},      {0x2f4a9e2, BRAKE_A_ID},
                                               {0x2f4ac01, BRAKE_BC_STUDIO},     {0x2f4ac1d, BRAKE_BC_ID},
                                               {0x2f4af8e, BRAKE_BC_STUDIO},     {0x2f4afa6, BRAKE_BC_ID},
                                               {0x2f51af8, LIGHT_STUDIO},        {0x2f51b21, LIGHT_ID},
                                               {0x173e6d, SLOT58_STUDIO},        {0x173e78, SLOT58_LIVE},
                                               {0x45ad621, WIPER_INDEX},         {0x45ad63b, WIPER_TAIL},
                                               {0x45aebeb, WHEEL_TAIL},          {0x45af966, TYRE_TAIL}};
    if (runtime::build_exe_sha() != cap::placement::STEAM_SHA) {
        swofty::log("[cap] %s refused: exact Steam image required", NAME);
        return;
    }
    if (!bodies_match() || !stage_twins()) {
        drop_twins();
        return;
    }
    if (!exact_attach::attach(NAME, checks, SITES, "exact Steam parameter studio slots")) {
        drop_twins();
        return;
    }
    const size_t lights = enable_twins();
    ps::plan_attached.store(true, std::memory_order_release);
    swofty::log("[cap] %s attached: the parameter studio is made with %u vehicle slots, the added ones after its tail, the "
                "core assigns and releases those past the game's %u, and %zu of %zu protected light updates write them",
                NAME, ps::SLOTS, ps::GAME_SLOTS, lights, std::size(TWINS));
}

} // namespace param_studio_slots_attach
