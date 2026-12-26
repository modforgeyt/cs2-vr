// The belt's shaders, through the compiler that the player's Windows has. Windows only.

#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <stdio.h>
#include <string.h>
#include "check.h"
#include "../src/AfxHookSource2/MirvVrPropsShaders.h"

typedef HRESULT (WINAPI * Compile_t)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO *, void *, LPCSTR, LPCSTR, UINT, UINT, ID3DBlob **, ID3DBlob **);

static void RunTests() {
    HMODULE dll = LoadLibraryExW(L"d3dcompiler_47.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    const Compile_t compile = dll ? (Compile_t)(void *)GetProcAddress(dll, "D3DCompile") : nullptr;
    CHECK(nullptr != compile);
    // Windows' own drawing without a card, to have it look the result over as well.
    ID3D11Device * device = nullptr;
    const HRESULT made = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, nullptr);
    if (FAILED(made)) printf("no device without a card here (0x%08lx), compiling only\n", (unsigned long)made);

    struct { const char * text, * entry, * kind; bool many; } const all[] = {
        { MirvVrProps::kModelShader, "vs", "vs_5_0" }, { MirvVrProps::kModelShader, "vsShadow", "vs_5_0" },
        { MirvVrProps::kModelShader, "psOwn", "ps_5_0" }, { MirvVrProps::kModelShader, "psGame", "ps_5_0" },
        { MirvVrProps::kPictureShader, "vs", "vs_5_0" }, { MirvVrProps::kPictureShader, "psJoin", "ps_5_0" },
        { MirvVrProps::kPictureShader, "psAround", "ps_5_0" }, { MirvVrProps::kModelShader, "vsBody", "vs_5_0" },
        { MirvVrProps::kModelShader, "vsBodyShadow", "vs_5_0" }, { MirvVrProps::kPictureShader, "psWorld", "ps_5_0" },
        { MirvVrProps::kPictureShader, "psWorld", "ps_5_0", true },
    };
    const D3D_SHADER_MACRO many[2] = { { "MANY", "1" }, { nullptr, nullptr } };
    for (const auto & one : all) {
        if (!compile) break;
        ID3DBlob * code = nullptr, * errors = nullptr;
        LARGE_INTEGER from, to, rate;
        QueryPerformanceFrequency(&rate);
        QueryPerformanceCounter(&from);
        const HRESULT hr = compile(one.text, strlen(one.text), "props", one.many ? many : nullptr, nullptr, one.entry, one.kind, 0, 0, &code, &errors);
        QueryPerformanceCounter(&to);
        printf("%-9s 0x%08lx  %5u bytes  %.1f ms\n%s", one.entry, (unsigned long)hr, code ? (unsigned)code->GetBufferSize() : 0u,
               1000.0 * (double)(to.QuadPart - from.QuadPart) / (double)rate.QuadPart, errors ? (const char *)errors->GetBufferPointer() : "");
        CHECK(SUCCEEDED(hr) && nullptr != code);
        if (device && code) {
            ID3D11VertexShader * vs = nullptr;
            ID3D11PixelShader * ps = nullptr;
            const bool vertex = 'v' == one.kind[0];
            CHECK(SUCCEEDED(vertex ? device->CreateVertexShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &vs)
                                   : device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &ps)));
            if (vs) vs->Release();
            if (ps) ps->Release();
        }
        if (code) code->Release();
        if (errors) errors->Release();
    }
    if (device) device->Release();
}
CHECK_MAIN()
