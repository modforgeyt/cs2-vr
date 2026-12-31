// A pretend VR runtime: a DLL that the real OpenXR loader opens by its manifest, and that hands
// everything on to the harness it is loaded into. Whose it is goes by its file name.
#include <windows.h>
#include <openxr/openxr.h>
#include <openxr/openxr_loader_negotiation.h>

static HMODULE g_me;
BOOL WINAPI DllMain(HINSTANCE me, DWORD, LPVOID) { g_me = me; return TRUE; }

extern "C" __declspec(dllexport) XrResult XRAPI_CALL xrNegotiateLoaderRuntimeInterface(const XrNegotiateLoaderInfo *, XrNegotiateRuntimeRequest * out) {
    char path[MAX_PATH];
    GetModuleFileNameA(g_me, path, MAX_PATH);
    auto told = (void (*)(const char *))GetProcAddress(GetModuleHandleA(nullptr), "StandInRuntime");
    if (!told) return XR_ERROR_INITIALIZATION_FAILED;
    told(path);
    out->runtimeInterfaceVersion = XR_CURRENT_LOADER_RUNTIME_VERSION;
    out->runtimeApiVersion = XR_MAKE_VERSION(1, 0, 34);
    out->getInstanceProcAddr = (PFN_xrGetInstanceProcAddr)GetProcAddress(GetModuleHandleA(nullptr), "xrGetInstanceProcAddr");
    return XR_SUCCESS;
}
