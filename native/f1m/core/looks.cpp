#include "looks.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <set>

#include <swofty/json.hpp>

namespace f1m {

namespace {

bool path_ok(const std::string &s, const char *root = looks::ASSET_ROOT)
{
    if (s.rfind(root, 0) != 0 || s.size() > 256 || s.find("..") != std::string::npos)
        return false;
    return std::all_of(s.begin(), s.end(), [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '/' || c == '.' || c == '-'; });
}

bool split_path(const std::string &s, std::string *package, std::string *asset)
{
    auto dot = s.find('.');
    if (dot == std::string::npos || dot == 0 || dot + 1 >= s.size() || s.find('.', dot + 1) != std::string::npos)
        return false;
    *package = s.substr(0, dot);
    *asset = s.substr(dot + 1);
    return true;
}

bool name_ok(const std::string &s)
{
    return !s.empty() && s.size() <= 128 &&
           std::all_of(s.begin(), s.end(), [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; });
}

} // namespace

bool Looks::call(uintptr_t object, uintptr_t function, std::vector<uint8_t> &params)
{
    uintptr_t ret = 0;
    return p_.call(process_event_, object, function, reinterpret_cast<uintptr_t>(params.data()), &ret);
}

bool Looks::fname(const std::string &text, uint64_t *out)
{
    auto in = r_.find_property(conv_, "InString");
    auto rv = r_.find_property(conv_, "ReturnValue");
    uint32_t total = 0;
    if (!in || !rv || in->size != 16 || rv->size != 8 || !p_.get(conv_ + ue::STRUCT_PROPS_SIZE, &total) || total < 24 || total > 256)
        return false;
    std::u16string wide(text.begin(), text.end());
    wide.push_back(u'\0');
    std::vector<uint8_t> params(total, 0);
    uint64_t data = reinterpret_cast<uintptr_t>(wide.data());
    int32_t num = static_cast<int32_t>(wide.size());
    std::memcpy(params.data() + in->offset, &data, 8);
    std::memcpy(params.data() + in->offset + 8, &num, 4);
    std::memcpy(params.data() + in->offset + 12, &num, 4);
    if (!call(conv_cdo_, conv_, params))
        return false;
    std::memcpy(out, params.data() + rv->offset, 8);
    return *out != 0;
}

uintptr_t Looks::load(const std::string &path, std::string *why, bool ours)
{
    std::string package, asset;
    if (!path_ok(path, ours ? looks::ASSET_ROOT : "/Game/") || !split_path(path, &package, &asset) || !name_ok(asset)) {
        *why = "the asset path " + path + " is not a path under " + looks::ASSET_ROOT;
        return 0;
    }
    auto arg = r_.find_property(load_, "Asset");
    auto rv = r_.find_property(load_, "ReturnValue");
    uint32_t total = 0;
    if (!arg || !rv || arg->size != looks::SOFT_PTR_SIZE || rv->size != 8 || !p_.get(load_ + ue::STRUCT_PROPS_SIZE, &total) ||
        total < 48 || total > 256) {
        *why = "LoadAsset_Blocking does not have the layout the core knows";
        return 0;
    }
    uint64_t pkg = 0, name = 0;
    if (!fname(package, &pkg) || !fname(asset, &name)) {
        *why = "Conv_StringToName did not answer for " + path;
        return 0;
    }
    std::vector<uint8_t> params(total, 0);
    std::memcpy(params.data() + arg->offset + looks::SOFT_PTR_PATH, &pkg, 8);
    std::memcpy(params.data() + arg->offset + looks::SOFT_PTR_PATH + 8, &name, 8);
    if (!call(load_cdo_, load_, params)) {
        *why = "LoadAsset_Blocking faulted for " + path;
        return 0;
    }
    uintptr_t obj = 0;
    std::memcpy(&obj, params.data() + rv->offset, 8);
    if (!obj || r_.object_name(obj) != asset) {
        *why = "the game did not load " + path;
        return 0;
    }
    return obj;
}

Status Looks::apply(std::string_view json, std::string *result)
{
    swofty::json::Error err;
    const swofty::json::Value in = swofty::json::parse(json, &err);
    const auto *list = in["writes"].if_array();
    if (!in.is_object() || !list || list->empty() || list->size() > looks::MAX_WRITES || !in["set"].is_string())
        return Status::refused("a look set is {\"set\": \"<id>\", \"writes\": [{\"class\", \"property\", \"asset\"}, ...]} with 1 to " +
                               std::to_string(looks::MAX_WRITES) + " writes");
    std::vector<Write> writes;
    for (const auto &w : *list) {
        Write x{std::string(w["class"].as_string()), std::string(w["property"].as_string()), std::string(w["asset"].as_string()),
                std::string(w["class_asset"].as_string()), w["exact"].as_bool()};
        std::string package, asset;
        if (!name_ok(x.cls) || !name_ok(x.property) || !path_ok(x.asset) || !split_path(x.asset, &package, &asset) ||
            (!x.class_asset.empty() && !path_ok(x.class_asset, "/Game/")))
            return Status::refused("a write is {\"class\": \"<name>\", \"property\": \"<name>\", \"asset\": \"" +
                                   std::string(looks::ASSET_ROOT) + "<year>/...\"}: " + x.cls + "." + x.property);
        writes.push_back(std::move(x));
    }

    conv_ = r_.find_function("KismetStringLibrary", "Conv_StringToName");
    conv_cdo_ = r_.find_object("KismetStringLibrary", "Default__KismetStringLibrary");
    load_ = r_.find_function("KismetSystemLibrary", "LoadAsset_Blocking");
    load_cdo_ = r_.find_object("KismetSystemLibrary", "Default__KismetSystemLibrary");
    if (!conv_ || !conv_cdo_ || !load_ || !load_cdo_)
        return Status::unavailable("the game's string and loader functions are not in the object array");

    if (applied_) {
        std::string drift;
        put_back(&drift);
    }

    std::vector<uintptr_t> loaded(writes.size(), 0);
    std::string why;
    for (size_t i = 0; i < writes.size(); i++) {
        if (r_.find_classes(writes[i].cls).empty() && !writes[i].class_asset.empty()) {
            if (!load(writes[i].class_asset, &why, false))
                return Status::failed(why);
        }
        if (!(loaded[i] = load(writes[i].asset, &why)))
            return Status::failed(why);
    }

    struct Plan {
        std::vector<uintptr_t> classes;
        std::optional<Property> prop;
    };
    std::vector<Plan> plans(writes.size());
    for (size_t i = 0; i < writes.size(); i++) {
        plans[i].classes = r_.find_classes(writes[i].cls);
        if (plans[i].classes.empty())
            return Status::failed("class " + writes[i].cls + " is not in memory (give its class_asset)");
        plans[i].prop = r_.find_property(plans[i].classes[0], writes[i].property);
        if (!plans[i].prop)
            return Status::failed(writes[i].cls + " has no property " + writes[i].property);
        const Property &pr = *plans[i].prop;
        bool soft_ptr = pr.type == "SoftObjectProperty" && pr.size == looks::SOFT_PTR_SIZE;
        bool soft_path = pr.type == "StructProperty" && pr.size == looks::PATH_SIZE;
        bool hard = pr.type == "ObjectProperty" && pr.size == 8;
        if (!soft_ptr && !soft_path && !hard)
            return Status::failed(writes[i].cls + "." + writes[i].property + " is a " + pr.type + " of " + std::to_string(pr.size) +
                                  " bytes, not a soft path or an object pointer");
    }

    std::map<uintptr_t, uint64_t> mask;
    auto classmask = [&](uintptr_t cls) {
        auto it = mask.find(cls);
        if (it != mask.end())
            return it->second;
        uint64_t m = 0;
        for (size_t i = 0; i < writes.size(); i++)
            if (writes[i].exact ? r_.object_name(cls) == writes[i].cls : r_.derives_from(cls, writes[i].cls))
                m |= uint64_t(1) << i;
        return mask[cls] = m;
    };
    std::vector<Target> targets;
    std::set<std::string> alive;
    int32_t n = r_.count();
    for (int32_t i = 0; i < n; i++) {
        uintptr_t obj = r_.object(i);
        uintptr_t cls = r_.class_of(obj);
        if (!obj || !cls)
            continue;
        uint64_t m = classmask(cls);
        if (!m)
            continue;
        uint32_t flags = r_.object_flags(obj);
        if (!(flags & (ue::RF_CLASS_DEFAULT | ue::RF_ARCHETYPE))) {
            if (!(r_.item_flags(i) & (ue::ITEM_GARBAGE | ue::ITEM_UNREACHABLE)))
                alive.insert(r_.object_name(obj) + " (" + r_.class_name(obj) + ")");
            continue;
        }
        for (size_t w = 0; w < writes.size(); w++) {
            if (!(m & (uint64_t(1) << w)))
                continue;
            auto prop = r_.find_property(cls, writes[w].property);
            if (!prop || prop->offset != plans[w].prop->offset || prop->size != plans[w].prop->size)
                return Status::failed(r_.object_name(obj) + " lays " + writes[w].property + " out differently from " + writes[w].cls);
            Target t;
            t.object = obj;
            t.cls = r_.class_name(obj);
            t.write = w;
            t.size = prop->type == "ObjectProperty" ? 8 : looks::NAMES_SIZE;
            t.address = obj + prop->offset + (prop->type == "SoftObjectProperty" ? looks::SOFT_PTR_PATH : 0);
            targets.push_back(t);
        }
    }
    if (!alive.empty()) {
        std::string list;
        int shown = 0;
        for (const auto &a : alive)
            if (shown++ < 4)
                list += (list.empty() ? "" : ", ") + a;
        return Status::busy("a car or its parts is alive (" + std::to_string(alive.size()) + "): " + list);
    }
    for (size_t w = 0; w < writes.size(); w++)
        if (std::none_of(targets.begin(), targets.end(), [&](const Target &t) { return t.write == w; }))
            return Status::failed(writes[w].cls + " has no class default object in memory");

    for (auto &t : targets) {
        if (!p_.read(t.address, t.stock, t.size))
            return Status::failed(t.cls + " does not read");
        const Write &w = writes[t.write];
        if (t.size == 8) {
            std::memcpy(t.look, &loaded[t.write], 8);
        } else {
            std::string package, asset;
            split_path(w.asset, &package, &asset);
            uint64_t pkg = 0, name = 0;
            if (!fname(package, &pkg) || !fname(asset, &name))
                return Status::failed("Conv_StringToName did not answer for " + w.asset);
            std::memcpy(t.look, &pkg, 8);
            std::memcpy(t.look + 8, &name, 8);
        }
    }

    size_t done = 0;
    bool bad = false;
    for (auto &t : targets) {
        uint8_t back[looks::PATH_SIZE] = {};
        if (!p_.write(t.address, t.look, t.size) || !p_.read(t.address, back, t.size) || std::memcmp(back, t.look, t.size) != 0) {
            bad = true;
            break;
        }
        done++;
    }
    if (bad) {
        for (size_t i = 0; i < done; i++)
            p_.write(targets[i].address, targets[i].stock, targets[i].size);
        return Status::failed("a write did not read back; the " + std::to_string(done) + " before it are put back");
    }
    applied_ = true;
    set_ = std::string(in["set"].as_string());
    writes_ = std::move(writes);
    targets_ = std::move(targets);
    swofty::json::Object o;
    o["set"] = set_;
    o["writes"] = static_cast<int64_t>(writes_.size());
    o["targets"] = static_cast<int64_t>(targets_.size());
    *result = swofty::json::dump(swofty::json::Value(std::move(o)));
    return Status::good();
}

void Looks::put_back(std::string *drift)
{
    for (auto &t : targets_) {
        uint8_t now[looks::PATH_SIZE] = {};
        bool read = p_.read(t.address, now, t.size) && r_.class_name(t.object) == t.cls;
        if (!read) {
            *drift += (drift->empty() ? "" : ", ") + t.cls + " is gone";
            continue;
        }
        if (std::memcmp(now, t.look, t.size) != 0 && std::memcmp(now, t.stock, t.size) != 0)
            *drift += (drift->empty() ? "" : ", ") + t.cls + " held another value";
        p_.write(t.address, t.stock, t.size);
    }
    targets_.clear();
    writes_.clear();
    applied_ = false;
    set_.clear();
}

Status Looks::restore(std::string *result)
{
    bool was = applied_;
    std::string drift;
    std::vector<Target> targets = targets_;
    put_back(&drift);
    bool stock = true;
    for (const auto &t : targets) {
        uint8_t now[looks::PATH_SIZE] = {};
        if (r_.class_name(t.object) == t.cls && (!p_.read(t.address, now, t.size) || std::memcmp(now, t.stock, t.size) != 0))
            stock = false;
    }
    swofty::json::Object o;
    o["was_applied"] = was;
    o["stock"] = stock;
    o["drift"] = drift;
    *result = swofty::json::dump(swofty::json::Value(std::move(o)));
    return stock ? Status::good() : Status::failed("a stock value did not read back after the restore");
}

Status Looks::probe(std::string_view json, std::string *result) const
{
    swofty::json::Error err;
    const swofty::json::Value in = swofty::json::parse(json, &err);
    const auto *list = in["writes"].if_array();
    if (!in.is_object() || !list || list->empty() || list->size() > looks::MAX_WRITES)
        return Status::refused("probe takes {\"writes\": [{\"class\", \"property\", \"exact\"?}, ...]}");
    swofty::json::Array out;
    for (const auto &w : *list) {
        std::string cls(w["class"].as_string()), property(w["property"].as_string());
        bool exact = w["exact"].as_bool();
        if (!name_ok(cls) || !name_ok(property))
            return Status::refused("a probe entry needs plain class and property names");
        swofty::json::Object e;
        e["class"] = cls;
        e["property"] = property;
        auto classes = r_.find_classes(cls);
        e["classes"] = static_cast<int64_t>(classes.size());
        if (!classes.empty()) {
            if (auto prop = r_.find_property(classes[0], property)) {
                e["type"] = prop->type;
                e["size"] = static_cast<int64_t>(prop->size);
                e["offset"] = static_cast<int64_t>(prop->offset);
            }
        }
        swofty::json::Array objs;
        int64_t cdo = 0, archetype = 0, instances = 0;
        int32_t n = r_.count();
        for (int32_t i = 0; i < n; i++) {
            uintptr_t obj = r_.object(i);
            uintptr_t c = r_.class_of(obj);
            if (!obj || !c || !(exact ? r_.object_name(c) == cls : r_.derives_from(c, cls)))
                continue;
            uint32_t flags = r_.object_flags(obj), item = r_.item_flags(i);
            (flags & ue::RF_CLASS_DEFAULT ? cdo : flags & ue::RF_ARCHETYPE ? archetype : instances)++;
            if (objs.size() < 32) {
                swofty::json::Object o;
                o["name"] = r_.object_name(obj);
                o["class"] = r_.class_name(obj);
                o["flags"] = static_cast<int64_t>(flags);
                o["item_flags"] = static_cast<int64_t>(item);
                objs.push_back(swofty::json::Value(std::move(o)));
            }
        }
        e["cdo"] = cdo;
        e["archetype"] = archetype;
        e["instances"] = instances;
        e["objects"] = swofty::json::Value(std::move(objs));
        out.push_back(swofty::json::Value(std::move(e)));
    }
    swofty::json::Object o;
    o["probe"] = swofty::json::Value(std::move(out));
    *result = swofty::json::dump(swofty::json::Value(std::move(o)));
    return Status::good();
}

std::string Looks::status_json() const
{
    swofty::json::Object o;
    o["applied"] = applied_;
    o["set"] = set_;
    swofty::json::Array arr;
    for (size_t w = 0; w < writes_.size(); w++) {
        int64_t count = 0;
        bool stock = true;
        for (const auto &t : targets_) {
            if (t.write != w)
                continue;
            count++;
            uint8_t now[looks::PATH_SIZE] = {};
            if (!p_.read(t.address, now, t.size) || std::memcmp(now, t.stock, t.size) != 0)
                stock = false;
        }
        swofty::json::Object e;
        e["class"] = writes_[w].cls;
        e["property"] = writes_[w].property;
        e["targets"] = count;
        e["stock"] = stock;
        arr.push_back(swofty::json::Value(std::move(e)));
    }
    o["writes"] = swofty::json::Value(std::move(arr));
    return swofty::json::dump(swofty::json::Value(std::move(o)));
}

} // namespace f1m
