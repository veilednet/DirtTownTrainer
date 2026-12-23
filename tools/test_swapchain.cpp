// The trainer's drawing hooks, without the game: loads a trainer DLL, makes the swap chain only seconds later (a slow
// start), throws it away and makes another. Steam's overlay reads DXGI's shared table whenever a swap chain is made and
// hooks what it finds there; were that the trainer, the two would call each other without end. So the table must hold
// DXGI's own functions at every moment, and the trainer must still find each swap chain.
//   test_swapchain.exe <dll> [seconds before the first swap chain]
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <cstdio>
#include <cstdlib>
#include <string>
#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "advapi32.lib")

static HWND w; static ID3D12Device* dev; static ID3D12CommandQueue* q; static IDXGIFactory4* f;
static ID3D12CommandAllocator* al; static ID3D12GraphicsCommandList* list; static void** shared; static HMODULE dll; static int bad = 0;

static bool Ours(void* fn) {
    HMODULE m = nullptr;
    return GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<LPCWSTR>(fn), &m) && m == dll;
}
static void Look(const char* when) {
    for (int i : { 8, 13, 22 }) if (shared && Ours(shared[i]) && ++bad < 4) printf("  the shared table's entry %d is the trainer's (%s)\n", i, when);
}
static IDXGISwapChain1* Make() {
    DXGI_SWAP_CHAIN_DESC1 d{}; d.Width = 640; d.Height = 360; d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1;
    d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; d.BufferCount = 2; d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    IDXGISwapChain1* sc = nullptr; HRESULT hr = f->CreateSwapChainForHwnd(q, w, &d, nullptr, nullptr, &sc);
    if (FAILED(hr)) { printf("no swap chain %08lX\n", hr); exit(2); }
    return sc;
}
static void Pump() { MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m); }
static void Wait(double s) { for (ULONGLONG t = GetTickCount64() + ULONGLONG(s * 1000); GetTickCount64() < t; Sleep(1)) { Pump(); Look("waiting"); } }
static void Flush();
static bool Draw(IDXGISwapChain1* sc, double s) {
    bool hooked = false;
    for (ULONGLONG t = GetTickCount64() + ULONGLONG(s * 1000); GetTickCount64() < t;) {
        Pump(); Flush(); al->Reset(); list->Reset(al, nullptr); list->Close();
        ID3D12CommandList* l[] = { list }; q->ExecuteCommandLists(1, l);
        sc->Present(1, 0); Look("drawing");
        hooked = Ours((*reinterpret_cast<void***>(sc))[8]);
    }
    return hooked;
}
static void Flush() {
    ID3D12Fence* fe = nullptr; dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fe)); q->Signal(fe, 1);
    while (fe->GetCompletedValue() < 1) Sleep(1); fe->Release();
}
int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 2) return 2;
    WNDCLASSW wc{}; wc.lpfnWndProc = DefWindowProcW; wc.lpszClassName = L"tsc"; wc.hInstance = GetModuleHandleW(nullptr); RegisterClassW(&wc);
    w = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"tsc", L"test", WS_POPUP, -5000, -5000, 640, 360, nullptr, nullptr, wc.hInstance, nullptr);
    ShowWindow(w, SW_SHOWNOACTIVATE);
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&f))) || FAILED(D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&dev)))) return 2;
    D3D12_COMMAND_QUEUE_DESC qd{}; dev->CreateCommandQueue(&qd, IID_PPV_ARGS(&q));
    dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&al));
    dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, al, nullptr, IID_PPV_ARGS(&list)); list->Close();
    IDXGISwapChain1* t = Make(); shared = *reinterpret_cast<void***>(t); t->Release(); Flush();
    if (!(dll = LoadLibraryA(argv[1]))) { printf("cannot load %s\n", argv[1]); return 2; }
    Wait(argc > 2 ? atof(argv[2]) : 6);
    IDXGISwapChain1* a = Make(); Look("first made");
    bool one = Draw(a, 5); printf("first swap chain: %s\n", one ? "hooked" : "NOT hooked");
    Flush(); ULONG left = a->Release(); Flush();   // the queue has to be done with a swap chain before it goes
    printf("  let go (%lu left)\n", left);
    Wait(4);
    IDXGISwapChain1* b = Make(); Look("second made");
    bool two = Draw(b, 14); printf("second swap chain: %s\n", two ? "hooked" : "NOT hooked");
    if (auto un = reinterpret_cast<DWORD(WINAPI*)(LPVOID)>(GetProcAddress(dll, "RequestUnload"))) un(nullptr);
    bool still = Draw(b, 2); printf("after the unload: %s\n", still ? "STILL hooked" : "back to DXGI's");
    const HRESULT gone = dev->GetDeviceRemovedReason();
    if (FAILED(gone)) { printf("the device was lost: %08lX\n", gone); ++bad; }
    printf("%s\n", one && two && !still && !bad ? "PASS" : "FAIL");
    fflush(stdout); TerminateProcess(GetCurrentProcess(), one && two && !still && !bad ? 0 : 1);
}
