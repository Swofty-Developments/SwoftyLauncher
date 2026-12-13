// Host unit test of career.looks (native/f1m/core/looks.cpp) over a fake game: a name pool, an object array, classes
// with their properties, class default objects, archetypes and instances in plain memory, and a ProcessEvent that
// answers Conv_StringToName and LoadAsset_Blocking. Covers the writes of a look set (soft paths, object pointers,
// class defaults and archetypes of a class and its subclasses, a class loaded on demand), the refusals (a path outside
// /Game/Swofty/Seasons, a live car), the failures that leave everything stock, and the restore that puts back exactly
// the stock bytes.
#include <algorithm>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include <swofty/json.hpp>

#include "capabilities.hpp"
#include "looks.hpp"
#include "sites.hpp"
#include "ue.hpp"

#include "check.hpp"

using check::expect;
using check::has;
using namespace f1m;

namespace {

constexpr uintptr_t PE = 0x7000;

struct World final : Platform {
    std::deque<std::vector<uint8_t>> blobs;
    std::vector<std::pair<uintptr_t, size_t>> mem;
    std::map<std::string, uint32_t> names;
    std::vector<uintptr_t> items;
    std::vector<uint8_t> *pool = nullptr, *block = nullptr, *arr = nullptr, *chunk = nullptr, *chunks = nullptr;
    uint32_t cursor = 0;
    uintptr_t cls_class = 0, cls_function = 0, field_struct = 0, field_object = 0, field_str = 0, field_soft = 0;
    std::map<std::string, uintptr_t> assets;
    std::map<std::string, std::function<void()>> on_load;
    uintptr_t conv = 0, conv_cdo = 0, load = 0, load_cdo = 0;
    int fail_write_at = -1, writes = 0, calls = 0;
    bool break_load = false;

    uintptr_t alloc(size_t n)
    {
        blobs.emplace_back(n, 0);
        auto at = reinterpret_cast<uintptr_t>(blobs.back().data());
        mem.emplace_back(at, n);
        return at;
    }
    bool mapped(uintptr_t at, size_t n) const
    {
        for (const auto &[lo, size] : mem)
            if (at >= lo && at - lo <= size && size - (at - lo) >= n)
                return true;
        return false;
    }
    bool read(uintptr_t at, void *out, size_t n) override
    {
        if (!mapped(at, n))
            return false;
        std::memcpy(out, reinterpret_cast<const void *>(at), n);
        return true;
    }
    bool write(uintptr_t at, const void *in, size_t n) override
    {
        if (!mapped(at, n) || writes++ == fail_write_at)
            return false;
        std::memcpy(reinterpret_cast<void *>(at), in, n);
        return true;
    }
    bool call(uintptr_t fn, uintptr_t obj, uintptr_t func, uintptr_t parms, uintptr_t *ret) override;
    bool try_lock(uintptr_t) override { return true; }
    void unlock(uintptr_t) override {}
    std::string hook(Hook, uintptr_t, uintptr_t, bool) override { return {}; }

    template <class T> void set(uintptr_t at, T v) { std::memcpy(reinterpret_cast<void *>(at), &v, sizeof v); }
    template <class T> T get(uintptr_t at) const
    {
        T v;
        std::memcpy(&v, reinterpret_cast<const void *>(at), sizeof v);
        return v;
    }

    uint32_t name(const std::string &text)
    {
        auto it = names.find(text);
        if (it != names.end())
            return it->second;
        uint32_t off = cursor;
        set<uint16_t>(reinterpret_cast<uintptr_t>(block->data()) + off, static_cast<uint16_t>(text.size() << 6));
        std::memcpy(block->data() + off + 2, text.data(), text.size());
        cursor += static_cast<uint32_t>((2 + text.size() + 1) & ~size_t(1));
        return names[text] = off / 2;
    }

