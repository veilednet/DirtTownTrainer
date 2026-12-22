// preview.exe: draws the trainer's menu off screen (no game, no window shown) and writes
// build\preview\<tab>.bmp, so the look can be checked without touching the running game.
//   preview.exe [scale]
// Built by tools\preview.bat. The session is a block of zeroes: pages show their empty states.
#include <windows.h>
#include <d3d11.h>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <string>
#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"
#include "../src/menu.h"
#include "../src/lang.h"
#include "../src/ui.h"
#include "../src/settings.h"
#include "../src/feature.h"
#include "../src/game.h"
#include "../src/features/teleport.h"
#include <cstring>

namespace game { void PreviewSession(uintptr_t s); }
extern "C" DWORD WINAPI RequestUnload(LPVOID) { return 0; }      // the Trainer card's button; nothing to unload here
void* PatchPtr(void**, void*) { return nullptr; }               // the hooks of dllmain.cpp: not here
void** FindIat(const char*, const char*) { return nullptr; }

static ID3D11Device* dev; static ID3D11DeviceContext* ctx;
static ID3D11Texture2D* tex; static ID3D11RenderTargetView* rtv; static ID3D11Texture2D* staging;
static const int W = 1500, H = 1200;

static void SaveBmp(const char* path) {
    ctx->CopyResource(staging, tex);
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(ctx->Map(staging, 0, D3D11_MAP_READ, 0, &m))) return;
    BITMAPFILEHEADER fh{}; BITMAPINFOHEADER ih{};
    ih.biSize = sizeof ih; ih.biWidth = W; ih.biHeight = -H; ih.biPlanes = 1; ih.biBitCount = 32;
    fh.bfType = 0x4D42; fh.bfOffBits = sizeof fh + sizeof ih; fh.bfSize = fh.bfOffBits + W * H * 4;
    FILE* f = fopen(path, "wb");
    if (f) {
        fwrite(&fh, sizeof fh, 1, f); fwrite(&ih, sizeof ih, 1, f);
        std::vector<unsigned char> row(W * 4);
        for (int y = 0; y < H; ++y) {
            const unsigned char* src = static_cast<const unsigned char*>(m.pData) + y * m.RowPitch;
            for (int x = 0; x < W; ++x) { row[x * 4] = src[x * 4 + 2]; row[x * 4 + 1] = src[x * 4 + 1]; row[x * 4 + 2] = src[x * 4]; row[x * 4 + 3] = 255; }
            fwrite(row.data(), 1, row.size(), f);
        }
        fclose(f);
    }
    ctx->Unmap(staging, 0);
}

// every widget of the kit in one window, on and off, so each can be compared with the game's
static void Kit() {
    ImGui::SetNextWindowPos(ImVec2(820, 60), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(620, 1000), ImGuiCond_Always);
    ImGui::Begin("##kit", nullptr, ImGuiWindowFlags_NoTitleBar);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 wp = ImGui::GetWindowPos(), ws = ImGui::GetWindowSize();
    dl->PushClipRectFullScreen(); ui::Paper(dl, wp, ImVec2(wp.x + ws.x, wp.y + ws.y)); dl->PopClipRect();
    static bool on = true, off = false; static float a = 2.0f, b = 40.0f, c = 1.0f;
    ui::Section("General", "F3");
    ui::Toggle("Fullscreen", &on); ui::Toggle("Keep game speed", &off);
    static const char* sizes[] = { "100%", "125%", "150%", "200%" };
    ui::Pick("UI size", sizes, 4, 2);
    ui::Mult("Engine power", &a, 0.5f, 20.0f); ui::Mult("Brakes", &c, 0.5f, 10.0f);
    ui::Slider("Volume", &b, 0, 100, "%.0f%%");
    ImGui::BeginDisabled(true); ui::Slider("Disabled", &b, 0, 100, "%.0f%%"); ui::Toggle("Disabled too", &on); ImGui::EndDisabled();
    ui::Hint("At about 30 frames a second or lower the game tries two physics steps a frame instead of going into slow motion.");
    ui::Sub("Recovery");
    ui::Button("Reset", ImVec2(-1, 0));
    ui::Button("Edit"); ImGui::SameLine(); ui::Button("Selected", ImVec2(0, 0), true); ImGui::SameLine(); ui::SmallButton("Small");
    ui::Section("This session");
    ui::Stat("start", "$16 373"); ui::Stat("sales", "$0"); ui::Stat("recovery", "-$400", true); ui::Stat("shop", "+$6 233");
    ui::Total("Balance", "$22 206");
    ui::KeyHelp("F2", "teleport"); ImGui::SameLine(0, 14); ui::KeyHelp("PgUp", "twice as fast");
    ui::Row("Unload the trainer", ui::KeyWidth("End")); ui::Key("End");
    ui::Note("balance set to $22 206.00"); ui::Warn("the game refused the move"); ui::Strong("Driving: Excavator");
    static char text[32] = "quarry gate"; static double xyz[3] = { 120.5, 33.0, -412.9 };
    { ui::Font f(ui::mono, ui::kMono); ImGui::SetNextItemWidth(200); ImGui::InputText("##t", text, sizeof text); ImGui::SetNextItemWidth(300); ImGui::InputScalarN("##x", ImGuiDataType_Double, xyz, 3, nullptr, nullptr, "%.1f"); }
    ImGui::End();
}

