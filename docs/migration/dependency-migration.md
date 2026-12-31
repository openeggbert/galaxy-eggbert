# What replaced CNA, cna-engine, easy-gl and sharp-runtime

None of the four is a dependency any more: not in CMake, the packages, CI, the Android project or the
tools. There is no layer with their names and no copy of their code. How that was checked is in
[verification.md](verification.md).

## Library by library

| Was | Did for the game | Is now |
|---|---|---|
| **CNA**, `Microsoft::Xna::Framework` | game loop, window, graphics, input, sound, content, storage, LAN sessions | the game's own `App/`, `Platform/`, `Render/`, `Input/`, `Audio/`, `Assets/`, `Net/` over SDL3, MetaGL, SDL3_mixer and ENet |
| **cna-engine** | camera, mesh builder, GPU meshes, texture regions | `Render/Camera`, `Render/MeshBuilder` and `MeshData`, `Render/Mesh`, `UvRect` |
| **easy-gl** | OpenGL objects and shaders under CNA | `Render/GpuResource`, `Texture`, `RenderTarget`, `Shader`, `Material` |
| **sharp-runtime**, `System::` | `TimeSpan`, `String`, streams, events, exceptions | the C++ standard library |
| meta-gl | OpenGL loader, reached through easy-gl | **MetaGL**, used directly; a submodule |
| libcurl, OpenSSL, FFmpeg, Draco, cgltf ... | came with CNA; the game used the first two for internet play only | gone |

## Type by type, the ones met most often

| XNA / .NET name | Now | Worth knowing |
|---|---|---|
| `Vector2/3/4`, `Matrix`, `Quaternion` | `Math::Vec2/3/4`, `Mat4`, `Quat` | same conventions, same last bit |
| `Color` | `Math::Color` | from 0 to 1 only through `Color::FromUnit` |
| `BoundingFrustum`, `Rectangle` | `Math::Frustum`, `Math::Rect` | |
| `GraphicsDevice` and its states | `Render::Device` and `Device::state` | a plain value to copy and put back |
| `BasicEffect`, `AlphaTestEffect`, `SkinnedEffect` | `Render::Material` | one class; its shader is chosen from what is set |
| `ShaderEffect` (CNA's own) | `Render::Shader` | |
| `SpriteBatch` | `Game::QuadBatch`, `Render::DrawScreenPass` | |
| `RenderTarget2D`, `Texture2D` | `Render::RenderTarget`, `Render::Texture` | |
| `SkinnedModelEXT` | `Assets::SkinnedModel` | reads the same files |
| `ContentManager` | none | each part loads its files itself |
| `Game`, `GameTime` | `App/GalaxyEggbertGameLoop.cpp`, `App/FrameClock.hpp` | |
| `Keyboard`, `Mouse`, `GamePad`, `TouchPanel`, `Accelerometer` | `Input::InputDevices` | `Input::Key` keeps the numbers: demos and resume files store them |
| `SoundEffect`, `SoundEffectInstance`, `MediaPlayer` | `Audio::Clip`, `Voice`, `Music` | |
| `NetworkSession` (SystemLink) | `Net::Lan::Session`, `Net/LanSearch` | the same packets |
| `NetworkSession` (PlayerMatch), Gamer Services, Guide | **nothing** | see below |
| `TimeSpan` | `std::chrono` | in 100 ns ticks where the picture depends on it |

## Internet play is missing

The released version could play over the internet through a server of CNA's
(cna-gamer-services-server): accounts and sign-in over HTTPS, the game's packets through a
WebSocket relay. CNA did all of that. **This version does not have it.** The multiplayer
menu does not show the button for a server; games on the local network, and over a VPN that behaves
like one ([handbook, chapter 9](../handbook/09-multiplayer.md)), work as before.

It was not left out silently, and it is not a decision against it. It needs

- HTTPS and WebSocket, hence a new library (libcurl was behind CNA's) and certificates on each
  platform. A new dependency is the owner's decision;
- the server to test against. Its source was found after the migration's other parts were done (commit `be2f92a` of
  cna-gamer-services-server).

What is ready for it: the menus and the match know a session that is online (`App/NetSession.hpp`:
`SetServer`, `Online`, `Internet`, `SetInternet`, `RetrySignIn`, all answering "no" now), the texts are still
translated, and `tools/net_internet.sh` and `tools/server/galaxy-server.sh` are unchanged. The protocol
of the server, `https://host:port/cna/v1`, is described in CNA's repository.

## Smaller things that are different

Found while comparing; none was thought worth copying.

- The four shown texts that only CNA's sign-in could produce are gone from the translations ("signed
  out", "no sign-in: {0}", "the network could not start: {0}", "search failed: {0}").
- CNA's own notice "signed in as ..." no longer slides in over the menu.
- F9 and F10, by which CNA pretended to lose the graphics card, do nothing. In a browser
  `tools/web_play.mjs` can do it (`lose`, `restore`).
- The editor's highlight of a block draws the twelve edges of the box. The original did so with OpenGL
  ES; with desktop OpenGL it drew the triangles' diagonals too.
- Changing the frame rate in Setup leaves the window as large as it is. The original put it back to 800x480.
- The web page's picture has no black outline and follows the size of the browser's window.
- The log's first word (`GalaxyEggbert:`, once `GalaxyEggbertCNA:`) and the
  lines about the graphics card read differently.
- Under Windows the program needs no DLL beside it.

## What was looked at in the old libraries' code

The replacements were written for this game, not copied. But they had to give the same results, so
CNA's and easy-gl's sources were read for it, and three things follow them closely:

- the formulas of the standard material: light, fog, alpha test, skinning, the half pixel
  (`Render/Material.cpp`), and of the matrices and quaternions (`Math/`);
- the packets of the local network game (`Net/LanProtocol.cpp`), a format that has to be the same;
- the format of the model files (`Assets/SkinnedModel.cpp`, `tools/rd4_to_gltf/export_model.py`).

CNA is under the Microsoft Public License and derives in part from FNA (the same licence, (c)
2009-2021 Ethan Lee and the MonoGame Team); easy-gl and cna-engine are under the MIT licence.
`packaging/THIRD_PARTY.txt` names them for that reason. Whether anything here is derived from them in
the legal sense is not for this file to say (`docs/provenance/licences.md`, question 6).
