// dt_internal.dll: in-game ImGui trainer for Dirt Town (Direct3D 12 via SDL3 GPU).
//
// Hooks (vtable entries, shared by every object of the class):
//   IDXGISwapChain::Present (8), ::ResizeBuffers (13), IDXGISwapChain1::Present1 (22)
//   ID3D12CommandQueue::ExecuteCommandLists (10)  -> remembers the game's direct queue
// Window: subclassed WndProc for input; IAT hooks on ClipCursor / SetCursorPos so the game's
// mouse capture lets go while the menu is open, and on GetRawInputData / GetRawInputBuffer so the
// camera stays still: SDL3 reads the mouse on a raw-input thread of its own, never through the game
// window's WM_INPUT, so the window hook alone cannot hold the mouse back.
// Insert toggles the menu. It stays loaded for as long as the game runs (inject.py can still ask it to unload).
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <atomic>
#include <cstdio>
#include <cstdarg>
#include <vector>
#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx12.h"
#include "menu.h"
#include "ui.h"
#include "keys.h"
#include "input.h"
#include "lang.h"
#include "hooks.h"
#include "game.h"
#include "log.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

// ------------------------------------------------------------------------------------------------
using PresentFn  = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain3*, UINT, UINT);
using Present1Fn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain3*, UINT, UINT, const DXGI_PRESENT_PARAMETERS*);
using ResizeFn   = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain3*, UINT, UINT, UINT, DXGI_FORMAT, UINT);
using ExecFn     = void(STDMETHODCALLTYPE*)(ID3D12CommandQueue*, UINT, ID3D12CommandList* const*);
using ClipFn     = BOOL(WINAPI*)(const RECT*);
using SetPosFn   = BOOL(WINAPI*)(int, int);
using RawDataFn  = UINT(WINAPI*)(HRAWINPUT, UINT, LPVOID, PUINT, UINT);
using RawBufFn   = UINT(WINAPI*)(PRAWINPUT, PUINT, UINT);

static HMODULE g_self;
static void** g_scVt; static void** g_qVt;
static PresentFn oPresent; static Present1Fn oPresent1; static ResizeFn oResize; static ExecFn oExec;
static std::atomic<bool> g_execArmed{ false };  // the shared queue table is patched until the game's direct queue is seen
// The hooks sit on the game's own swap chain object, not on DXGI's shared table of functions: the object
// gets a private copy of that table with three entries changed. Steam's overlay looks at the shared table
// whenever a swap chain is made and hooks whatever it finds there; if it finds ours, the two call each
// other without end (the crash at the main menu: the game made its swap chain while the table was patched).
// So the shared table is left alone: the swap chain is found in the game's memory, by the table it points at
// and the window it draws to (FindSwapChain).
static IDXGISwapChain3* g_sc;                 // the game's swap chain, once seen
static void** g_scOrigVt;                     // its own table, to put back
static void* g_privVt[64];                    // the copy it uses while we are loaded
// read off a swap chain of our own: where it keeps its queue and its window (0: not found), which heap it is in,
// and how far into its block of that heap it starts
static size_t g_scQueueAt = 0, g_scWndAt = 0, g_scBlock = 0;
static HANDLE g_scHeap = nullptr;
static std::atomic<ULONGLONG> g_lastPresent{ 0 };
static int g_initTries = 0;
static ClipFn oClipCursor; static SetPosFn oSetCursorPos;
static ClipFn* g_iatClip; static SetPosFn* g_iatSetPos;
static RawDataFn oGetRawInputData; static RawBufFn oGetRawInputBuffer;
static RawDataFn* g_iatRawData; static RawBufFn* g_iatRawBuf;
static HWND g_hwnd; static WNDPROC oWndProc;
static ID3D12CommandQueue* g_queue;
static std::atomic<bool> g_unload{ false };
static bool g_unloaded = false;

// How many threads are inside one of our hooks right now. The DLL is only freed once this is zero,
// so a Present that blocks for a while never returns into code that is gone.
static std::atomic<int> g_inHook{ 0 };
struct InHook { InHook() { ++g_inHook; } ~InHook() { --g_inHook; } };

void* PatchPtr(void** slot, void* fn) {
    DWORD old; VirtualProtect(slot, sizeof(void*), PAGE_EXECUTE_READWRITE, &old);
    void* prev = *slot; *slot = fn;
    VirtualProtect(slot, sizeof(void*), old, &old);
    return prev;
}

// IAT slot of dll!name in the game exe (SDL is linked into it)
void** FindIat(const char* dll, const char* name) {
    auto base = reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return nullptr;
    for (auto imp = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress); imp->Name; ++imp) {
        if (_stricmp(reinterpret_cast<char*>(base + imp->Name), dll)) continue;
        auto names = reinterpret_cast<IMAGE_THUNK_DATA*>(base + (imp->OriginalFirstThunk ? imp->OriginalFirstThunk : imp->FirstThunk));
        auto funcs = reinterpret_cast<IMAGE_THUNK_DATA*>(base + imp->FirstThunk);
        for (; names->u1.AddressOfData; ++names, ++funcs) {
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) continue;
            auto ibn = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + names->u1.AddressOfData);
            if (!strcmp(reinterpret_cast<char*>(ibn->Name), name)) return reinterpret_cast<void**>(&funcs->u1.Function);
        }
    }
    return nullptr;
}