int main(int argc, char** argv) {
    float scale = argc > 1 ? float(atof(argv[1])) : 1.0f;
    WNDCLASSEXW wc{ sizeof wc }; wc.lpfnWndProc = DefWindowProcW; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"dt_preview";
    RegisterClassExW(&wc);
    HWND hwnd = CreateWindowW(wc.lpszClassName, L"", WS_POPUP, 0, 0, W, H, nullptr, nullptr, wc.hInstance, nullptr);   // never shown
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &dev, nullptr, &ctx))) { puts("no d3d11"); return 1; }
    D3D11_TEXTURE2D_DESC td{}; td.Width = W; td.Height = H; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    td.SampleDesc.Count = 1; td.BindFlags = D3D11_BIND_RENDER_TARGET;
    dev->CreateTexture2D(&td, nullptr, &tex); dev->CreateRenderTargetView(tex, nullptr, &rtv);
    td.BindFlags = 0; td.Usage = D3D11_USAGE_STAGING; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    dev->CreateTexture2D(&td, nullptr, &staging);

    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO(); io.IniFilename = nullptr;
    menu::Style();
    ImGui_ImplWin32_Init(hwnd); ImGui_ImplDX11_Init(dev, ctx);
    lang::Tick();                                                              // DT_LANG=fr: the pages in that language
    while (lang::FontLoading()) { Sleep(50); lang::Tick(); }                   // Japanese, Korean, Chinese: the game's font
    if (!menu::Visible()) menu::Toggle();                                      // the menu starts closed in the game
    settings::Set("menu.scale", scale); settings::Set("menu.x", 60.0f); settings::Set("menu.y", 60.0f);                 // in memory only: nothing here calls Flush

    // a stand-in session: zeroes, with believable figures where the pages read them (so they draw as in a site)
    static std::vector<unsigned char> fake(0x30000, 0);
    {
        auto put = [](size_t off, auto v) { memcpy(&fake[off], &v, sizeof v); };
        const uintptr_t base = reinterpret_cast<uintptr_t>(fake.data());
        put(game::B().balance, 248350.0);
        put(game::B().map_blocks, int(0)); put(game::B().map_blocks + 4, int(0));
        put(game::B().map_blocks + 8, int(40)); put(game::B().map_blocks + 12, int(40)); put(game::B().block_m, 16.0f);
        put(0x804, 0.0f); put(0x80C, 14.0f); put(0x860, 0.0f); put(0x864, 0.25f); put(0x884, (unsigned char)0); put(0x828, 0.08f);
        const float belt[] = { 2.5f, 1.5f, 20, 1, 0.5f, 1.0f, 10 };
        for (int i = 0; i < 7; ++i) put(0x1133C + 4 * i, belt[i]);
        put(0x1133C + 0x1C, int(3)); put(0x1133C + 0x20, 0.5f);
        const size_t blast[] = { 0, 4, 0x34, 0x38, 0x54, 0x60, 0x64, 0x6C, 0x70, 0x78, 0x7C };
        const float bv[] = { 3, 12, 2, 1, 20, 5, 5, 2, 0.5f, 2, 0.5f };
        for (int i = 0; i < 11; ++i) put(0x5988 + blast[i], bv[i]);
        const float load[] = { 9, 0, 0, 2.5f, 3, 8, 12, 1, 2 };
        for (int i = 0; i < 9; ++i) put(0x14F70 + 4 * i, load[i]);
        const uintptr_t look = 0x253A8;
        put(look + 0x2F0, 3.0f); put(look + 0x2F4, 40.0f); put(look + 0x354, 4.0f); put(look + 0x358, 40.0f);
        const float tint[] = { 0.20f, 0.25f, 0.35f, 0.30f, 0.35f, 0.50f };
        for (int i = 0; i < 6; ++i) put(look + 0x6E8 + 4 * i, tint[i]);
        put(look + 0x71C, int(2)); put(look + 0x720, 12.0f); put(look + 0x724, 24.0f);
        memcpy(&fake[0x2FF00], "snow", 5);                                     // one material, "snow"
        put(0x2F000, base + 0x2FF00); put(0x2F008, size_t(4));
        put(0x3090, base + 0x2F000); put(0x3098, base + 0x2F000 + 0x170);
    }
    tp::Spots().push_back({ "Quarry gate", { 140, 31, 470 }, 0 });              // two saved spots for the Map and Teleport pages
    tp::Spots().push_back({ "Top of the hill", { 450, 40, 180 }, 0 });
    static const char* tabs[] = { "money", "move", "vehicle", "world", "game" };
    CreateDirectoryA("build\\preview", nullptr);
    if (argc > 2 && !strcmp(argv[2], "on")) {                                  // preview.exe 1 on: some things switched on, for the tags
        settings::Set("veh.power", 5.0f); settings::Set("veh.speed", 4.0f); settings::Set("hyd.speed", 2.0f); settings::Set("speed.game", 2.0f);
        for (Feature* f : Features()) f->LoadSettings();                       // in memory only, as above
    }
    for (int withSession = 0; withSession < 2; ++withSession) {
        game::PreviewSession(withSession ? reinterpret_cast<uintptr_t>(fake.data()) : 0);
        for (int t = 0; t < 5; ++t) {
            if (!withSession && t) break;
          for (int pg = 0; pg < (withSession ? menu::PageCount(t) : 1); ++pg) {
            menu::SetTab(t); menu::SetPage(t, pg);
            for (int frame = 0; frame < 8; ++frame) {    // a few frames so sizes settle
                lang::Tick();
                ImGui_ImplDX11_NewFrame(); ImGui_ImplWin32_NewFrame();
                io.DisplaySize = ImVec2(float(W), float(H)); io.DeltaTime = 1.0f / 60.0f;
                ImGui::NewFrame();
                if (withSession)                         // the pages that read the site's figures in their Tick
                    for (Feature* f : Features())
                        if (!strcmp(f->Page(), "Blasting") || !strcmp(f->Page(), "Sky") || !strcmp(f->Page(), "Trucks")) f->Tick();
                ImGui::SetNextWindowPos(ImVec2(60, 60), ImGuiCond_Always);
                menu::Draw();
                Kit();
                ImGui::Render();
                const float clear[4] = { 0.20f, 0.36f, 0.20f, 1.0f };          // forest green, like the game behind its pages
                ctx->OMSetRenderTargets(1, &rtv, nullptr); ctx->ClearRenderTargetView(rtv, clear);
                D3D11_VIEWPORT vp{ 0, 0, float(W), float(H), 0, 1 }; ctx->RSSetViewports(1, &vp);
                ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
            }
            ctx->Flush();
            char path[128]; snprintf(path, sizeof path, "build\\preview\\%s_%d%s.bmp", tabs[t], pg, withSession ? "" : "_nosite");
            SaveBmp(path); printf("wrote %s (%s)\n", path, menu::PageName(t, pg));
          }
        }
    }
    return 0;
}
