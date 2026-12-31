# Architecture decisions of the migration

What the parts are and how a frame flows is in
[the handbook, chapter 2](../handbook/02-architecture.md). Here is why.

## The game's own small foundation, not an engine

The original called XNA's API everywhere: `GraphicsDevice`, `SpriteBatch`, `BasicEffect`,
`ContentManager`, `Vector3`, `TimeSpan`. Two ways out were possible: a layer with the same names over
OpenGL, or rewriting the callers. A layer would have kept XNA's design alive for one game, with every
one of its rules to be learned by whoever maintains it. So the callers were rewritten, and below them
is only what this game uses: about 8 000 lines in `Math/`, `Render/`, `Platform/`, `Input/`,
`Audio/`, `Assets/` and `Net/`, each a handful of plain classes.

- **No service locator, no plugins, no ECS.** `App/main.cpp` makes the window, the game makes the
  rest, and everything is handed on as a reference. What owns what can be read from the members.
- **`std` first.** `std::string` in UTF-8, `std::vector`, `std::unique_ptr`, `std::function`,
  `std::chrono`, `std::filesystem`. No own containers, no reference counting beyond the textures and
  meshes that models share.
- **Errors.** What cannot be opened throws `std::runtime_error` with the file and the reason. Where
  the game can go on without it (a shader of the higher effect levels, the loudspeakers, a gamepad)
  the caller says so in the log and goes on.

## One renderer

There is one way to draw, written for OpenGL ES 3.0. Desktop OpenGL 3.3, WebGL 2 and OpenGL ES 3.0
differ in the first lines of a shader (`#version`, precision) and in nothing else. All calls go
through MetaGL, which checks them and knows what the context offers.

`Render::Device` holds the state the next draw obeys as a plain value (`Device::state`): copy it, change
it, put it back. OpenGL's own state is never read back. Three kinds of paint exist: `Material` (the
standard look, once XNA's `BasicEffect`, `AlphaTestEffect` and `SkinnedEffect`), `Shader` (the game's own
effects) and `DrawScreenPass` (a picture through a shader).

## Things kept on purpose, although a new program would not have them

Everything the player sees and the recorded demos depend on was kept, to the bit where that was
possible:

- **Row vectors.** `p * world * view * projection`, as XNA had it, and a projected depth of 0 to 1 that the
  vertex shaders turn into OpenGL's -1 to 1. Changing it would have meant touching every formula of
  the game at once.
- **Sums in double, rounded once** (`Math/Vector.hpp`), and `-ffp-contract=off` for the whole game.
  The demos and golden traces are replays of the simulation: another last bit is another walk.
- **XNA's half pixel** (`Device::PixelCenterOffset`): what is drawn with a `Material` lies where it lay.
- **100 ns ticks** in the frame clock and in the clips (`ClipTime`), as `TimeSpan` had.
- **The files.** `savedata.txt`, `resume.txt`, `.vwr`, `avatar.skinnedmodel.json`, `.clip.bin`: same
  names, same bytes, same folders.
- **The network packets**, byte for byte (`Net/LanProtocol.hpp`), so that this version plays with
  the released ones.

## Losing the graphics card

A phone or a browser may take the OpenGL context away. MetaGL tells every `GpuResource`, which
forgets its object numbers and later makes itself again from memory. Nothing else in the game has to
know. On desktops, where it does not happen, the copies in memory are not kept.

## Dependencies

All are git submodules in `third_party/`, pinned by commit: MetaGL, SDL3, SDL3_mixer, ENet, libcurl, mbedTLS. A clone
with its submodules builds without anything else being fetched, except GoogleTest for the tests. The
rule for the future is the same: a new library needs the owner's word, and it comes as a pinned
submodule.
