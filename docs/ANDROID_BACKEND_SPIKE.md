# Android graphics backend spike

## Decision candidate

Use MobileGL as the compatibility backend first, instead of immediately rewriting the entire Walgelijk renderer for OpenGL ES. MobileGL is a native Android implementation of desktop OpenGL 4.6 Core over a DirectGLES (OpenGL ES 3.x) or DirectVulkan backend. Its upstream documentation explicitly lists Android, EGL, Android window surfaces, an arm64-v8a packaging path, and a minimum Android API level of 26. This is materially closer to the MIR renderer's existing desktop OpenGL 4 code than a hand-written GLES port.

Upstream references:
- MobileGL source: https://github.com/MobileGL-Dev/MobileGL
- Android plugin integration guide: https://github.com/MobileGL-Dev/MobileGL/blob/main/userguide/android-plugin.md
- Android/FCL embedding guide: https://github.com/MobileGL-Dev/MobileGL/blob/main/userguide/android-fcl.md
- Platform matrix: https://github.com/MobileGL-Dev/MobileGL-docs/blob/main/platforms.md
- Backend matrix: https://github.com/MobileGL-Dev/MobileGL-docs/blob/main/backends.md

## Proposed stack

1. Android .NET Activity + Android SurfaceView (not OpenTK NativeWindow and not GLFW).
2. A dedicated render thread owns the Android ANativeWindow, EGL display/context/surface and all GL calls.
3. Build/embed MobileGL's Android arm64-v8a native library in the APK. Its EGL frontend must be loaded before creating the context; request a desktop OpenGL context through MobileGL's EGL entry points, then use OpenTK 4.8.2 GL bindings with a custom IBindingsContext resolver.
4. Implement a Walgelijk AndroidWindow deriving from Walgelijk.Window. It owns an Android RenderTarget, forwards size/focus/close state, maps touch to Game.State.Input, and swaps the EGL window surface in LoopCycle.
5. Reuse Walgelijk.OpenTK.OpenTKGraphics and its GPU caches if the OpenTK GL function table resolves to MobileGL and the complete MIR render path passes a smoke test. This avoids a second full renderer implementation.
6. Keep a 1x1 EGL pbuffer current while the Android surface is detached, if MobileGL's EGL implementation supports it, so the GL context and GPU objects can survive normal Activity surface recreation. Treat actual context loss as a separate recovery problem.

## Why this is preferable to a direct GLES port

The upstream OpenTK backend is not just a few drawing calls. OpenTKGraphics plus its shader manager, texture cache, render-texture cache, vertex-buffer cache, material cache and utility code collectively use desktop GL 4 entry points. Notable calls include direct-state-access uniform updates, named framebuffer blits, immutable or sized texture formats, and GL4 shader semantics. Replacing these with GLES requires auditing and porting the entire graphics folder and the shaders. MobileGL advertises a desktop GL 4.6 Core frontend on Android, with DirectGLES translating that API to the device's GLES driver. That creates a potential route to reuse the existing graphics backend unchanged.

## Critical proof-of-concept gates

Do not switch the game startup to this path until each gate passes:

### Gate A — native library and EGL
- Build MobileGL for Android arm64-v8a using its documented Android CMake/Gradle toolchain (NDK 27.3.13750724 in the current FCL build instructions; API 26 minimum).
- Verify the MobileGL Android packaging can be embedded in this app rather than only loaded by FCL's renderer-plugin protocol.
- From the app process, resolve MobileGL EGL entry points, obtain an ANativeWindow from the Android Surface, create a desktop OpenGL context, and confirm the returned GL renderer string is MobileGL.
- Confirm OpenTK 4.8.2's GL.LoadBindings can resolve every function used by OpenTKGraphics through a custom binding context.

### Gate B — Walgelijk renderer
- Instantiate OpenTKGraphics with a custom Android RenderTarget while the MobileGL EGL context is current.
- Clear the screen, draw a textured quad, draw an indexed/instanced buffer, compile the built-in shaders, and render/blit a RenderTexture.
- Test the MIR shader set and any custom shader files; a desktop GL 4 frontend should preserve #version 330 core but this must be verified on-device.

### Gate C — lifecycle
- Run Game.Start on the dedicated EGL-owning render thread; Window.LoopCycle swaps buffers and waits when no window surface is attached.
- On surface destruction, detach the EGL window surface without moving GL work to the Android UI thread. On recreation, attach the new ANativeWindow and resume swaps.
- Verify context retention through pause/resume. If context loss occurs, the current Walgelijk GPU caches are not sufficient by themselves: some texture and vertex-buffer CPU copies are discarded after upload, so resource rehydration or a controlled full game restart must be designed.

## Important limitations and risks

- MobileGL is an actively developed C++ compatibility layer, not a turnkey .NET Android graphics package. Its Android plugin and FCL embedding examples are for launcher integrations; this game needs its own APK packaging and EGL bootstrap.
- MobileGL's Android guide documents arm64-v8a and API 26 minimum. That sets the first device target; x86_64 can be evaluated later.
- The plugin's server/display mode is not a suitable primary solution for this game: the guide says its display surface has no input handling and out-of-process windowed rendering has extra constraints. Prefer an in-process/monolith EGL context in the game APK.
- OpenTK's FAQ says current OpenTK 4 mobile support is untested. The custom binding resolver and Android context must therefore be proven independently.
- No source code for the actual AndroidWindow/EGL bootstrap has been committed yet; no Android APK or device test exists. This document is an engineering spike decision, not a completed backend.

## Fallback