    World()
    {
        uintptr_t pool_at = alloc(0x100), block_at = alloc(0x20000), arr_at = alloc(0x40), chunk_at = alloc(0x18 * 4096), chunks_at = alloc(8);
        (void)pool_at;
        (void)arr_at;
        pool = &blobs[0];
        block = &blobs[1];
        arr = &blobs[2];
        chunk = &blobs[3];
        chunks = &blobs[4];
        set<uintptr_t>(pool_at + ue::POOL_BLOCKS, block_at);
        set<uintptr_t>(chunks_at, chunk_at);
        set<uintptr_t>(arr_at + ue::ARRAY_OBJECTS, chunks_at);
        name("None");
        cls_class = object(0, "Class");
        set<uintptr_t>(cls_class + ue::OBJ_CLASS, cls_class);
        cls_function = object(0, "Function");
        uintptr_t fc_struct = alloc(0x20), fc_object = alloc(0x20), fc_str = alloc(0x20), fc_soft = alloc(0x20);
        set<uint32_t>(fc_struct, name("StructProperty"));
        set<uint32_t>(fc_object, name("ObjectProperty"));
        set<uint32_t>(fc_str, name("StrProperty"));
        set<uint32_t>(fc_soft, name("SoftObjectProperty"));
        field_struct = fc_struct;
        field_object = fc_object;
        field_str = fc_str;
        field_soft = fc_soft;
        conv_setup();
    }

    uintptr_t pool_addr() const { return reinterpret_cast<uintptr_t>(pool->data()); }
    uintptr_t array_addr() const { return reinterpret_cast<uintptr_t>(arr->data()); }

    uintptr_t object(uintptr_t cls, const std::string &nm, uint32_t flags = 0, uintptr_t outer = 0, uintptr_t super = 0)
    {
        uintptr_t o = alloc(0x200);
        set<uint32_t>(o + ue::OBJ_FLAGS, flags);
        set<uintptr_t>(o + ue::OBJ_CLASS, cls);
        set<uint32_t>(o + ue::OBJ_NAME, name(nm));
        set<uintptr_t>(o + ue::OBJ_OUTER, outer);
        set<uintptr_t>(o + ue::STRUCT_SUPER, super);
        auto n = static_cast<uint32_t>(items.size());
        items.push_back(o);
        set<uintptr_t>(reinterpret_cast<uintptr_t>(chunk->data()) + n * ue::ITEM_SIZE, o);
        set<int32_t>(array_addr() + ue::ARRAY_COUNT, static_cast<int32_t>(items.size()));
        return o;
    }
    void item_flags(uintptr_t o, uint32_t f)
    {
        for (size_t i = 0; i < items.size(); i++)
            if (items[i] == o)
                set<uint32_t>(reinterpret_cast<uintptr_t>(chunk->data()) + i * ue::ITEM_SIZE + ue::ITEM_FLAGS, f);
    }
    uintptr_t cls(const std::string &nm, uintptr_t super = 0) { return object(cls_class, nm, 0, 0, super); }
    uintptr_t prop(uintptr_t owner, const std::string &nm, uintptr_t fclass, uint32_t offset, uint32_t size)
    {
        uintptr_t f = alloc(0x60);
        set<uintptr_t>(f + ue::FIELD_CLASS, fclass);
        set<uint32_t>(f + ue::FIELD_NAME, name(nm));
        set<uint32_t>(f + ue::PROP_ELEMENT_SIZE, size);
        set<uint32_t>(f + ue::PROP_OFFSET, offset);
        set<uintptr_t>(f + ue::FIELD_NEXT, get<uintptr_t>(owner + ue::STRUCT_CHILD_PROPS));
        set<uintptr_t>(owner + ue::STRUCT_CHILD_PROPS, f);
        return f;
    }
    uintptr_t cdo(uintptr_t c, uint32_t flags = ue::RF_CLASS_DEFAULT) { return object(c, "Default__" + std::string(nm_of(c)), flags); }
    std::string nm_of(uintptr_t o) { return Reflection(*this, array_addr(), pool_addr()).object_name(o); }
    uintptr_t asset(const std::string &path, const std::string &nm)
    {
        uintptr_t o = object(0, nm);
        assets[path] = o;
        return o;
    }

