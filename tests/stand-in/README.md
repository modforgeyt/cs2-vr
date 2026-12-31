The VR half of the hook, run against a pretend headset and a pretend game: canted eyes, two
Index controllers, a camera that answers the mouse two frames late, recoil, zoom. It checks
every OpenXR call, both eyes, the aim, each kind of gun, the buttons and the VR menu.

It proves nothing about CS2 or SteamVR themselves. Built with mingw, with HLAE's
`MirvTime.h` and `shared/AfxConsole.h` and the OpenXR headers beside it, and run under wine
or Windows. It is not part of the Windows build.

Mode `link` tries how the headset comes in, with the real OpenXR loader (`LINK` is a folder with `openxr_loader.dll`, and
`link/runtime.cpp` and `link/asleep.cpp` built as `runtime.dll` and `asleep.exe`). It makes pretend runtimes for SteamVR, Meta and Virtual Desktop,
connects and drops them, and closes and starts their programs, in the order a player might.
