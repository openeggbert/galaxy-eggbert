# macOS and iOS through ANGLE: a note for later

**NOT TESTED. Nothing for Apple's systems was built, configured, run or packaged, and there are no build
files for them.** This only says what the present code would meet there.

Apple has no OpenGL ES 3 of its own on the Mac and stopped developing OpenGL everywhere. ANGLE is a library
that offers OpenGL ES 3.0 on top of Metal. The game draws with OpenGL ES 3.0 already, so it would need no
second renderer.

What is known:

- The game runs on ANGLE **on Linux** without a change of its code (see
  [verification.md](verification.md#angle)). SDL is told of ANGLE's libraries by its own settings:

  ```bash
  GALAXY_GRAPHICS=gles3 SDL_VIDEO_FORCE_EGL=1 \
  SDL_EGL_LIBRARY=<folder>/libEGL.so SDL_OPENGL_LIBRARY=<folder>/libGLESv2.so ./GalaxyEggbert
  ```

- OpenGL is called in `src/GalaxyEggbert/Render/` only, always through MetaGL, which takes its functions
  from whatever library SDL opened.
- SDL3, SDL3_mixer and ENet support both systems by themselves.

What a person would have to find out and do:

- Get ANGLE's libraries for the system and put them beside the program; ANGLE's licence (BSD) into
  `packaging/THIRD_PARTY.txt`.
- The folder of the player's files (`src/GalaxyEggbert/Game/UserFolder.*`) and of the game's data on each
  system.
- On iOS: files read from the bundle, the background (`HandleBackgroundEvent` serves Android now), the
  notch, touch controls, the local network's permission.
- Signing, packages and the shops' rules, the licences of the libraries included.
- All the comparisons of [visual-parity.md](visual-parity.md) anew.