    struct Layout {
        uint32_t in_off = 0, rv_off = 16;
    };
    void conv_setup()
    {
        uintptr_t lib_s = cls("KismetStringLibrary"), lib_y = cls("KismetSystemLibrary");
        conv_cdo = object(lib_s, "Default__KismetStringLibrary", ue::RF_CLASS_DEFAULT);
        load_cdo = object(lib_y, "Default__KismetSystemLibrary", ue::RF_CLASS_DEFAULT);
        conv = object(cls_function, "Conv_StringToName", 0, lib_s);
        load = object(cls_function, "LoadAsset_Blocking", 0, lib_y);
        prop(conv, "InString", field_str, 0, 16);
        prop(conv, "ReturnValue", field_struct, 16, 8);
        set<uint32_t>(conv + ue::STRUCT_PROPS_SIZE, 24);
        prop(load, "Asset", field_soft, 0, 40);
        prop(load, "ReturnValue", field_object, 40, 8);
        set<uint32_t>(load + ue::STRUCT_PROPS_SIZE, 48);
    }
    std::string text_of(uint32_t index) { return Reflection(*this, array_addr(), pool_addr()).name(index); }
};

bool World::call(uintptr_t fn, uintptr_t, uintptr_t func, uintptr_t parms, uintptr_t *ret)
{
    if (fn != PE)
        return false;
    calls++;
    *ret = 0;
    if (func == conv) {
        auto data = get<uintptr_t>(parms);
        auto num = get<int32_t>(parms + 8);
        std::string s;
        for (int32_t i = 0; i + 1 < num; i++)
            s.push_back(static_cast<char>(get<char16_t>(data + i * 2)));
        set<uint32_t>(parms + 16, name(s));
        return true;
    }
    if (func == load) {
        if (break_load)
            return false;
        std::string path = text_of(get<uint32_t>(parms + 8)) + "." + text_of(get<uint32_t>(parms + 16));
        if (auto cb = on_load.find(path); cb != on_load.end()) {
            cb->second();
            on_load.erase(cb);
        }
        auto it = assets.find(path);
        set<uintptr_t>(parms + 40, it == assets.end() ? 0 : it->second);
        return true;
    }
    return false;
}

const char *CAR = "/Game/Swofty/Seasons/2021/Cars/DA_CarDataAsset.DA_CarDataAsset";
const char *MAT = "/Game/Swofty/Seasons/2021/Cars/DA_CarTeamMaterial.DA_CarTeamMaterial";
const char *WHEEL = "/Game/Swofty/Seasons/2021/Cars/DA_CarTeamMaterial_FrontRight.DA_CarTeamMaterial_FrontRight";

struct Scene {
    World w;
    uintptr_t car_actor, bp_car, ui_car, controller_bp, wheel_bp;
    uintptr_t cdo_car, cdo_bp, cdo_ui, tmpl_ctrl, cdo_ctrl, cdo_wheel, a_car, a_mat, a_wheel;
    uint8_t stock_path[16], stock_ptr[8];

