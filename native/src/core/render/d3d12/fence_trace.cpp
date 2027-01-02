#include "core/render/d3d12/fence_trace.hpp"

#include "core/diagnostics/crash/dred_logic.hpp"
#include "core/diagnostics/crash/symbolizer.hpp"
#include "core/render/d3d12_hooks.hpp"
#include "core/render/fence_trace_logic.hpp"

#include <atomic>
#include <cstdio>
#include <mutex>
#include <new>

namespace render::d3d12::fences {

namespace {

namespace ft = render::fence_trace;

constexpr GUID DESTRUCTION_NOTE{0x8f0d6a51, 0x3c2e, 0x4b7a, {0x9d, 0x14, 0x6e, 0x2b, 0x51, 0xc7, 0xa0, 0x3f}};

constinit std::atomic<bool> recording{false};
constinit std::mutex lock;
constinit ft::Table table;

// Held by a fence as private data, so its last release forgets the fence without the trace holding a reference to it.
class Note final : public IUnknown {
public:
    explicit Note(uintptr_t fence) : fence_(fence) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **out) override
    {
        if (!out)
            return E_POINTER;
        if (!IsEqualGUID(riid, __uuidof(IUnknown))) {
            *out = nullptr;
            return E_NOINTERFACE;
        }
        *out = this;
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override
    {
        ULONG left = --refs_;
        if (!left) {
            {
                std::lock_guard<std::mutex> g(lock);
                table.forget(fence_);
            }
            delete this;
        }
        return left;
    }

private:
    uintptr_t fence_;
    std::atomic<ULONG> refs_{1};
};

// sl.interposer.dll hands the game proxies of the device and its queues, so a call through one returns into it and the
// code that asked is further out.
constinit std::atomic<uintptr_t> proxy_base{0}, proxy_end{0};

void find_proxy()
{
    if (proxy_base.load(std::memory_order_relaxed))
        return;
    auto base = reinterpret_cast<uintptr_t>(GetModuleHandleW(L"sl.interposer.dll"));
    if (!base)
        return;
    auto *dos = reinterpret_cast<const IMAGE_DOS_HEADER *>(base);
    auto *nt = reinterpret_cast<const IMAGE_NT_HEADERS *>(base + dos->e_lfanew);
    proxy_end.store(base + nt->OptionalHeader.SizeOfImage, std::memory_order_relaxed);
    proxy_base.store(base, std::memory_order_relaxed);
}

ft::Callers stack_of(const void *ret)
{
    void *stack[16];
    int n = RtlCaptureStackBackTrace(0, 16, stack, nullptr);
    return ft::callers_from(reinterpret_cast<uintptr_t>(ret), stack, n);
}

bool through_proxy(const void *ret)
{
    auto at = reinterpret_cast<uintptr_t>(ret);
    return at >= proxy_base.load(std::memory_order_relaxed) && at < proxy_end.load(std::memory_order_relaxed);
}

// A fence's last release forgets it. A fence that already has its note keeps it: replacing it would release the old
// one, which forgets the fence.
void watch(ID3D12Fence *fence)
{
    UINT size = 0;
    if (SUCCEEDED(fence->GetPrivateData(DESTRUCTION_NOTE, &size, nullptr)) && size)
        return;
    uintptr_t at = reinterpret_cast<uintptr_t>(fence);
    if (Note *note = new (std::nothrow) Note(at)) {
        fence->SetPrivateDataInterface(DESTRUCTION_NOTE, note);
        note->Release();
    } else {
        std::lock_guard<std::mutex> g(lock);
        table.forget(at);
    }
}

void code_place(uintptr_t a, char *out, size_t cap)
{
    if (const crash::Mod *m = crash::modules.at(a))
        std::snprintf(out, cap, "%s+0x%llx", m->name, static_cast<unsigned long long>(a - m->base));
    else
        std::snprintf(out, cap, "0x%llx (no module)", static_cast<unsigned long long>(a));
}

template <class Record> void record(ID3D12Fence *fence, Record into)
{
    if (!recording.load(std::memory_order_relaxed) || !fence)
        return;
    uintptr_t at = reinterpret_cast<uintptr_t>(fence);
    ft::Table::Fence seen;
    {
        std::lock_guard<std::mutex> g(lock);
        uint64_t now = GetTickCount64();
        seen = table.fence(at, now);
        into(seen.slot, now);
    }
    // Outside the lock: a refused note is released at once, which takes it.
    if (seen.fresh)
        watch(fence);
}

// Records one Signal or Wait, on every frame's hot path: the stack is walked only for a call through the proxy, once
// for each queue and fence (Table::needs_stack), and outside the lock. Another thread may release the fence during the
// walk, so after it the fence is not touched: the call goes into its slot only if the slot still holds it.
template <class Into> void record_call(ID3D12Fence *fence, uintptr_t queue, bool wait, const void *ret, Into into)
{
    ft::Callers by{{reinterpret_cast<uintptr_t>(ret)}};
    const bool proxied = through_proxy(ret);
    int walk = -1;
    uint32_t serial = 0;
    record(fence, [&](int slot, uint64_t now) {
        if (proxied && table.needs_stack(slot, queue, wait, by)) {
            walk = slot;
            serial = table.serial(slot);
        } else
            into(slot, now, by);
    });
    if (walk < 0)
        return;
    by = stack_of(ret);
    std::lock_guard<std::mutex> g(lock);
    if (table.stacked(walk, serial, queue, wait, by))
        into(walk, GetTickCount64(), by);
}

void queue_call(ID3D12CommandQueue *queue, ID3D12Fence *fence, UINT64 value, const void *ret, bool wait)
{
    if (!recording.load(std::memory_order_relaxed) || !queue)
        return;
    int type = int(queue->GetDesc().Type);
    uintptr_t at = reinterpret_cast<uintptr_t>(queue);
    record_call(fence, at, wait, ret, [&](int slot, uint64_t now, const ft::Callers &by) {
        if (wait)
            table.queue_waits(slot, at, type, value, now, by);
        else
            table.signal(slot, at, type, value, now, by);
    });
}

}

void start()
{
    find_proxy();
    recording.store(true);
}

void created(ID3D12Fence *fence, UINT64 initial, const void *ret)
{
    if (!recording.load(std::memory_order_relaxed) || !fence)
        return;
    find_proxy();
    ft::Callers by = stack_of(ret);
    {
        std::lock_guard<std::mutex> g(lock);
        table.created(reinterpret_cast<uintptr_t>(fence), initial, GetCurrentThreadId(), by, GetTickCount64());
    }
    watch(fence);
}

void event_set(ID3D12Fence *fence, UINT64 value, HANDLE event)
{
    if (!event)
        return;
    record(fence, [&](int slot, uint64_t now) {
        table.event(slot, reinterpret_cast<uintptr_t>(event), value, GetCurrentThreadId(), now);
    });
}

void queue_signalled(ID3D12CommandQueue *queue, ID3D12Fence *fence, UINT64 value, const void *ret)
{
    queue_call(queue, fence, value, ret, false);
}

void queue_waiting(ID3D12CommandQueue *queue, ID3D12Fence *fence, UINT64 value, const void *ret)
{
    queue_call(queue, fence, value, ret, true);
}

void cpu_signalled(ID3D12Fence *fence, UINT64 value, const void *ret)
{
    if (!recording.load(std::memory_order_relaxed))
        return;
    record_call(fence, 0, false, ret,
                [&](int slot, uint64_t now, const ft::Callers &by) { table.signal(slot, 0, ft::Table::kCpu, value, now, by); });
}

size_t fence_report(char *out, size_t cap)
{
    if (!recording.load() || !cap)
        return 0;
    std::unique_lock<std::mutex> g(lock, std::try_to_lock);
    if (!g) {
        int n = std::snprintf(out, cap, "\n== GPU fences\n  not read: a thread holds the trace's lock\n");
        return n < 0 ? 0 : size_t(n) < cap ? size_t(n) : cap - 1;
    }
    size_t n = table.report(
        out, cap, reinterpret_cast<uintptr_t>(window_wait_object()), GetTickCount64(),
        [](uintptr_t fence) { return reinterpret_cast<ID3D12Fence *>(fence)->GetCompletedValue(); }, code_place);
    ID3D12Device *dev = nullptr;
    auto *fence = reinterpret_cast<ID3D12Fence *>(table.first_fence());
    if (fence && SUCCEEDED(fence->GetDevice(IID_PPV_ARGS(&dev))) && dev) {
        uint32_t reason = uint32_t(dev->GetDeviceRemovedReason());
        int wrote = std::snprintf(out + n, cap - n, "  device removed reason: 0x%08x %s\n", reason,
                                  reason ? runtime::dred::removal_name(reason) : "S_OK");
        if (wrote > 0)
            n = size_t(wrote) < cap - n ? n + size_t(wrote) : cap - 1;
        dev->Release();
    }
    return n;
}

}
