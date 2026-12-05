#include <jni.h>
#include <android/native_window_jni.h>
#include <android/log.h>
#include <EGL/egl.h>
#include <dlfcn.h>
#include <string>

#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "MIR-EGL", __VA_ARGS__)

extern "C" JNIEXPORT jstring JNICALL
Java_com_studiominus_mirsmoke_MainActivity_renderOneFrame(JNIEnv* env, jclass, jobject surface) {
    void* library = dlopen("libMobileGL.so", RTLD_NOW | RTLD_LOCAL);
    if (!library) {
        const char* error = dlerror();
        return env->NewStringUTF(error ? error : "Could not load MobileGL");
    }

    auto getDisplay = reinterpret_cast<PFNEGLGETDISPLAYPROC>(dlsym(library, "eglGetDisplay"));
    auto initialize = reinterpret_cast<PFNEGLINITIALIZEPROC>(dlsym(library, "eglInitialize"));
    auto chooseConfig = reinterpret_cast<PFNEGLCHOOSECONFIGPROC>(dlsym(library, "eglChooseConfig"));
    auto bindAPI = reinterpret_cast<PFNEGLBINDAPIPROC>(dlsym(library, "eglBindAPI"));
    auto createContext = reinterpret_cast<PFNEGLCREATECONTEXTPROC>(dlsym(library, "eglCreateContext"));
    auto createSurface = reinterpret_cast<PFNEGLCREATEWINDOWSURFACEPROC>(dlsym(library, "eglCreateWindowSurface"));
    auto makeCurrent = reinterpret_cast<PFNEGLMAKECURRENTPROC>(dlsym(library, "eglMakeCurrent"));
    auto swapBuffers = reinterpret_cast<PFNEGLSWAPBUFFERSPROC>(dlsym(library, "eglSwapBuffers"));
    auto getProc = reinterpret_cast<PFNEGLGETPROCADDRESSPROC>(dlsym(library, "eglGetProcAddress"));

    if (!getDisplay || !initialize || !chooseConfig || !bindAPI || !createContext ||
        !createSurface || !makeCurrent || !swapBuffers || !getProc) {
        dlclose(library);
        return env->NewStringUTF("MobileGL EGL exports are incomplete");
    }

    ANativeWindow* nativeWindow = ANativeWindow_fromSurface(env, surface);
    if (!nativeWindow) {
        dlclose(library);
        return env->NewStringUTF("Android did not provide a native window");
    }

    EGLDisplay display = getDisplay(EGL_DEFAULT_DISPLAY);
    EGLint major = 0, minor = 0;
    if (display == EGL_NO_DISPLAY || !initialize(display, &major, &minor)) {
        ANativeWindow_release(nativeWindow);
        dlclose(library);
        return env->NewStringUTF("MobileGL eglInitialize failed");
    }

    const EGLint configAttributes[] = {
        EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
        EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT,
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
        EGL_NONE
    };
    EGLConfig config = nullptr;
    EGLint count = 0;
    if (!chooseConfig(display, configAttributes, &config, 1, &count) || count < 1 ||
        !bindAPI(EGL_OPENGL_API)) {
        ANativeWindow_release(nativeWindow);
        dlclose(library);
        return env->NewStringUTF("MobileGL could not choose an OpenGL EGL config");
    }

    const EGLint contextAttributes[] = { EGL_NONE };
    EGLContext context = createContext(display, config, EGL_NO_CONTEXT, contextAttributes);
    EGLSurface eglSurface = createSurface(display, config, nativeWindow, nullptr);
    if (context == EGL_NO_CONTEXT || eglSurface == EGL_NO_SURFACE ||
        !makeCurrent(display, eglSurface, eglSurface, context)) {
        ANativeWindow_release(nativeWindow);
        dlclose(library);
        return env->NewStringUTF("MobileGL could not create or activate EGL context");
    }

    using ClearColor = void (*)(float, float, float, float);
    using Clear = void (*)(unsigned int);
    auto clearColor = reinterpret_cast<ClearColor>(getProc("glClearColor"));
    auto clear = reinterpret_cast<Clear>(getProc("glClear"));
    if (!clearColor || !clear) {
        ANativeWindow_release(nativeWindow);
        dlclose(library);
        return env->NewStringUTF("MobileGL did not expose required GL entry points");
    }

    clearColor(0.65f, 0.04f, 0.04f, 1.0f);
    clear(0x00004000u);
    const bool presented = swapBuffers(display, eglSurface) == EGL_TRUE;

    // Keep the context and library alive until process exit in this first smoke test.
    ANativeWindow_release(nativeWindow);
    return env->NewStringUTF(presented ? "MobileGL EGL + OpenGL frame presented successfully"
                                       : "OpenGL rendered, but eglSwapBuffers failed");
}