// ------------------------------------------------------------------------------------------------
// renderer state
static struct {
    bool ready = false;
    ID3D12Device* dev = nullptr;
    ID3D12DescriptorHeap* rtvHeap = nullptr;
    ID3D12DescriptorHeap* srvHeap = nullptr;
    UINT srvInc = 0;
    DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;        // what the ImGui pipeline was built for
    bool ctx = false, win32 = false, dx12 = false;   // how far ImGui got, for a clean teardown
    UINT slots = 0;                                  // frames in flight (fixed at init)
    ID3D12CommandAllocator* alloc[8] = {};
    UINT64 slotFence[8] = {};
    ID3D12GraphicsCommandList* list = nullptr;
    ID3D12Fence* fence = nullptr;
    HANDLE ev = nullptr;
    UINT64 fenceVal = 0, count = 0;
    std::vector<int> freeSrv;
} R;

static const UINT kSrvCap = 64;

static void SrvAlloc(ImGui_ImplDX12_InitInfo*, D3D12_CPU_DESCRIPTOR_HANDLE* cpu, D3D12_GPU_DESCRIPTOR_HANDLE* gpu) {
    int i = R.freeSrv.back(); R.freeSrv.pop_back();
    cpu->ptr = R.srvHeap->GetCPUDescriptorHandleForHeapStart().ptr + SIZE_T(i) * R.srvInc;
    gpu->ptr = R.srvHeap->GetGPUDescriptorHandleForHeapStart().ptr + UINT64(i) * R.srvInc;
}
static void SrvFree(ImGui_ImplDX12_InitInfo*, D3D12_CPU_DESCRIPTOR_HANDLE cpu, D3D12_GPU_DESCRIPTOR_HANDLE) {
    R.freeSrv.push_back(int((cpu.ptr - R.srvHeap->GetCPUDescriptorHandleForHeapStart().ptr) / R.srvInc));
}

static void WaitGpu() {
    if (!R.fence || !g_queue) return;
    g_queue->Signal(R.fence, ++R.fenceVal);
    if (R.fence->GetCompletedValue() < R.fenceVal) { R.fence->SetEventOnCompletion(R.fenceVal, R.ev); WaitForSingleObject(R.ev, 2000); }
}

static LRESULT CALLBACK HkWndProc(HWND, UINT, WPARAM, LPARAM);

// everything InitRender made, however far it got
static void DestroyRender() {
    WaitGpu();
    if (R.dx12) ImGui_ImplDX12_Shutdown();
    if (R.win32) ImGui_ImplWin32_Shutdown();
    if (R.ctx) ImGui::DestroyContext();
    R.dx12 = R.win32 = R.ctx = false;
    for (auto*& a : R.alloc) if (a) { a->Release(); a = nullptr; }
    if (R.list) { R.list->Release(); R.list = nullptr; }
    if (R.fence) { R.fence->Release(); R.fence = nullptr; }
    if (R.rtvHeap) { R.rtvHeap->Release(); R.rtvHeap = nullptr; }
    if (R.srvHeap) { R.srvHeap->Release(); R.srvHeap = nullptr; }
    if (R.dev) { R.dev->Release(); R.dev = nullptr; }
    if (R.ev) { CloseHandle(R.ev); R.ev = nullptr; }
    R.freeSrv.clear();
    for (auto& f : R.slotFence) f = 0;
    R.fenceVal = 0; R.count = 0;
    R.ready = false;
}

static bool InitRenderImpl(IDXGISwapChain3* sc);
static bool InitRender(IDXGISwapChain3* sc) {
    if (InitRenderImpl(sc)) return true;
    DestroyRender();                                  // a failed try leaves nothing behind for the next one
    return false;
}