If MobileGL cannot be embedded or OpenTK binding resolution fails, port the Walgelijk OpenTK graphics folder to OpenGL ES 3.1 using Silk.NET.OpenGLES or Android GLES bindings. That is a larger and less desirable route because it requires shader translation and auditing every GL4-only call.

## Current result

- A credible compatibility backend has been identified: MobileGL DirectGLES on Android.
- A concrete route exists to reuse the current OpenTK graphics implementation behind a custom Android EGL window host.
- The native Android packaging and EGL/OpenTK interop remain unproven and are the next implementation tasks.
- Playable APK: not available.
## Verified OpenTK interop seam

OpenTK 4.8.2 source includes the public OpenTK.IBindingsContext interface specifically for custom window/context hosts. Its own XML documentation gives SDL_GL_GetProcAddress as the example and instructs callers to invoke GL.LoadBindings(customContext). The OpenTK OpenGL4 binding table is therefore not inherently tied to GLFW; the desktop windowing layer is the part that must be replaced.

MobileGL's Android build exports the EGL frontend entry points, including eglGetProcAddress, from libMobileGL.so. This gives the proposed bridge a concrete native symbol to resolve against. The intended bootstrap is:

```csharp
using System;
using System.Runtime.InteropServices;
using OpenTK;
using OpenTK.Graphics.OpenGL4;

internal sealed class MobileGlBindingsContext : IBindingsContext
{
    [DllImport("MobileGL", EntryPoint = "eglGetProcAddress")]
    private static extern IntPtr EglGetProcAddress(
        [MarshalAs(UnmanagedType.LPUTF8Str)] string name);

    public IntPtr GetProcAddress(string procName)
    {
        var address = EglGetProcAddress(procName);
        if (address == IntPtr.Zero || address == new IntPtr(1) ||
            address == new IntPtr(2) || address == new IntPtr(3))
            return IntPtr.Zero;
        return address;
    }
}

// Call only after a MobileGL EGL context is current on this thread:
GL.LoadBindings(new MobileGlBindingsContext());
```

This is a proof-of-concept sketch, not yet compiled. The Android EGL bootstrap must also call MobileGL's exported EGL entry points (rather than accidentally creating a context through the platform's unrelated system EGL implementation), and the APK must package the correct arm64-v8a libMobileGL.so before this resolver can work. Validate the function-pointer convention and all required OpenTK entry points on device.

## Licensing

MobileGL source files identify the project as LGPL-3.0-only. If the native library is bundled in the APK, include the required license notices and provide the corresponding source/relinking rights and any modifications in a manner compliant with the LGPL. This needs to be handled before distributing an APK.

## Updated feasibility result

- OpenTK 4.8.2 explicitly supports custom GL function loading through IBindingsContext; GLFW is not required by the GL binding layer itself.
- MobileGL's Android EGL frontend exports eglGetProcAddress and supports Android EGL window surfaces according to its source and platform guide.
- This makes reuse of OpenTKGraphics through a custom AndroidWindow technically plausible, subject to the native library packaging and EGL bootstrap proof.
- No compiled Android bridge or device validation exists yet.

## Reuse the existing window renderer without forking Walgelijk.OpenTK

A further source-level inspection found a way to avoid the internal window-render-target registration used by OpenTKWindowRenderTarget. Walgelijk.OpenTK.OpenTKGraphics already supports Walgelijk.RenderTexture as its CurrentTarget: its setter loads the render texture into the existing GPU cache and binds its framebuffer. RenderTexture is a public Walgelijk type, and OpenTKGraphics.TryGetId(RenderTexture, ...) exposes the framebuffer handle.

Therefore the Android window can use a normal Walgelijk.RenderTexture as its logical Window.RenderTarget, render the entire game into that off-screen framebuffer, then blit the framebuffer to EGL's default framebuffer (0) immediately before eglSwapBuffers. This reuses the existing OpenTKGraphics, shader manager, vertex buffers, texture caches and render-texture cache without needing access to the internal GPUObjects.RenderTargetDictionary.

Conceptual frame tail:

```csharp
// RenderTexture is the Window.RenderTarget and OpenTKGraphics.CurrentTarget.
graphics.TryGetId(windowRenderTexture, out int framebuffer, out _);
GL.BlitNamedFramebuffer(
    framebuffer, 0,
    0, 0, windowRenderTexture.Width, windowRenderTexture.Height,
    0, 0, surfaceWidth, surfaceHeight,
    ClearBufferMask.ColorBufferBit, BlitFramebufferFilter.Linear);
mobileGlEgl.SwapBuffers(display, windowSurface);
```

The target should be created with the flags required by the game (at least HDR and DepthStencil for parity with OpenTKWindowRenderTarget), and resized when the Android surface dimensions change. This still needs runtime verification: the MobileGL backend must correctly implement every GL4 function the existing caches use, including named framebuffer blits and shader/program operations.

## Render-thread and surface handoff

Use Android SurfaceView callbacks only to publish surface handles and dimensions. A dedicated game/render thread owns EGL and calls Game.Start(); the Window.LoopCycle() method performs the final blit/swap and waits when detached. Surface destruction must synchronously signal that the render thread has detached the old EGL window surface before Android releases it. Keep the same EGL context current against a pbuffer during the gap, then attach the replacement window surface to that context. This avoids relying on the GLSurfaceView callback thread for the engine's blocking loop and can preserve GPU objects across ordinary surface recreation.

All EGL and GL operations must stay on the one owner thread. Do not make the same context current from the Android UI thread. If the EGL context itself is lost, the game cannot assume that all resources can be recreated: texture and vertex-buffer CPU copies may already have been discarded. Context-loss recovery remains a separate gate; process restart is the safe initial fallback.