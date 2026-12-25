#include "stdafx.h"

#include "MirvVrProps.h"

#include "../shared/AfxConsole.h"

#include <d3d11_1.h>
#include <math.h>
#include <string.h>
#include <vector>

// Set while we draw, so that HLAE does not take our calls for the game's.
extern bool g_bInOwnDraw;

namespace MirvVrProps {
namespace {

const float kNear = 0.02f, kFar = 20.0f;
const int kSides = 14;

struct Vertex { float at[3]; float out[3]; };

struct Constants {
    float screen[16];
    float turn[12];       // the shape's rotation, for the light
    float colour[4];
};

const char kShader[] =
    "cbuffer C : register(b0) { row_major float4x4 screen; row_major float3x4 turn; float4 colour; };\n"
    "struct V { float4 at : SV_Position; float3 out_ : NORMAL; };\n"
    "V vs(float3 at : POSITION, float3 n : NORMAL) { V v; v.at = mul(screen, float4(at, 1)); v.out_ = mul((float3x3)turn, n); return v; }\n"
    "float4 ps(V v) : SV_Target {\n"
    "  float3 n = normalize(v.out_);\n"
    "  float light = 0.55 + 0.35 * saturate(n.y * 0.5 + 0.5) + 0.20 * saturate(dot(n, normalize(float3(0.4, 0.5, 0.75))));\n"
    "  return float4(colour.rgb * light * colour.a, colour.a);\n"
    "}\n";

typedef HRESULT (WINAPI * Compile_t)(LPCVOID, SIZE_T, LPCSTR, const void *, void *, LPCSTR, LPCSTR, UINT, UINT, ID3DBlob **, ID3DBlob **);

struct Things {
    ID3D11Device * device = nullptr;
    ID3D11VertexShader * vs = nullptr;
    ID3D11PixelShader * ps = nullptr;
    ID3D11InputLayout * layout = nullptr;
    ID3D11Buffer * vertices = nullptr;
    ID3D11Buffer * constants = nullptr;
    ID3D11BlendState * blend = nullptr;
    ID3D11DepthStencilState * depth = nullptr;
    ID3D11RasterizerState * raster = nullptr;
    ID3DDeviceContextState * state = nullptr;
    ID3D11Texture2D * depthTexture = nullptr;
    ID3D11DepthStencilView * depthView = nullptr;
    UINT depthWidth = 0, depthHeight = 0;
    UINT boxCount = 0, cylinderCount = 0;
    bool failed = false;
} g;

template<class T> void Drop(T *& p) { if (p) { p->Release(); p = nullptr; } }

bool Fail(const char * what, HRESULT hr) {
    if (!g.failed) advancedfx::Warning("AFXVR: the belt and the magazines cannot be drawn: %s (0x%08x). They still work.\n", what, (unsigned)hr);
    g.failed = true;
    return false;
}

void Face(std::vector<Vertex> & v, const float a[3], const float b[3], const float c[3], const float d[3], const float n[3]) {
    const float * corners[6] = { a, b, c, a, c, d };
    for (int i = 0; i < 6; i++) {
        Vertex x;
        memcpy(x.at, corners[i], sizeof(x.at));
        memcpy(x.out, n, sizeof(x.out));
        v.push_back(x);
    }
}

void Shapes(std::vector<Vertex> & v) {
    for (int axis = 0; axis < 3; axis++) for (int side = -1; side <= 1; side += 2) {
        const int p = (axis + 1) % 3, q = (axis + 2) % 3;
        float n[3] = { 0, 0, 0 }, corner[4][3];
        n[axis] = (float)side;
        static const float ps[4] = { -1, 1, 1, -1 }, qs[4] = { -1, -1, 1, 1 };
        for (int i = 0; i < 4; i++) { corner[i][axis] = (float)side; corner[i][p] = ps[i]; corner[i][q] = qs[i]; }
        Face(v, corner[0], corner[1], corner[2], corner[3], n);
    }
    g.boxCount = (UINT)v.size();
    for (int i = 0; i < kSides; i++) {
        const float a = 6.2831853f * (float)i / kSides, b = 6.2831853f * (float)(i + 1) / kSides, m = 0.5f * (a + b);
        const float p[4][3] = { { cosf(a), sinf(a), -1 }, { cosf(b), sinf(b), -1 }, { cosf(b), sinf(b), 1 }, { cosf(a), sinf(a), 1 } };
        const float n[3] = { cosf(m), sinf(m), 0 };
        Face(v, p[0], p[1], p[2], p[3], n);
        for (int end = -1; end <= 1; end += 2) {
            const float c[3] = { 0, 0, (float)end }, x[3] = { cosf(a), sinf(a), (float)end }, y[3] = { cosf(b), sinf(b), (float)end };
            Vertex t[3];
            memcpy(t[0].at, c, 12); memcpy(t[1].at, x, 12); memcpy(t[2].at, y, 12);
            for (int k = 0; k < 3; k++) { memcpy(t[k].out, c, 12); v.push_back(t[k]); }
        }
    }
    g.cylinderCount = (UINT)v.size() - g.boxCount;
}

bool Make(ID3D11Device * device) {
    if (g.device == device && g.state) return true;
    if (g.failed) return false;
    Release();
    g.device = device;
    device->AddRef();

    // From Windows itself and nowhere else.
    HMODULE compiler = LoadLibraryExW(L"d3dcompiler_47.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    Compile_t compile = compiler ? (Compile_t)GetProcAddress(compiler, "D3DCompile") : nullptr;
    if (!compile) return Fail("no d3dcompiler_47.dll", HRESULT_FROM_WIN32(GetLastError()));

    ID3DBlob * vs = nullptr, * ps = nullptr;
    HRESULT hr = compile(kShader, sizeof(kShader) - 1, "props", nullptr, nullptr, "vs", "vs_5_0", 0, 0, &vs, nullptr);
    if (SUCCEEDED(hr)) hr = compile(kShader, sizeof(kShader) - 1, "props", nullptr, nullptr, "ps", "ps_5_0", 0, 0, &ps, nullptr);
    if (SUCCEEDED(hr)) hr = device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &g.vs);
    if (SUCCEEDED(hr)) hr = device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &g.ps);
    if (SUCCEEDED(hr)) {
        const D3D11_INPUT_ELEMENT_DESC elements[2] = {
            { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        };
        hr = device->CreateInputLayout(elements, 2, vs->GetBufferPointer(), vs->GetBufferSize(), &g.layout);
    }
    Drop(vs);
    Drop(ps);
    if (FAILED(hr)) return Fail("the shaders", hr);

    std::vector<Vertex> v;
    Shapes(v);
    D3D11_BUFFER_DESC buffer = {};
    buffer.ByteWidth = (UINT)(v.size() * sizeof(Vertex));
    buffer.Usage = D3D11_USAGE_IMMUTABLE;
    buffer.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA data = { v.data(), 0, 0 };
    hr = device->CreateBuffer(&buffer, &data, &g.vertices);
    buffer.ByteWidth = sizeof(Constants);
    buffer.Usage = D3D11_USAGE_DYNAMIC;
    buffer.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    buffer.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (SUCCEEDED(hr)) hr = device->CreateBuffer(&buffer, nullptr, &g.constants);

    D3D11_BLEND_DESC blend = {};
    blend.RenderTarget[0].BlendEnable = TRUE;
    blend.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
    blend.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    blend.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    blend.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    blend.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    blend.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    blend.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    if (SUCCEEDED(hr)) hr = device->CreateBlendState(&blend, &g.blend);

    D3D11_DEPTH_STENCIL_DESC depth = {};
    depth.DepthEnable = TRUE;
    depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    depth.DepthFunc = D3D11_COMPARISON_LESS;
    if (SUCCEEDED(hr)) hr = device->CreateDepthStencilState(&depth, &g.depth);

    D3D11_RASTERIZER_DESC raster = {};
    raster.FillMode = D3D11_FILL_SOLID;
    raster.CullMode = D3D11_CULL_NONE;
    raster.DepthClipEnable = TRUE;
    if (SUCCEEDED(hr)) hr = device->CreateRasterizerState(&raster, &g.raster);
    if (FAILED(hr)) return Fail("the buffers", hr);

    // A whole drawing state of our own. Swapping it in and out is what guarantees the game
    // finds everything as it left it.
    ID3D11Device1 * device1 = nullptr;
    hr = device->QueryInterface(__uuidof(ID3D11Device1), (void**)&device1);
    if (SUCCEEDED(hr)) {
        const D3D_FEATURE_LEVEL level = device->GetFeatureLevel();
        const UINT flags = (device->GetCreationFlags() & D3D11_CREATE_DEVICE_SINGLETHREADED) ? D3D11_1_CREATE_DEVICE_CONTEXT_STATE_SINGLETHREADED : 0;
        hr = device1->CreateDeviceContextState(flags, &level, 1, D3D11_SDK_VERSION, __uuidof(ID3D11Device), nullptr, &g.state);
        device1->Release();
    }
    if (FAILED(hr)) return Fail("no state to draw with", hr);
    return true;
}

bool MakeDepth(ID3D11Device * device, UINT width, UINT height) {
    if (g.depthView && g.depthWidth == width && g.depthHeight == height) return true;
    Drop(g.depthView);
    Drop(g.depthTexture);
    D3D11_TEXTURE2D_DESC desc = {};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_D32_FLOAT;
    desc.SampleDesc.Count = 1;
    desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    HRESULT hr = device->CreateTexture2D(&desc, nullptr, &g.depthTexture);
    if (SUCCEEDED(hr)) hr = device->CreateDepthStencilView(g.depthTexture, nullptr, &g.depthView);
    if (FAILED(hr)) return Fail("the depth", hr);
    g.depthWidth = width;
    g.depthHeight = height;
    return true;
}

// The columns of a rotation.
void Matrix(const float q[4], float m[9]) {
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    m[0] = 1 - 2 * (y * y + z * z); m[1] = 2 * (x * y - z * w);     m[2] = 2 * (x * z + y * w);
    m[3] = 2 * (x * y + z * w);     m[4] = 1 - 2 * (x * x + z * z); m[5] = 2 * (y * z - x * w);
    m[6] = 2 * (x * z - y * w);     m[7] = 2 * (y * z + x * w);     m[8] = 1 - 2 * (x * x + y * y);
}

bool IsSrgb(DXGI_FORMAT format) {
    return DXGI_FORMAT_R8G8B8A8_UNORM_SRGB == format || DXGI_FORMAT_B8G8R8A8_UNORM_SRGB == format || DXGI_FORMAT_B8G8R8X8_UNORM_SRGB == format;
}

} // namespace

void ToScreen(const Eye & eye, const Part & part, float out[16]) {
    float e[9], s[9];
    Matrix(eye.turn, e);
    Matrix(part.turn, s);
    const float d[3] = { part.at[0] - eye.at[0], part.at[1] - eye.at[1], part.at[2] - eye.at[2] };

    // Into the eye: its rotation backwards.
    float view[3][4];
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) view[r][c] = (e[r] * s[c] + e[3 + r] * s[3 + c] + e[6 + r] * s[6 + c]) * part.half[c];
        view[r][3] = e[r] * d[0] + e[3 + r] * d[1] + e[6 + r] * d[2];
    }
    // And through its window. It looks along -z, and Direct3D's depth runs 0 to 1.
    const float width = eye.right - eye.left, height = eye.up - eye.down;
    const float a = kFar / (kNear - kFar), b = kNear * kFar / (kNear - kFar);
    for (int c = 0; c < 4; c++) {
        out[0 + c]  = 2.0f / width * view[0][c] + (eye.right + eye.left) / width * view[2][c];
        out[4 + c]  = 2.0f / height * view[1][c] + (eye.up + eye.down) / height * view[2][c];
        out[8 + c]  = a * view[2][c] + (3 == c ? b : 0.0f);
        out[12 + c] = -view[2][c];
    }
}

