# Third-party software in a release

A release zip contains this project's own files — `cs2vr.exe`, the VR parts of
`AfxHookSource2.dll`, the configs — and the following, which belong to other people. Their
licence texts ship inside `hook\`: `LICENSE-advancedfx.txt` and the folder `LICENSES\`.

**Our licence does not reach any of it.** This project is [Apache 2.0](LICENSE), and that
governs our own code and nothing else: the advancedfx code compiled into
`AfxHookSource2.dll` is MIT and stays MIT in your hands, OpenEXR stays BSD-3-Clause, the
OpenXR loader stays Apache-2.0 under its own copyright. A licence on a combined work speaks
for the part its authors wrote, and cannot alter what somebody else already granted over
theirs — in either direction.

| Component | Where it is in the zip | Licence | What it is here for |
| --- | --- | --- | --- |
| [advancedfx / HLAE](https://github.com/advancedfx/advancedfx) | `hook\x64\AfxHookSource2.dll` (built from it, with this project's patches and sources added), `hook\resources\` | MIT | The hook itself: the render-pass loop, the engine hooks and the console this project builds on. |
| [OpenXR loader](https://github.com/KhronosGroup/OpenXR-SDK) | `hook\x64\openxr_loader.dll` | Apache-2.0, with JsonCpp inside it (MIT): `hook\LICENSES\LICENSE-openxr-loader.txt` | Finds and loads the machine's OpenXR runtime. |
| [OpenEXR](https://github.com/AcademySoftwareFoundation/openexr) and [Imath](https://github.com/AcademySoftwareFoundation/Imath) | `hook\x64\OpenEXR*.dll`, `Iex*.dll`, `IlmThread*.dll`, `Imath*.dll` | BSD-3-Clause: `hook\LICENSES\LICENSE-openexr.txt`; with [libdeflate](https://github.com/ebiggers/libdeflate) inside (MIT): `LICENSE-libdeflate.txt` | Imported by HLAE's image writers. Loaded with the hook whether or not anything is recorded. |
| Microsoft Visual C++ runtime | `hook\x64\msvcp140*.dll`, `vcruntime140*.dll`, `concrt140.dll` | Microsoft redistributable terms | Shipped beside the hook so nothing has to be installed first. |
| [meshoptimizer](https://github.com/zeux/meshoptimizer) (its index and vertex decoders, commit 67a14bf) | inside `AfxHookSource2.dll`; source in `src/third-party/` | MIT, `hook\LICENSES\LICENSE-meshoptimizer.txt` | Unpacks CS2's own models while the game runs. |
| Hand shape from [WebXR Input Profiles](https://github.com/immersive-web/webxr-input-profiles), `generic-hand` of `@webxr-input-profiles/assets` 1.0.20 | inside `AfxHookSource2.dll`; numbers in `src/AfxHookSource2/MirvVrHandMesh.h` | MIT, Copyright (c) 2019 Amazon: `hook\LICENSES\LICENSE-webxr-input-profiles.txt` | The shape of your hands. The gloves, skin and grips are the mod's own. |
| [Zstandard](https://github.com/facebook/zstd) (its decoder, commit 9943ea1) | inside `AfxHookSource2.dll`; source in `src/third-party/` | BSD-3-Clause, `hook\LICENSES\LICENSE-zstd.txt` | The same. |
| [Saira Condensed and Saira Semi Condensed](https://github.com/Omnibus-Type/Saira), and [Noto Sans](https://github.com/notofonts/latin-greek-cyrillic) | inside `AfxHookSource2.dll` and in `window\fonts.css`; source in `src/AfxHookSource2/MirvVrFonts.inl` | SIL Open Font License 1.1: `hook\LICENSES\LICENSE-saira.txt`, `LICENSE-noto-sans.txt` | The letters in the menus. Changed: only the letters that are needed, under the names Vrmenu Caps, Wide, Text and Strong. These copies stay under that same licence. |
| [Detours](https://github.com/microsoft/Detours) and [RapidXML](https://rapidxml.sourceforge.net) | inside `AfxHookSource2.dll` | MIT; Boost or MIT: `hook\LICENSES\LICENSE-detours.txt`, `LICENSE-rapidxml.txt` | HLAE's own dependencies. |
| The Rust libraries in HLAE's hook | inside `AfxHookSource2.dll` | each one's licence is in `hook\LICENSES\advancedfx\THIRDPARTY.yml` | HLAE's own dependencies. |
| Small helper classes from Valve's Source SDK, in HLAE's changed version | inside `AfxHookSource2.dll`; not in this repository | Copyright Valve Corporation. Valve publishes that SDK for free mods, not for ones that are sold | How HLAE's code talks to the running game. |

**None of Counter-Strike 2's files are included** — no game binaries, maps, models, sounds or demo
files — and nothing here may be used to redistribute them. The records of the original project's
experiments, in `docs/experiments`, have screenshots of the running game. Counter-Strike 2 has to be installed
from Steam by whoever runs this.

The mod can show CS2's own weapon models on the belt, CS2's own character as the player's body, CS2's own icons
in the display and its map pictures in the starter's window. It opens them in the Counter-Strike 2
that is installed on the same PC, while the game runs, and only reads them: no copy of them is
in this project, in a release, or left on the disk. How those files are laid out was learnt from
[ValveResourceFormat](https://github.com/ValveResourceFormat/ValveResourceFormat) (MIT, commit
549c841); the code that reads them is this project's own. The belts, the pouches, the CT and
the T body, the stand-ins for the weapons and everything they are painted with are made by this project's own code, from
numbers, and use nobody's pictures.

If a component is missing from this table, that is a bug in the table: please open an issue.