    Scene()
    {
        car_actor = w.cls("CarActor");
        bp_car = w.cls("BP_BaseCar2022_Actor_C", car_actor);
        ui_car = w.cls("UICar_C", car_actor);
        uintptr_t ctrl = w.cls("CarMaterialController");
        controller_bp = w.cls("BP_CarMaterialController_C", ctrl);
        wheel_bp = w.cls("BP_WheelFront_A_Right_C");
        w.prop(car_actor, "CarDataAssetObject", w.field_struct, 0x100, 32);
        w.prop(car_actor, "CarDataAsset", w.field_object, 0x140, 8);
        w.prop(ctrl, "TeamMaterialData", w.field_object, 0x100, 8);
        w.prop(wheel_bp, "MaterialData", w.field_object, 0x100, 8);
        w.prop(wheel_bp, "Label", w.field_str, 0x120, 16);
        cdo_car = w.cdo(car_actor);
        cdo_bp = w.cdo(bp_car);
        cdo_ui = w.cdo(ui_car);
        cdo_ctrl = w.cdo(controller_bp);
        tmpl_ctrl = w.object(controller_bp, "BP_CarMaterialController_GEN_VARIABLE", ue::RF_ARCHETYPE);
        cdo_wheel = w.cdo(wheel_bp);
        a_car = w.asset(CAR, "DA_CarDataAsset");
        a_mat = w.asset(MAT, "DA_CarTeamMaterial");
        a_wheel = w.asset(WHEEL, "DA_CarTeamMaterial_FrontRight");
        for (uintptr_t c : {cdo_car, cdo_bp, cdo_ui}) {
            w.set<uint32_t>(c + 0x100, w.name("/Game/Cars/DA_CarDataAsset"));
            w.set<uint32_t>(c + 0x108, w.name("DA_CarDataAsset"));
            w.set<uintptr_t>(c + 0x118, 0xdeadbeef);
        }
        for (uintptr_t c : {cdo_ctrl, tmpl_ctrl})
            w.set<uintptr_t>(c + 0x100, 0x1111);
        w.set<uintptr_t>(cdo_wheel + 0x100, 0x2222);
    }
    std::string soft(uintptr_t o) { return w.text_of(w.get<uint32_t>(o + 0x100)) + "." + w.text_of(w.get<uint32_t>(o + 0x108)); }
    bool stock()
    {
        return soft(cdo_car) == "/Game/Cars/DA_CarDataAsset.DA_CarDataAsset" && soft(cdo_bp) == soft(cdo_car) && soft(cdo_ui) == soft(cdo_car) &&
               w.get<uintptr_t>(cdo_ctrl + 0x100) == 0x1111 && w.get<uintptr_t>(tmpl_ctrl + 0x100) == 0x1111 &&
               w.get<uintptr_t>(cdo_wheel + 0x100) == 0x2222;
    }
    Looks make() { return Looks(w, Reflection(w, w.array_addr(), w.pool_addr()), PE); }
};

std::string set_json(const std::string &extra = {})
{
    return std::string("{\"set\":\"2021\",\"writes\":[") +
           "{\"class\":\"CarActor\",\"property\":\"CarDataAssetObject\",\"asset\":\"" + CAR + "\"}," +
           "{\"class\":\"CarMaterialController\",\"property\":\"TeamMaterialData\",\"asset\":\"" + MAT + "\"}," +
           "{\"class\":\"BP_WheelFront_A_Right_C\",\"property\":\"MaterialData\",\"asset\":\"" + WHEEL + "\"}" + extra + "]}";
}

void writes_and_restore()
{
    Scene s;
    Looks l = s.make();
    std::string out;
    Status st = l.apply(set_json(), &out);
    expect(st.ok() && l.applied(), "a look set applies: " + text(st) + " " + out);
    expect(has(out, "\"targets\":6"), "it wrote the class default of CarActor and of both subclasses, the controller's default and archetype, the wheel's default: " + out);
    expect(s.soft(s.cdo_car) == CAR && s.soft(s.cdo_bp) == CAR && s.soft(s.cdo_ui) == CAR,
           "the soft path on every CarActor class default is the season asset, a subclass's too");
    expect(s.w.get<uintptr_t>(s.cdo_ctrl + 0x100) == s.a_mat && s.w.get<uintptr_t>(s.tmpl_ctrl + 0x100) == s.a_mat,
           "an object pointer is the loaded asset, on the class default and the archetype");
    expect(s.w.get<uintptr_t>(s.cdo_wheel + 0x100) == s.a_wheel, "the wheel blueprint's default is the season wheel asset");
    expect(s.w.get<uintptr_t>(s.cdo_car + 0x118) == 0xdeadbeef && s.w.get<uint32_t>(s.cdo_car + 0x110) == 0,
           "nothing else on the object changed (the sub path and its neighbours)");
    std::string status = l.status_json();
    expect(has(status, "\"applied\":true") && has(status, "\"stock\":false"), "status says applied and not stock: " + status);
    st = l.restore(&out);
    expect(st.ok() && s.stock() && !l.applied() && has(out, "\"stock\":true") && has(out, "\"was_applied\":true"),
           "restore puts every stock value back, byte for byte: " + out);
    expect(has(l.status_json(), "\"applied\":false"), "status says nothing applied after the restore");
    st = l.restore(&out);
    expect(st.ok() && has(out, "\"was_applied\":false") && s.stock(), "a second restore is a no-op");
}

void probe_reads_only()
{
    Scene s;
    Looks l = s.make();
    std::string out;
    int calls = s.w.calls, writes = s.w.writes;
    Status st = l.probe("{\"writes\":[{\"class\":\"CarActor\",\"property\":\"CarDataAssetObject\"},{\"class\":\"CarMaterialController\",\"property\":\"TeamMaterialData\"}]}", &out);
    expect(st.ok() && has(out, "\"cdo\":3") && has(out, "\"archetype\":0") && has(out, "\"instances\":0") && has(out, "\"type\":\"StructProperty\"") &&
               has(out, "\"offset\":256") && has(out, "\"archetype\":1"),
           "probe lists the class defaults, archetypes and instances with the property's type and offset: " + out);
    expect(s.w.calls == calls && s.w.writes == writes && !l.applied() && s.stock(), "probe calls nothing in the game and writes nothing");
    s.w.object(s.bp_car, "BP_BaseCar2022_Actor_C_0");
    st = l.probe("{\"writes\":[{\"class\":\"CarActor\",\"property\":\"CarDataAssetObject\"}]}", &out);
    expect(has(out, "\"instances\":1") && has(out, "BP_BaseCar2022_Actor_C_0"), "an instance is counted and named");
    expect(l.probe("{}", &out).code == Code::refused, "a probe with no writes is refused");
}

void exact_class()
{
    Scene s;
    uintptr_t base = s.w.cls("BP_WheelBase_C");
    s.w.set<uintptr_t>(s.wheel_bp + ue::STRUCT_SUPER, base);
    s.w.prop(base, "MaterialData", s.w.field_object, 0x100, 8);
    uintptr_t base_cdo = s.w.cdo(base);
    s.w.set<uintptr_t>(base_cdo + 0x100, 0x4444);
    Looks l = s.make();
    std::string out;
    Status st = l.apply(std::string("{\"set\":\"x\",\"writes\":[{\"class\":\"BP_WheelBase_C\",\"exact\":true,\"property\":\"MaterialData\",\"asset\":\"") +
                            MAT + "\"}]}",
                        &out);
    expect(st.ok() && has(out, "\"targets\":1") && s.w.get<uintptr_t>(base_cdo + 0x100) == s.a_mat && s.w.get<uintptr_t>(s.cdo_wheel + 0x100) == 0x2222,
           "an exact write hits the parent's default only, not its subclasses': " + out);
    st = l.apply(std::string("{\"set\":\"x\",\"writes\":[{\"class\":\"BP_WheelBase_C\",\"property\":\"MaterialData\",\"asset\":\"") + MAT + "\"}]}",
                 &out);
    expect(st.ok() && has(out, "\"targets\":2") && s.w.get<uintptr_t>(s.cdo_wheel + 0x100) == s.a_mat, "without exact the subclass's default is written too");
    l.restore(&out);
    expect(s.w.get<uintptr_t>(base_cdo + 0x100) == 0x4444 && s.w.get<uintptr_t>(s.cdo_wheel + 0x100) == 0x2222, "both restored");
}

void second_set_restores_first()
{
    Scene s;
    Looks l = s.make();
    std::string out;
    l.apply(set_json(), &out);
    s.w.assets["/Game/Swofty/Seasons/2022/Cars/DA_CarTeamMaterial.DA_CarTeamMaterial"] = s.w.object(0, "DA_CarTeamMaterial");
    Status st = l.apply("{\"set\":\"2022\",\"writes\":[{\"class\":\"CarMaterialController\",\"property\":\"TeamMaterialData\","
                        "\"asset\":\"/Game/Swofty/Seasons/2022/Cars/DA_CarTeamMaterial.DA_CarTeamMaterial\"}]}",
                        &out);
    expect(st.ok() && s.soft(s.cdo_car) == "/Game/Cars/DA_CarDataAsset.DA_CarDataAsset" && s.w.get<uintptr_t>(s.cdo_wheel + 0x100) == 0x2222,
           "a second set puts the first back before it writes, so what it does not name is stock");
    l.restore(&out);
    expect(s.stock(), "and restore after it is stock");
}

void refusals()
{
    Scene s;
    Looks l = s.make();
    std::string out;
    auto one = [&](const std::string &asset) {
        return "{\"set\":\"x\",\"writes\":[{\"class\":\"CarActor\",\"property\":\"CarDataAssetObject\",\"asset\":\"" + asset + "\"}]}";
    };
    expect(l.apply(one("/Game/Cars/DA_CarDataAsset.DA_CarDataAsset"), &out).code == Code::refused && s.stock(),
           "a stock asset path is refused (only /Game/Swofty/Seasons/ paths)");
    expect(l.apply(one("/Game/Swofty/Seasons/../Cars/X.X"), &out).code == Code::refused, "a path with .. is refused");
    expect(l.apply(one("/Game/Swofty/Seasons/2021/X"), &out).code == Code::refused, "a path with no asset name is refused");
    expect(l.apply("{\"set\":\"x\",\"writes\":[]}", &out).code == Code::refused && l.apply("nope", &out).code == Code::refused,
           "an empty or malformed set is refused");
    expect(l.apply("{\"set\":\"x\",\"writes\":[{\"class\":\"Car Actor\",\"property\":\"P\",\"asset\":\"" + std::string(CAR) + "\"}]}", &out).code == Code::refused,
           "a class name with a space is refused");
    expect(s.stock() && !l.applied() && s.w.calls == 0, "refusals touch nothing and call nothing in the game");
}

void busy_with_a_live_car()
{
    Scene s;
    Looks l = s.make();
    std::string out;
    uintptr_t car = s.w.object(s.bp_car, "BP_BaseCar2022_Actor_C_0");
    Status st = l.apply(set_json(), &out);
    expect(st.code == Code::busy && has(st.reason, "BP_BaseCar2022_Actor_C_0") && s.stock() && !l.applied(),
           "a live car blocks the apply and nothing is written: " + text(st));
    s.w.item_flags(car, 1u << 21);
    st = l.apply(set_json(), &out);
    expect(st.ok(), "a car the engine already marked garbage does not block: " + text(st));
    l.restore(&out);
    uintptr_t comp = s.w.object(s.controller_bp, "BP_CarMaterialController_C_3");
    st = l.apply(set_json(), &out);
    expect(st.code == Code::busy && has(st.reason, "BP_CarMaterialController_C_3") && s.stock(), "a live material controller blocks it too");
    (void)comp;
}

void failures_leave_stock()
{
    Scene s;
    Looks l = s.make();
    std::string out;
    s.w.assets.erase(WHEEL);
    Status st = l.apply(set_json(), &out);
    expect(st.code == Code::failed && has(st.reason, "did not load") && s.stock() && !l.applied(), "an asset that does not load fails with nothing written: " + text(st));
    s.w.assets[WHEEL] = s.a_wheel;
    st = l.apply("{\"set\":\"x\",\"writes\":[{\"class\":\"CarActor\",\"property\":\"Nope\",\"asset\":\"" + std::string(CAR) + "\"}]}", &out);
    expect(st.code == Code::failed && has(st.reason, "no property Nope") && s.stock(), "an unknown property fails: " + text(st));
    st = l.apply("{\"set\":\"x\",\"writes\":[{\"class\":\"BP_WheelFront_A_Right_C\",\"property\":\"Label\",\"asset\":\"" + std::string(WHEEL) + "\"}]}", &out);
    expect(st.code == Code::failed && has(st.reason, "StrProperty") && s.stock(), "a property that is not a soft path or an object pointer fails: " + text(st));
    st = l.apply("{\"set\":\"x\",\"writes\":[{\"class\":\"NoSuchClass\",\"property\":\"P\",\"asset\":\"" + std::string(CAR) + "\"}]}", &out);
    expect(st.code == Code::failed && has(st.reason, "not in memory") && s.stock(), "a class the game has not loaded fails, naming class_asset: " + text(st));
    s.w.break_load = true;
    st = l.apply(set_json(), &out);
    expect(st.code == Code::failed && has(st.reason, "faulted") && s.stock(), "a loader call that faults fails: " + text(st));
    s.w.break_load = false;
    s.w.writes = 0;
    s.w.fail_write_at = 3;
    st = l.apply(set_json(), &out);
    expect(st.code == Code::failed && has(st.reason, "put back") && !l.applied(), "a write that does not read back fails: " + text(st));
    s.w.fail_write_at = -1;
    expect(s.stock(), "and the writes before it were put back");
}

void class_loaded_on_demand()
{
    Scene s;
    Looks l = s.make();
    std::string out;
    const char *bp = "/Game/Cars/Wheels/BP_WheelRear_A_Left.BP_WheelRear_A_Left_C";
    uintptr_t rear = 0, rear_cdo = 0;
    s.w.assets[bp] = s.w.object(0, "BP_WheelRear_A_Left_C");
    s.w.on_load[bp] = [&] {
        rear = s.w.cls("BP_WheelRear_A_Left_C");
        s.w.prop(rear, "MaterialData", s.w.field_object, 0x100, 8);
        rear_cdo = s.w.cdo(rear);
        s.w.set<uintptr_t>(rear_cdo + 0x100, 0x3333);
    };
    Status st = l.apply("{\"set\":\"x\",\"writes\":[{\"class\":\"BP_WheelRear_A_Left_C\",\"property\":\"MaterialData\",\"asset\":\"" + std::string(WHEEL) +
                            "\",\"class_asset\":\"" + bp + "\"}]}",
                        &out);
    expect(st.ok() && s.w.get<uintptr_t>(rear_cdo + 0x100) == s.a_wheel, "a class that is not in memory is loaded through class_asset first: " + text(st));
    l.restore(&out);
    expect(s.w.get<uintptr_t>(rear_cdo + 0x100) == 0x3333, "and its default is restored");
}

void drift_and_gone()
{
    Scene s;
    Looks l = s.make();
    std::string out;
    l.apply(set_json(), &out);
    s.w.set<uintptr_t>(s.cdo_wheel + 0x100, 0x9999);
    Status st = l.restore(&out);
    expect(st.ok() && has(out, "held another value") && s.w.get<uintptr_t>(s.cdo_wheel + 0x100) == 0x2222,
           "a value the game changed under us is reported as drift and still put back to stock: " + out);
    l.apply(set_json(), &out);
    s.w.set<uint32_t>(s.cdo_ui + ue::OBJ_NAME, s.w.name("Reused"));
    uintptr_t other = s.w.cls("Other");
    s.w.set<uintptr_t>(s.cdo_ui + ue::OBJ_CLASS, other);
    st = l.restore(&out);
    expect(has(out, "is gone") && s.w.get<uintptr_t>(s.cdo_wheel + 0x100) == 0x2222, "an object the game freed is skipped and reported, the rest restored: " + out);
}

void capability_gate()
{
    CapabilityTable t;
    TableInputs in;
    in.build = "Steam 1.11.0";
    Arm arm;
    arm.capabilities = {"game", "career.looks"};
    const std::string addon = "swofty.f1m-seasons-2021";
    arm.addons.push_back({addon, arm.capabilities});
    in.arm = arm;
    in.row_missing = [](const std::string &row) {
        for (const auto &r : SWOFTY_F1M_SITE_ROWS)
            if (row == r.id)
                return r.pattern ? std::string() : std::string("not found yet");
        return std::string("unknown");
    };
    t.compute(in);
    expect(t.status("career.looks").ok() && t.check_call("career.looks", "set", arm, &addon, nullptr).ok(),
           "career.looks is ok on the shipped rows for an addon that lists it, with no session grant: " + text(t.status("career.looks")));
    in.row_missing = [](const std::string &row) { return row == "ue.process_event" ? std::string("x") : std::string(); };
    t.compute(in);
    expect(t.status("career.looks").reason == "ue.process_event", "a build where its row does not resolve: unavailable: ue.process_event");
    in.build.clear();
    t.compute(in);
    expect(t.status("career.looks").reason == "build", "an unknown build: unavailable: build");
    in.build = "Steam 1.11.0";
    arm.capabilities = {"game"};
    arm.addons[0].second = {"game"};
    in.arm = arm;
    in.row_missing = [](const std::string &) { return std::string(); };
    t.compute(in);
    expect(!t.status("career.looks").ok() && has(t.status("career.looks").reason, "not armed"), "not armed unless an addon lists it");
    const CapabilityDef *d = capability_def("career.looks");
    expect(d && d->session == "-" && std::find(d->rows.begin(), d->rows.end(), "ue.process_event") != d->rows.end() &&
               std::find(d->rows.begin(), d->rows.end(), "race.manager_tick") == d->rows.end() &&
               std::find(d->rows.begin(), d->rows.end(), "career.looks.proven") == d->rows.end(),
           "it needs ue.process_event and no hook row and no proof row");
}

} // namespace

int main()
{
    writes_and_restore();
    probe_reads_only();
    exact_class();
    second_set_restores_first();
    refusals();
    busy_with_a_live_car();
    failures_leave_stock();
    class_loaded_on_demand();
    drift_and_gone();
    capability_gate();
    return check::done("f1m looks");
}