static bool InitRenderImpl(IDXGISwapChain3* sc) {
    if (FAILED(sc->GetDevice(IID_PPV_ARGS(&R.dev)))) { Log("GetDevice failed"); return false; }
    DXGI_SWAP_CHAIN_DESC d; sc->GetDesc(&d);
    g_hwnd = d.OutputWindow;
    input::SetWindow(g_hwnd);
    R.format = d.BufferDesc.Format;
    R.slots = d.BufferCount < 2 ? 2 : (d.BufferCount > 8 ? 8 : d.BufferCount);

    D3D12_DESCRIPTOR_HEAP_DESC hd{};
    hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV; hd.NumDescriptors = 1;
    if (FAILED(R.dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&R.rtvHeap)))) { Log("renderer: step 1 failed, device %08lX", R.dev->GetDeviceRemovedReason()); return false; }
    hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV; hd.NumDescriptors = kSrvCap; hd.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if (FAILED(R.dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&R.srvHeap)))) { Log("renderer: step 2 failed, device %08lX", R.dev->GetDeviceRemovedReason()); return false; }
    R.srvInc = R.dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    for (int i = kSrvCap - 1; i >= 0; --i) R.freeSrv.push_back(i);

    for (UINT i = 0; i < R.slots; ++i)
        if (FAILED(R.dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&R.alloc[i])))) { Log("renderer: step 3 failed, device %08lX", R.dev->GetDeviceRemovedReason()); return false; }
    if (FAILED(R.dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, R.alloc[0], nullptr, IID_PPV_ARGS(&R.list)))) { Log("renderer: step 3 failed, device %08lX", R.dev->GetDeviceRemovedReason()); return false; }
    R.list->Close();
    if (FAILED(R.dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&R.fence)))) { Log("renderer: step 4 failed, device %08lX", R.dev->GetDeviceRemovedReason()); return false; }
    R.ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!R.ev) return false;

    ImGui::CreateContext(); R.ctx = true;
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.MouseDrawCursor = menu::Visible();
    menu::Style();
    if (!ImGui_ImplWin32_Init(g_hwnd)) { Log("ImGui Win32 init failed"); return false; }
    R.win32 = true;
    ImGui_ImplDX12_InitInfo ii;
    ii.Device = R.dev; ii.CommandQueue = g_queue; ii.NumFramesInFlight = int(R.slots);
    ii.RTVFormat = d.BufferDesc.Format; ii.DSVFormat = DXGI_FORMAT_UNKNOWN;
    ii.SrvDescriptorHeap = R.srvHeap; ii.SrvDescriptorAllocFn = SrvAlloc; ii.SrvDescriptorFreeFn = SrvFree;
    if (!ImGui_ImplDX12_Init(&ii)) { Log("ImGui DX12 init failed"); return false; }
    R.dx12 = true;

    oWndProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(g_hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(HkWndProc)));
    R.ready = true;
    lang::Tick();                                      // the note below in the game's language
    ui::ToastLong("Trainer ready: %s opens the menu", keys::Name(keys::Menu));
    Log("renderer ready: %u buffers, format %d, hwnd %p, queue %p", d.BufferCount, int(d.BufferDesc.Format), g_hwnd, g_queue);
    return true;
}

