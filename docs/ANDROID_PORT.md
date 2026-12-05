# Android port engineering plan

This document records the verified platform boundaries before implementation. It is not a claim that an Android build already works.

## Current desktop architecture

The game entry point is `Program.Main`, which creates `MadnessInteractiveReloaded`. The game constructor currently:

- creates a `Walgelijk.Game` with `Walgelijk.OpenTK.OpenTKWindow`;
- creates audio with `OpenALAudioRenderer`;
- reads the GPU renderer through OpenTK OpenGL;
- sets a desktop window icon and desktop window settings;
- initialises resource packages, save directories, mods, scenes and settings;
- starts the Walgelijk game loop synchronously.

The current project targets `.NET 9` and references Walgelijk 0.30.0, Walgelijk.OpenTK 0.24.0, Walgelijk.OpenTK.MotionTK 1.2.0 and Walgelijk.PortAudio 0.5.0. It also references NativeFileDialogExtendedSharp and includes Windows DLLs in the project.

Gameplay logic is substantial and should be reused: character movement, AI, animation, weapons, melee, ragdolls, levels, campaign and arena systems are already separate from the startup class.

## Android port requirements

### 1. Establish a mobile platform host

The desktop `OpenTKWindow` cannot simply be instantiated as an Android Activity. An Android host must provide a lifecycle-aware graphics surface and drive the Walgelijk update/render loop while handling pause, resume, rotation and surface recreation. The exact Walgelijk extension points need to be verified against the engine source and package versions before selecting an implementation.

### 2. Input adapter and touch layout

The game currently maps actions to keyboard keys and mouse buttons in `Shared/ControlScheme.cs`. Android needs a touch-input adapter that exposes equivalent held/pressed/released states for:
- movement left/right;
- jump/dodge and interact;
- attack, melee and aim/block;
- throw and four abilities.

The intended on-screen layout is a left movement pad and right-side action buttons, with optional controller support. Existing gameplay systems should continue consuming game actions rather than depending directly on Android touch events.

### 3. Audio and media

Replace or conditionally exclude desktop OpenAL/PortAudio initialisation with an Android-compatible audio renderer. Video playback through MotionTK needs a separate compatibility check and may need to be disabled or replaced on Android.

### 4. Files, assets and saves

Keep packaged read-only game assets separate from writable Android app data. Save data, settings, campaign progress and mods currently use desktop-relative directories and must be redirected to Android app-private storage. Desktop file dialogs and mod loading need mobile-safe alternatives.

### 5. Desktop-only features

The level/weapon/armour editors, console, native file dialogs, crash-report browser launch, process priority manipulation and window icon handling need conditional compilation, mobile replacements, or exclusion from the first Android release.

## Implementation sequence

1. Inspect Walgelijk engine source and exact package targets; identify supported custom window, input, audio and lifecycle interfaces.
2. Add a separate Android app project without changing the existing desktop target.
3. Bring up a graphics surface and a minimal Walgelijk scene on device.
4. Implement touch-to-game-action input and test movement/combat.
5. Port asset packaging, save paths and audio.
6. Add Android CI that produces a signed-debug APK artifact; run on a real device before calling it playable.
7. Re-enable optional features incrementally and test campaign, arena, menus and save/load.

## Current verification status

- Source architecture inspected: startup, project dependencies, control mapping and gameplay directory structure.
- Android host: not implemented.
- Touch controls: not implemented.
- Android build: not run.
- APK: not produced.

Do not treat a successful .NET Android project build alone as proof that the game runs. The graphics loop, input, audio, assets and lifecycle must all be tested on an Android device.


## Engine-source findings (follow-up investigation)

The engine source confirms that `Walgelijk.Window` is an abstract platform boundary, but it is not a small input-only adapter. A concrete window must provide a graphics implementation (`IGraphics`), a `RenderTarget`, coordinate transforms, lifecycle methods, and a per-frame `LoopCycle`. The desktop `OpenTKWindow` creates an OpenTK `NativeWindow`, owns the GL context, swaps buffers, pumps GLFW events and transfers its `InputState` into `Game.State.Input`.