bool Draw(ID3D11DeviceContext * context, ID3D11Texture2D * target, DXGI_FORMAT format, const Eye & eye, const Scene & scene) {
    if (0 >= scene.count || g.failed || !context || !target) return false;
    if (D3D11_DEVICE_CONTEXT_IMMEDIATE != context->GetType()) return false;

    ID3D11Device * device = nullptr;
    target->GetDevice(&device);
    if (!device) return false;
    D3D11_TEXTURE2D_DESC desc = {};
    target->GetDesc(&desc);
    ID3D11DeviceContext1 * context1 = nullptr;
    ID3D11RenderTargetView * view = nullptr;
    bool ok = Make(device) && MakeDepth(device, desc.Width, desc.Height)
        && (SUCCEEDED(context->QueryInterface(__uuidof(ID3D11DeviceContext1), (void**)&context1)) || Fail("Direct3D 11.1", 0));
    if (ok) {
        D3D11_RENDER_TARGET_VIEW_DESC rtv = {};
        rtv.Format = format;
        rtv.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
        HRESULT hr = device->CreateRenderTargetView(target, &rtv, &view);
        ok = SUCCEEDED(hr) || Fail("the picture", hr);
    }
    if (ok) {
        const bool before = g_bInOwnDraw;
        g_bInOwnDraw = true;
        ID3DDeviceContextState * theirs = nullptr;
        context1->SwapDeviceContextState(g.state, &theirs);

        const D3D11_VIEWPORT port = { 0.0f, 0.0f, (float)desc.Width, (float)desc.Height, 0.0f, 1.0f };
        const UINT stride = sizeof(Vertex), offset = 0;
        const bool srgb = IsSrgb(format);
        context->ClearDepthStencilView(g.depthView, D3D11_CLEAR_DEPTH, 1.0f, 0);
        context->OMSetRenderTargets(1, &view, g.depthView);
        context->OMSetBlendState(g.blend, nullptr, 0xffffffff);
        context->OMSetDepthStencilState(g.depth, 0);
        context->RSSetState(g.raster);
        context->RSSetViewports(1, &port);
        context->IASetInputLayout(g.layout);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->IASetVertexBuffers(0, 1, &g.vertices, &stride, &offset);
        context->VSSetShader(g.vs, nullptr, 0);
        context->PSSetShader(g.ps, nullptr, 0);
        context->VSSetConstantBuffers(0, 1, &g.constants);
        context->PSSetConstantBuffers(0, 1, &g.constants);

        for (int i = 0; i < scene.count && i < kMostParts; i++) {
            const Part & part = scene.parts[i];
            Constants c = {};
            ToScreen(eye, part, c.screen);
            float m[9];
            Matrix(part.turn, m);
            for (int r = 0; r < 3; r++) for (int k = 0; k < 3; k++) c.turn[r * 4 + k] = m[r * 3 + k];
            for (int k = 0; k < 3; k++) c.colour[k] = srgb ? powf(part.colour[k], 2.2f) : part.colour[k];
            c.colour[3] = part.colour[3];
            D3D11_MAPPED_SUBRESOURCE mapped;
            if (FAILED(context->Map(g.constants, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) break;
            memcpy(mapped.pData, &c, sizeof(c));
            context->Unmap(g.constants, 0);
            if (kCylinder == part.shape) context->Draw(g.cylinderCount, g.boxCount);
            else context->Draw(g.boxCount, 0);
        }

        ID3D11RenderTargetView * none = nullptr;
        context->OMSetRenderTargets(1, &none, nullptr);
        ID3DDeviceContextState * ours = nullptr;
        context1->SwapDeviceContextState(theirs, &ours);
        Drop(theirs);
        Drop(ours);
        g_bInOwnDraw = before;
    }
    Drop(view);
    Drop(context1);
    device->Release();
    return ok;
}

void Release() {
    Drop(g.vs); Drop(g.ps); Drop(g.layout); Drop(g.vertices); Drop(g.constants);
    Drop(g.blend); Drop(g.depth); Drop(g.raster); Drop(g.state);
    Drop(g.depthView); Drop(g.depthTexture);
    Drop(g.device);
    g.depthWidth = g.depthHeight = 0;
}

} // namespace MirvVrProps