static HRESULT STDMETHODCALLTYPE HkPresent(IDXGISwapChain3* sc, UINT sync, UINT flags);
static HRESULT STDMETHODCALLTYPE HkPresent1(IDXGISwapChain3* sc, UINT sync, UINT flags, const DXGI_PRESENT_PARAMETERS* p);
static HRESULT STDMETHODCALLTYPE HkResize(IDXGISwapChain3* sc, UINT n, UINT w, UINT h, DXGI_FORMAT f, UINT fl);
// the swap chain gets its own table back, if it still exists and still has ours
static void RestoreSwapChain() {
    __try { if (g_sc && *reinterpret_cast<void***>(g_sc) == g_privVt) *reinterpret_cast<void***>(g_sc) = g_scOrigVt; }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
}
static void STDMETHODCALLTYPE HkExec(ID3D12CommandQueue* q, UINT n, ID3D12CommandList* const* l);
static void ArmExec() { if (!g_execArmed.exchange(true)) PatchPtr(&g_qVt[10], reinterpret_cast<void*>(HkExec)); }
static void DisarmExec() { if (g_execArmed.exchange(false)) PatchPtr(&g_qVt[10], reinterpret_cast<void*>(oExec)); }
// the queue a swap chain draws with, from the place our own swap chain kept its queue; null when it is not there
static ID3D12CommandQueue* QueueOf(IDXGISwapChain3* sc) {
    if (!g_scQueueAt) return nullptr;
    __try {
        auto* q = *reinterpret_cast<ID3D12CommandQueue**>(reinterpret_cast<uintptr_t>(sc) + g_scQueueAt);
        if (!q || *reinterpret_cast<void***>(q) != g_qVt || q->GetDesc().Type != D3D12_COMMAND_LIST_TYPE_DIRECT) return nullptr;
        q->AddRef();
        return q;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
}

static void DestroyRender();
// put the hooks on this swap chain. Under g_frameLock: a frame of the last one may be under way
static void Adopt(IDXGISwapChain3* sc) {
    if (sc == g_sc && *reinterpret_cast<void***>(sc) == g_privVt) return;
    if (g_sc && R.ready) {                              // the game made a new swap chain: start over on it
        if (oWndProc && g_hwnd) SetWindowLongPtrW(g_hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(oWndProc));
        oWndProc = nullptr;
        DestroyRender();
        g_initTries = 0;
    }
    void** vt = *reinterpret_cast<void***>(sc);
    if (!game::CopyIn(reinterpret_cast<uintptr_t>(vt), g_privVt, sizeof g_privVt)) { Log("the swap chain's table could not be read"); return; }
    g_privVt[8] = reinterpret_cast<void*>(HkPresent); g_privVt[13] = reinterpret_cast<void*>(HkResize); g_privVt[22] = reinterpret_cast<void*>(HkPresent1);
    g_scOrigVt = vt; g_sc = sc;
    if (g_queue) { g_queue->Release(); g_queue = nullptr; }
    HRESULT hr = sc->GetDevice(IID_PPV_ARGS(&g_queue));                        // a D3D12 swap chain's "device" is its queue
    if (FAILED(hr) || !g_queue) g_queue = QueueOf(sc);
    if (!g_queue) { Log("the swap chain does not give its queue (%08lX): watching for it", hr); ArmExec(); }
    *reinterpret_cast<void***>(sc) = g_privVt;
    Log("hooked the game's swap chain %p (queue %p)", static_cast<void*>(sc), static_cast<void*>(g_queue));
}

static void Shutdown() {
    // put everything back the way it was
    menu::Shutdown();                                 // features undo their own patches first
    DisarmExec();
    RestoreSwapChain();
    if (g_iatClip) PatchPtr(reinterpret_cast<void**>(g_iatClip), oClipCursor);
    if (g_iatSetPos) PatchPtr(reinterpret_cast<void**>(g_iatSetPos), oSetCursorPos);
    if (g_iatRawData) PatchPtr(reinterpret_cast<void**>(g_iatRawData), oGetRawInputData);
    if (g_iatRawBuf) PatchPtr(reinterpret_cast<void**>(g_iatRawBuf), oGetRawInputBuffer);
    if (oWndProc && g_hwnd) SetWindowLongPtrW(g_hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(oWndProc));
    DestroyRender();
    if (g_queue) { g_queue->Release(); g_queue = nullptr; }
    g_unloaded = true;
    Log("unloaded");
    // the hooks are out, so nothing new comes in: wait for whoever is still inside, then go
    HANDLE t = CreateThread(nullptr, 0, [](LPVOID) -> DWORD {
        while (g_inHook.load() > 0) Sleep(20);
        Sleep(300);                                   // the last few instructions after a hook's count drops
        FreeLibraryAndExitThread(g_self, 0);
    }, nullptr, 0, nullptr);
    if (t) CloseHandle(t);
}

// The features' lists of what they write into the game (menu::Tick, Draw, Shutdown) are only ever touched under
// this lock: by the thread that presents, or by the loader thread when it unloads with nothing presenting.
static SRWLOCK g_frameLock = SRWLOCK_INIT;
static void FrameImpl(IDXGISwapChain3* sc);
static void Frame(IDXGISwapChain3* sc) {
    static thread_local bool inside = false;          // Present1 -> Present chains must not draw twice
    if (inside) return;
    inside = true;
    AcquireSRWLockExclusive(&g_frameLock); FrameImpl(sc); ReleaseSRWLockExclusive(&g_frameLock);
    inside = false;
}

static void FrameImpl(IDXGISwapChain3* sc) {
    if (g_unloaded) return;
    if (g_unload) { Shutdown(); return; }
    if (!R.ready) {
        if (sc != g_sc || !g_queue || g_initTries > 5) return;
        ++g_initTries;
        if (!InitRender(sc)) { Log("renderer init failed (try %d)", g_initTries); return; }
    }

    menu::Tick();
    {
        static uintptr_t loggedFor = 0;                // once per site: where the session is, which thread draws
        if (game::Session() && game::Session() != loggedFor) {
            loggedFor = game::Session();
            Log("session: %s; present on the game thread: %s; game build %s", game::Status(),
                game::OnMainThread() ? "yes" : "NO", game::BuildName());
            // read-only self test: nothing here changes the game
            game::Vec3 c{}, w{}; float yaw = 0, pitch = 0, g = 0; double x0 = 0, z0 = 0, x1 = 0, z1 = 0;
            bool cam = game::Camera(c, yaw, pitch);
            bool wp = game::MachinePos(game::PlayerMachine(), w);
            uintptr_t wk = game::Walker(); double wv[3] = {};
            if (wk) game::CopyIn(wk + game::B().w_pos, wv, sizeof wv);
            bool gr = game::GroundHeight(wv[0], wv[2], g);
            bool mr = game::MapRect(x0, z0, x1, z1);
            Log("  camera %d (%.1f %.1f %.1f yaw %.2f pitch %.2f); walker #%zu at %.1f %.1f %.1f (getter %d: %.1f %.1f %.1f) seat %d",
                cam, c.x, c.y, c.z, yaw, pitch, game::PlayerMachine(), wv[0], wv[1], wv[2], wp, w.x, w.y, w.z, game::Seat());
            Log("  ground under walker %d: %.2f; map %d: x %.0f..%.0f z %.0f..%.0f", gr, g, mr, x0, x1, z0, z1);
            for (size_t i = 0; i < game::MachineCount(); ++i) {
                char name[64]; game::Vec3 p{};
                if (!game::Machine(i) || !game::MachineName(i, name, sizeof name) || !game::MachinePos(i, p)) continue;
                game::Vec3 home{}; float homeYaw = 0;
                if (game::SiteSpot(i, home, homeYaw))
                    Log("  machine %zu %s at %.1f %.1f %.1f, owner %d, the site put it at %.2f %.2f heading %.0f deg",
                        i, name, p.x, p.y, p.z, game::Owner(i), home.x, home.z, homeYaw * 57.29578f);
                else Log("  machine %zu %s at %.1f %.1f %.1f, owner %d", i, name, p.x, p.y, p.z, game::Owner(i));
            }
        }
    }
    if (!menu::Visible() && !menu::WantsOverlay()) return;
    if (menu::Visible() && oClipCursor) oClipCursor(nullptr);   // free the mouse the game captured

    // The back buffer is asked for each frame and let go again: holding on to buffers would keep a
    // swap chain alive that the game wants to resize or replace.
    ID3D12Resource* target = nullptr;
    if (FAILED(sc->GetBuffer(sc->GetCurrentBackBufferIndex(), IID_PPV_ARGS(&target))) || !target) return;
    if (target->GetDesc().Format != R.format) {        // a new swap chain in another format: not ours to draw on
        static bool said = false;
        if (!said) { said = true; Log("back buffer format changed (%d, built for %d): overlay off", int(target->GetDesc().Format), int(R.format)); }
        target->Release(); return;
    }
    D3D12_CPU_DESCRIPTOR_HANDLE rtv = R.rtvHeap->GetCPUDescriptorHandleForHeapStart();
    R.dev->CreateRenderTargetView(target, nullptr, rtv);

    UINT slot = UINT(R.count % R.slots);
    if (R.fence->GetCompletedValue() < R.slotFence[slot]) {
        R.fence->SetEventOnCompletion(R.slotFence[slot], R.ev); WaitForSingleObject(R.ev, 1000);
    }

    lang::Tick();                                      // the game's language, and its fonts (outside a frame)
    ImGui_ImplDX12_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    menu::Draw();
    ImGui::Render();

    R.alloc[slot]->Reset();
    R.list->Reset(R.alloc[slot], nullptr);
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition.pResource = target;
    b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
    b.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
    R.list->ResourceBarrier(1, &b);
    R.list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
    R.list->SetDescriptorHeaps(1, &R.srvHeap);
    ImGui_ImplDX12_RenderDrawData(ImGui::GetDrawData(), R.list);
    b.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
    b.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
    R.list->ResourceBarrier(1, &b);
    R.list->Close();
    ID3D12CommandList* lists[] = { R.list };
    g_queue->ExecuteCommandLists(1, lists);
    g_queue->Signal(R.fence, ++R.fenceVal);
    R.slotFence[slot] = R.fenceVal;
    ++R.count;
    target->Release();                                // the swap chain keeps it alive while the GPU draws
}

// ------------------------------------------------------------------------------------------------
// hooks
static HRESULT STDMETHODCALLTYPE HkPresent(IDXGISwapChain3* sc, UINT sync, UINT flags) {
    InHook in;
    g_lastPresent = GetTickCount64();
    if (!(flags & DXGI_PRESENT_TEST)) Frame(sc);
    return oPresent(sc, sync, flags);
}
static HRESULT STDMETHODCALLTYPE HkPresent1(IDXGISwapChain3* sc, UINT sync, UINT flags, const DXGI_PRESENT_PARAMETERS* p) {
    InHook in;
    g_lastPresent = GetTickCount64();
    if (!(flags & DXGI_PRESENT_TEST)) Frame(sc);
    return oPresent1(sc, sync, flags, p);
}
// only while the game's queue is not known: the first direct queue that draws is it, then the table is put back
static void STDMETHODCALLTYPE HkExec(ID3D12CommandQueue* q, UINT n, ID3D12CommandList* const* l) {
    InHook in;
    if (g_execArmed && !g_queue && q->GetDesc().Type == D3D12_COMMAND_LIST_TYPE_DIRECT) {
        q->AddRef(); g_queue = q;
        DisarmExec();
        Log("direct queue %p", static_cast<void*>(q));
    }
    oExec(q, n, l);
}
static HRESULT STDMETHODCALLTYPE HkResize(IDXGISwapChain3* sc, UINT n, UINT w, UINT h, DXGI_FORMAT f, UINT fl) {
    InHook in;
    if (R.ready) WaitGpu();                              // our last frame is off the buffers before they go
    return oResize(sc, n, w, h, f, fl);
}
static BOOL WINAPI HkClipCursor(const RECT* r) {
    InHook in;
    if (R.ready && menu::Visible()) return oClipCursor(nullptr);
    return oClipCursor(r);
}
static BOOL WINAPI HkSetCursorPos(int x, int y) {
    InHook in;
    if (R.ready && menu::Visible()) return TRUE;         // game wants to re-center the mouse; not while the menu is up
    return oSetCursorPos(x, y);
}

// While the menu is open the game gets no mouse movement, wheel or button presses from raw input, so
// the camera holds still and a click on the menu does nothing in the world. Releases still go through:
// a button held down when the menu opened is let go as usual.
static void MuteMouse(RAWINPUT* r) {
    if (r->header.dwType != RIM_TYPEMOUSE) return;
    RAWMOUSE& m = r->data.mouse;
    if (!(m.usFlags & MOUSE_MOVE_ABSOLUTE)) m.lLastX = m.lLastY = 0;     // absolute (remote desktop, tablets): a zero would jump
    const USHORT ups = RI_MOUSE_BUTTON_1_UP | RI_MOUSE_BUTTON_2_UP | RI_MOUSE_BUTTON_3_UP | RI_MOUSE_BUTTON_4_UP | RI_MOUSE_BUTTON_5_UP;
    m.usButtonFlags &= ups;
    m.usButtonData = 0;
}
static bool MuteNow() { return R.ready && menu::Visible() && !g_unloaded; }

static UINT WINAPI HkGetRawInputData(HRAWINPUT h, UINT cmd, LPVOID data, PUINT size, UINT header) {
    InHook in;
    UINT n = oGetRawInputData(h, cmd, data, size, header);
    if (cmd == RID_INPUT && data && n != UINT(-1) && n >= sizeof(RAWINPUTHEADER) + sizeof(RAWMOUSE) && MuteNow())
        MuteMouse(static_cast<RAWINPUT*>(data));
    return n;
}
static UINT WINAPI HkGetRawInputBuffer(PRAWINPUT data, PUINT size, UINT header) {
    InHook in;
    UINT n = oGetRawInputBuffer(data, size, header);
    if (data && n != UINT(-1) && n > 0 && MuteNow()) {
        RAWINPUT* r = data;
        for (UINT i = 0; i < n; ++i) {
            MuteMouse(r);
            r = reinterpret_cast<RAWINPUT*>((reinterpret_cast<uintptr_t>(r) + r->header.dwSize + 7) & ~uintptr_t(7));   // blocks are 8-aligned
        }
    }
    return n;
}

static LRESULT CALLBACK HkWndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    InHook in;
    const bool firstPress = !(l & (1 << 30));
    if ((m == WM_KEYDOWN || m == WM_SYSKEYDOWN) && firstPress) {
        if (keys::Capturing() < 0 && keys::MenuKey(int(w), input::MessageVk(w, l))) {
            keys::QueueMenuPress();
            return 0;
        }
    }
    if (R.ready && menu::Visible()) {
        ImGui_ImplWin32_WndProcHandler(h, m, w, l);
        switch (m) {
        case WM_INPUT:
            return DefWindowProcW(h, m, w, l);           // raw mouse/keys: keep the game from seeing them
        case WM_MOUSEMOVE: case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_MBUTTONDOWN:
        case WM_LBUTTONDBLCLK: case WM_RBUTTONDBLCLK: case WM_MOUSEWHEEL: case WM_MOUSEHWHEEL:
        case WM_KEYDOWN: case WM_CHAR: case WM_SETCURSOR:
            return m == WM_SETCURSOR ? TRUE : 0;
        default: break;                                   // key/button releases still reach the game (no stuck keys)
        }
    }
    return CallWindowProcW(oWndProc, h, m, w, l);
}