The engine's `Game.Start()` owns a synchronous, blocking main loop. Each frame it updates systems, renders the scene and compositor, executes the render queue, then calls `Window.LoopCycle()`. This is important for Android: simply hosting the game in an Android Activity or forwarding touch events will not make it render. The Android graphics context must remain current on the thread performing all OpenGL calls, and Android lifecycle/context recreation must be coordinated with the engine's blocking loop.

The `IGraphics` contract is substantial: drawing regular and instanced vertex buffers, uniforms, GPU resource upload/deletion, render-target blits, texture sampling and stencil state are all required. A new Android renderer would therefore be a major engine backend, not just an Android Activity wrapper.

### Updated technical direction

Before writing a device project, prototype the engine backend boundary against the exact Walgelijk 0.30.0 / Walgelijk.OpenTK 0.24.0 dependency set used by this game. Current upstream engine source is useful for understanding the architecture, but must not be assumed API-identical to those pinned package versions. In particular:

- Confirm whether the pinned OpenTK package includes an Android-capable context/window backend and whether it uses Android EGL rather than GLFW.
- Determine whether Walgelijk can be stepped manually; otherwise a dedicated render thread must own the Android EGL context for the lifetime of the blocking `Game.Start()` loop.
- Implement or adapt `Window`, `IGraphics`, `RenderTarget`, and input-state production as a coordinated backend.
- Ensure GL resources are recreated after Android destroys/recreates the surface; test suspend/resume and orientation changes.
- Use Android-compatible audio and replace desktop-only file dialogs and filesystem assumptions.

The NuGet listing for a later Walgelijk.OpenTK release shows a computed `.NET Android` compatibility target, but this is not evidence that the game’s pinned 0.24.0 backend supports Android runtime execution. Compatibility metadata alone does not provide an Android window/context implementation.

## Status after engine-source inspection

- Confirmed abstract platform window boundary and required graphics contract.
- Confirmed `Game.Start()` owns a blocking update/render loop.
- Confirmed desktop backend is built around OpenTK `NativeWindow` and GLFW event pumping.
- No Android graphics backend or APK has been implemented yet.

## Dependency compatibility audit

The pinned Walgelijk.OpenTK 0.24.0 project file was checked directly. It targets net9.0 and references OpenTK 4.8.2. Its package description is a windowing, input, video and audio interface built around OpenTK; it is not an Android host package. OpenTK's own FAQ says the current OpenTK line officially runs on Windows, Linux and macOS, while Android/iOS support belonged to older versions and current mobile support is untested. Therefore the existing dependency chain does not provide a verified Android EGL/Activity integration that this game can simply enable.

The game startup source also contains concrete desktop-GL assumptions:
- It imports OpenTK.Graphics.OpenGL4 and queries GL.GetString(StringName.Renderer) during startup.
- It creates OpenTKWindow with a desktop window title and pixel dimensions, then sets a desktop icon and VSync.
- Its built-in textured shader starts with GLSL #version 330 core. Android OpenGL ES drivers generally require an ES shader dialect (for example GLSL ES 3.00) and a compatible renderer implementation; changing only the shader header is not enough because the backend must also replace every GL call and resource lifecycle operation.
- The constructor directly initialises OpenALAudioRenderer, desktop process priority, desktop-relative resource paths, local mods folders and synchronous shutdown saves.
- The entry point assumes Environment.CurrentDirectory, a game-root DLL and desktop crash-report file/browser behavior.

These findings rule out a safe retarget-the-project-to-Android change. A real port needs an Android-native surface/context provider (EGL or a proven Android-capable host), an OpenGL ES-compatible IGraphics backend, and a lifecycle-safe way to run or refactor the Walgelijk game loop. The existing game systems and content are reusable only after that platform layer is working.

## Go/no-go gate for implementation