// ------------------------------------------------------------------------------------------------
static bool InHeap(HANDLE heap, uintptr_t block) {           // a block in use, not one that was let go
    __try { return HeapValidate(heap, 0, reinterpret_cast<void*>(block)) != 0; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static bool GetVtables() {
    WNDCLASSEXW wc{ sizeof(wc) }; wc.lpfnWndProc = DefWindowProcW; wc.hInstance = g_self; wc.lpszClassName = L"dt_internal_dummy";
    RegisterClassExW(&wc);
    HWND w = CreateWindowW(wc.lpszClassName, L"", WS_OVERLAPPEDWINDOW, 0, 0, 64, 64, nullptr, nullptr, g_self, nullptr);
    IDXGIFactory4* f = nullptr; ID3D12Device* dev = nullptr; ID3D12CommandQueue* q = nullptr; IDXGISwapChain1* sc = nullptr;
    bool ok = false;
    HRESULT hf = CreateDXGIFactory1(IID_PPV_ARGS(&f)), hd = E_FAIL, hq = E_FAIL, hs = E_FAIL;
    if (SUCCEEDED(hf)) hd = D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&dev));
    if (SUCCEEDED(hd)) {
        D3D12_COMMAND_QUEUE_DESC qd{}; qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
        if (SUCCEEDED(hq = dev->CreateCommandQueue(&qd, IID_PPV_ARGS(&q)))) {
            DXGI_SWAP_CHAIN_DESC1 sd{};
            sd.Width = 64; sd.Height = 64; sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM; sd.SampleDesc.Count = 1;
            sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount = 2; sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
            if (SUCCEEDED(hs = f->CreateSwapChainForHwnd(q, w, &sd, nullptr, nullptr, &sc))) {
                g_scVt = *reinterpret_cast<void***>(sc);
                g_qVt = *reinterpret_cast<void***>(q);
                g_scQueueAt = g_scWndAt = 0;
                for (size_t at = 8; at < 0x1000; at += 8) {
                    uintptr_t v = 0;
                    if (!game::ReadAt(reinterpret_cast<uintptr_t>(sc) + at, v)) break;
                    if (!g_scQueueAt && v == reinterpret_cast<uintptr_t>(q)) g_scQueueAt = at;
                    if (!g_scWndAt && v == reinterpret_cast<uintptr_t>(w)) g_scWndAt = at;
                }
                HANDLE heaps[64]; const DWORD n = GetProcessHeaps(64, heaps);
                g_scHeap = nullptr;
                for (size_t back = 0; back <= 0x80 && !g_scHeap; back += 8)
                    for (DWORD i = 0; i < n && i < 64 && !g_scHeap; ++i)
                        if (InHeap(heaps[i], reinterpret_cast<uintptr_t>(sc) - back)) { g_scHeap = heaps[i]; g_scBlock = back; }
                ok = true;
            }
        }
    }
    if (sc) sc->Release(); if (q) q->Release(); if (dev) dev->Release(); if (f) f->Release();
    if (!ok) Log("vtables: window %p, factory %08lX, device %08lX, queue %08lX, swap chain %08lX", static_cast<void*>(w), hf, hd, hq, hs);
    DestroyWindow(w); UnregisterClassW(wc.lpszClassName, g_self);
    return ok;
}

// has the game put its window up? (ours for finding the tables is gone by now)
static bool GameWindowUp() {
    struct Ctx { DWORD pid; bool up; } c{ GetCurrentProcessId(), false };
    EnumWindows([](HWND h, LPARAM l) -> BOOL {
        auto* c = reinterpret_cast<Ctx*>(l); DWORD pid = 0;
        GetWindowThreadProcessId(h, &pid);
        RECT r{};
        if (pid == c->pid && IsWindowVisible(h) && GetWindowRect(h, &r) && r.right - r.left >= 320) { c->up = true; return FALSE; }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&c));
    return c.up;
}

// Is there a live swap chain here that draws to a window of the game's? One the game let go can still look whole in
// freed memory, so nothing of it is called: its block must be in use, and its window is read, not asked for.
static bool GameSwapChain(uintptr_t at) {
    void** vt = nullptr; HWND h = nullptr; DWORD pid = 0; RECT r{};
    if (!g_scHeap || !g_scWndAt || !InHeap(g_scHeap, at - g_scBlock)) return false;
    if (!game::ReadAt(at, vt) || vt != g_scVt || !game::ReadAt(at + g_scWndAt, h) || !IsWindow(h)) return false;
    GetWindowThreadProcessId(h, &pid);
    return pid == GetCurrentProcessId() && IsWindowVisible(h) && GetWindowRect(h, &r) && r.right - r.left >= 320;
}
// the places in [p, e) that hold `want`; stops where the memory goes away
static size_t Holding(const uintptr_t* p, const uintptr_t* e, uintptr_t want, uintptr_t* out, size_t max) {
    size_t n = 0;
    __try { for (; p < e && n < max; ++p) if (*p == want) out[n++] = reinterpret_cast<uintptr_t>(p); }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
    return n;
}
// The game's swap chain, found by looking through the program's own heaps for an object with DXGI's swap chain table.
// Read only; it takes a fraction of a second, on this thread.
static IDXGISwapChain3* FindSwapChain() {
    MEMORY_BASIC_INFORMATION m;
    for (uintptr_t a = 0x10000; VirtualQuery(reinterpret_cast<void*>(a), &m, sizeof m) && !g_unload;) {
        const uintptr_t b = reinterpret_cast<uintptr_t>(m.BaseAddress), e = b + m.RegionSize;
        if (e <= a) break;
        a = e;
        if (m.State != MEM_COMMIT || m.Type != MEM_PRIVATE || m.Protect != PAGE_READWRITE || m.RegionSize > (size_t(256) << 20)) continue;
        uintptr_t at[64];
        const size_t n = Holding(reinterpret_cast<uintptr_t*>(b), reinterpret_cast<uintptr_t*>(e), reinterpret_cast<uintptr_t>(g_scVt), at, 64);
        for (size_t i = 0; i < n; ++i) if (GameSwapChain(at[i])) return reinterpret_cast<IDXGISwapChain3*>(at[i]);
    }
    return nullptr;
}