Do not add a nominal Android app project or CI workflow that only compiles a blank Activity and call it a game port. The first implementation gate is a tiny, device-runnable renderer proof using the exact Walgelijk 0.30.0 interfaces:
1. Create and own an Android EGL context on a dedicated render thread (or prove an alternative context/thread model).
2. Implement enough of Window, RenderTarget and IGraphics to clear the screen and draw one textured quad.
3. Demonstrate surface destruction/recreation and pause/resume without stale GL handles.
4. Only then instantiate a minimal Walgelijk scene, and subsequently the MIR startup path.

If the renderer proof cannot be built and run on an Android device, stop before adapting game input, menus or gameplay. This avoids producing a misleading APK that installs but shows a blank screen.

## Dependency audit status

- Pinned Walgelijk.OpenTK 0.24.0 project file inspected: OpenTK 4.8.2, target net9.0.
- OpenTK official FAQ checked: current mobile support is untested; Android/iOS support was in older versions.
- MIR startup source inspected for OpenGL4, desktop window, audio, filesystem and process assumptions.
- Android EGL host: not implemented or device-tested.
- OpenGL ES renderer: not implemented or device-tested.
- Installable playable APK: not available.
## Backend candidate found

A more promising route has been identified and documented in `docs/ANDROID_BACKEND_SPIKE.md`: MobileGL can expose a desktop OpenGL 4.6 Core frontend on Android using a DirectGLES backend. OpenTK 4.8.2 provides a public `IBindingsContext` interface for custom GL function-pointer loading, so it may be possible to reuse the existing `OpenTKGraphics` implementation while replacing only the desktop GLFW window/context host with an Android EGL `Window` implementation.

This is still a proof-of-concept direction, not a completed backend. The key unverified steps are packaging MobileGL's LGPL-3.0 native Android library into this APK, creating the EGL context through MobileGL's exported EGL functions, resolving OpenTK's complete GL4 entry-point table, and running the MIR render path on a real arm64 Android device.

Detailed spike: [ANDROID_BACKEND_SPIKE.md](ANDROID_BACKEND_SPIKE.md).

## Revised Android host implementation target

The MobileGL source and Android integration guide now provide a more concrete host contract than the earlier generic EGL plan:

- Package MobileGL's own `libMobileGL.so` for `arm64-v8a`; do not use its separate FCL renderer-plugin APK as a runtime dependency.
- Obtain an `ANativeWindow*` from the Android `Surface` using a tiny JNI/NDK bridge. Keep the native window reference alive until the render thread detaches its EGL surface.
- Call the EGL exports from MobileGL itself to create the display, config, desktop OpenGL context and Android window surface. Resolve OpenTK GL4 functions from MobileGL's `eglGetProcAddress`, then call `GL.LoadBindings` on the same dedicated render thread.
- Use a public `Walgelijk.RenderTexture` as the AndroidWindow's render target. The existing `OpenTKGraphics.CurrentTarget` supports RenderTexture and loads its framebuffer through the existing GPU cache. Blit that framebuffer to the MobileGL default framebuffer and swap.
- Use `Walgelijk.EmptyAudioRenderer` for the first visual/gameplay bring-up if a mobile audio renderer is not ready; this is preferable to failing startup because OpenAL/PortAudio cannot load. Audio can be added after the game is rendering and controllable.
- Translate Android touch pointers into Walgelijk's `InputState` held/down/up sets. Preserve the existing `ControlScheme` action mappings by translating touch controls to the same virtual keyboard/mouse inputs, rather than rewriting gameplay systems.

The pinned source project is still a desktop `.NET 9` executable. A separate Android application target must be added and the game bootstrap must accept an injected `Window`/audio renderer; otherwise its current constructor unconditionally creates OpenTKWindow and OpenAL. The Android host must also extract or otherwise expose `resources/base.waa` and other runtime resources to the paths expected by the existing asset loaders.

These are implementation tasks, not completed code. The native library build, .NET Android compilation, EGL context creation, and actual MIR scene rendering have not yet passed a build or device test.