static DWORD WINAPI Init(LPVOID) {
    Log("---- dt_internal loading");
    bool vt = false;
    for (int tries = 0; tries < 10 && !(vt = GetVtables()); ++tries) Sleep(1000);   // the game may still be starting its own device
    if (!vt) { Log("could not create a D3D12 swap chain to find the vtables"); FreeLibraryAndExitThread(g_self, 0); }
    // each original is stored before its hook goes live: the game may call in the very next instant
    oClipCursor = ClipCursor; oSetCursorPos = SetCursorPos;
    if ((g_iatClip = reinterpret_cast<ClipFn*>(FindIat("user32.dll", "ClipCursor")))) {
        oClipCursor = *g_iatClip;
        PatchPtr(reinterpret_cast<void**>(g_iatClip), reinterpret_cast<void*>(HkClipCursor));
    }
    if ((g_iatSetPos = reinterpret_cast<SetPosFn*>(FindIat("user32.dll", "SetCursorPos")))) {
        oSetCursorPos = *g_iatSetPos;
        PatchPtr(reinterpret_cast<void**>(g_iatSetPos), reinterpret_cast<void*>(HkSetCursorPos));
    }
    if ((g_iatRawData = reinterpret_cast<RawDataFn*>(FindIat("user32.dll", "GetRawInputData")))) {
        oGetRawInputData = *g_iatRawData;
        PatchPtr(reinterpret_cast<void**>(g_iatRawData), reinterpret_cast<void*>(HkGetRawInputData));
    }
    if ((g_iatRawBuf = reinterpret_cast<RawBufFn*>(FindIat("user32.dll", "GetRawInputBuffer")))) {
        oGetRawInputBuffer = *g_iatRawBuf;
        PatchPtr(reinterpret_cast<void**>(g_iatRawBuf), reinterpret_cast<void*>(HkGetRawInputBuffer));
    }
    oResize = static_cast<ResizeFn>(g_scVt[13]);
    oExec = static_cast<ExecFn>(g_qVt[10]);
    oPresent1 = static_cast<Present1Fn>(g_scVt[22]);
    oPresent = static_cast<PresentFn>(g_scVt[8]);
    Log("cursor hooks in (IAT ClipCursor %s, SetCursorPos %s, GetRawInputData %s, GetRawInputBuffer %s)",
        g_iatClip ? "yes" : "no", g_iatSetPos ? "yes" : "no", g_iatRawData ? "yes" : "no", g_iatRawBuf ? "yes" : "no");

    // Wait for the game's window, then for Steam's overlay to finish its own hooking (it rewrites the
    // start of Present; with no overlay, or one that leaves Present alone, eight seconds pass instead).
    InHook alive;                                       // this thread runs our code until the unload
    unsigned char first[8] = {}, now[8] = {};
    game::CopyIn(reinterpret_cast<uintptr_t>(oPresent), first, sizeof first);
    while (!g_unload && !GameWindowUp()) Sleep(100);
    for (int i = 0; i < 80 && !g_unload; ++i) {
        game::CopyIn(reinterpret_cast<uintptr_t>(oPresent), now, sizeof now);
        if (memcmp(first, now, sizeof now) || now[0] == 0xE9 || !GetModuleHandleW(L"gameoverlayrenderer64.dll")) break;
        Sleep(100);
    }
    Sleep(1000);
    Log("Present starts %02X %02X %02X %02X %02X (overlay %s)", now[0], now[1], now[2], now[3], now[4],
        GetModuleHandleW(L"gameoverlayrenderer64.dll") ? "loaded" : "not loaded");
    Log("a swap chain: queue at +0x%zX, window at +0x%zX, block -0x%zX of heap %p", g_scQueueAt, g_scWndAt, g_scBlock, g_scHeap);
    if (g_unload) { Shutdown(); return 0; }
    // The game makes its swap chain when it is ready to: look until it is there. After that, when nothing has been
    // drawn for a while, look again: the game may have thrown it away and made another.
    ULONGLONG nextLook = 0, since = GetTickCount64(); bool said = false;
    while (!g_unloaded) {
        Sleep(250);
        const ULONGLONG t = GetTickCount64();
        if (g_unload && !g_unloaded && t - g_lastPresent > 2000) {   // nothing is drawing: unload from here
            AcquireSRWLockExclusive(&g_frameLock);
            if (!g_unloaded) Shutdown();                   // unless a Present came back and did it meanwhile
            ReleaseSRWLockExclusive(&g_frameLock);
            break;
        }
        if (g_unload || t < nextLook || (g_sc && t - g_lastPresent < 3000)) continue;
        IDXGISwapChain3* sc = FindSwapChain();             // never the one we have: that one points at our table
        const ULONGLONG took = GetTickCount64() - t;
        nextLook = GetTickCount64() + (g_sc ? 10000 : 500) + took * 4;
        if (!sc) {
            if (!g_sc && !said && t - since > 30000) { said = true; Log("the game's swap chain is not found yet (a look takes %llu ms); still looking", took); }
            continue;
        }
        AcquireSRWLockExclusive(&g_frameLock);
        if (!g_unloaded && !g_unload) { if (g_sc) Log("the game made a new swap chain"); RestoreSwapChain(); g_lastPresent = GetTickCount64(); Adopt(sc); }
        ReleaseSRWLockExclusive(&g_frameLock);
        Log("found in %llu ms", took);
    }
    return 0;
}

// inject.py calls this with CreateRemoteThread to unload before loading a new build
extern "C" __declspec(dllexport) DWORD WINAPI RequestUnload(LPVOID) { g_unload = true; return 0; }

BOOL APIENTRY DllMain(HMODULE m, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = m;
        DisableThreadLibraryCalls(m);
        if (HANDLE t = CreateThread(nullptr, 0, Init, nullptr, 0, nullptr)) CloseHandle(t);
    }
    return TRUE;
}
