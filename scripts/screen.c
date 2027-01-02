// A screen with nobody before it, for scripts/drive: preloaded into a program of Qt's `eglfs`, it gives it a surface in memory (EGL's
// pbuffer) in place of a window, shows a picture at each beat of 60 a second as a display does, and counts what is asked of OpenGL.
//   SCREEN=1280x400        its size
//   SCREEN_COUNT=FROM,TO   counted between these seconds after the first picture (3,63), and said on the error output
#define _GNU_SOURCE
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static double now(clockid_t which) { struct timespec t; clock_gettime(which, &t); return (double)t.tv_sec + (double)t.tv_nsec / 1e9; }

enum { Draws, Instances, Programs, Textures, TexImages, Renderbuffers, Buffers, BufferParts, Bindings, Clears, Links, Framebuffers, Kinds };
static const char* const Names[Kinds] = {"draws", "of them instanced", "programs used", "textures bound", "textures allocated", "renderbuffers allocated",
    "buffers filled", "buffers changed in part", "uniform blocks bound", "clears", "programs linked", "framebuffers bound"};
static long s_all[Kinds], s_begin[Kinds];

#define REAL(name) static __typeof__(&name) real; if (!real) real = (__typeof__(&name))dlsym(RTLD_NEXT, #name)
void glDrawElements(GLenum a, GLsizei b, GLenum c, const void* d) { REAL(glDrawElements); ++s_all[Draws]; real(a, b, c, d); }
void glDrawArrays(GLenum a, GLint b, GLsizei c) { REAL(glDrawArrays); ++s_all[Draws]; real(a, b, c); }
void glDrawElementsInstanced(GLenum a, GLsizei b, GLenum c, const void* d, GLsizei e) { REAL(glDrawElementsInstanced); ++s_all[Draws]; ++s_all[Instances]; real(a, b, c, d, e); }
void glDrawRangeElements(GLenum a, GLuint s, GLuint e, GLsizei b, GLenum c, const void* d) { REAL(glDrawRangeElements); ++s_all[Draws]; real(a, s, e, b, c, d); }
void glUseProgram(GLuint a) { REAL(glUseProgram); ++s_all[Programs]; real(a); }
void glBindTexture(GLenum a, GLuint b) { REAL(glBindTexture); ++s_all[Textures]; real(a, b); }
void glTexImage2D(GLenum a, GLint b, GLint c, GLsizei d, GLsizei e, GLint f, GLenum g, GLenum h, const void* i) { REAL(glTexImage2D); ++s_all[TexImages]; real(a, b, c, d, e, f, g, h, i); }
void glRenderbufferStorage(GLenum a, GLenum b, GLsizei c, GLsizei d) { REAL(glRenderbufferStorage); ++s_all[Renderbuffers]; real(a, b, c, d); }
void glBufferData(GLenum a, GLsizeiptr b, const void* c, GLenum d) { REAL(glBufferData); ++s_all[Buffers]; real(a, b, c, d); }
void glBufferSubData(GLenum a, GLintptr b, GLsizeiptr c, const void* d) { REAL(glBufferSubData); ++s_all[BufferParts]; real(a, b, c, d); }
void glBindBufferBase(GLenum a, GLuint b, GLuint c) { REAL(glBindBufferBase); ++s_all[Bindings]; real(a, b, c); }
void glBindBufferRange(GLenum a, GLuint b, GLuint c, GLintptr d, GLsizeiptr e) { REAL(glBindBufferRange); ++s_all[Bindings]; real(a, b, c, d, e); }
void glClear(GLbitfield a) { REAL(glClear); ++s_all[Clears]; real(a); }
void glLinkProgram(GLuint a) { REAL(glLinkProgram); ++s_all[Links]; real(a); }
void glBindFramebuffer(GLenum a, GLuint b) { REAL(glBindFramebuffer); ++s_all[Framebuffers]; real(a, b); }

__eglMustCastToProperFunctionPointerType eglGetProcAddress(const char* name) {
    static const struct { const char* name; void* ours; } Ours[] = {
#define OURS(f) {#f, (void*)f}
        OURS(glDrawElements), OURS(glDrawArrays), OURS(glDrawElementsInstanced), OURS(glDrawRangeElements), OURS(glUseProgram), OURS(glBindTexture), OURS(glTexImage2D), OURS(glRenderbufferStorage),
        OURS(glBufferData), OURS(glBufferSubData), OURS(glBindBufferBase), OURS(glBindBufferRange), OURS(glClear), OURS(glLinkProgram), OURS(glBindFramebuffer)};
    REAL(eglGetProcAddress);
    for (size_t i = 0; i < sizeof Ours / sizeof *Ours; ++i) if (!strcmp(name, Ours[i].name)) return (__eglMustCastToProperFunctionPointerType)Ours[i].ours;
    return real(name);
}

EGLBoolean eglChooseConfig(EGLDisplay display, const EGLint* wanted, EGLConfig* to, EGLint size, EGLint* count) {
    REAL(eglChooseConfig);
    EGLint mine[65]; int n = 0;
    for (; wanted && n < 64 && wanted[n] != EGL_NONE; n += 2) mine[n] = wanted[n], mine[n + 1] = wanted[n] == EGL_SURFACE_TYPE ? EGL_PBUFFER_BIT : wanted[n + 1];
    mine[n] = EGL_NONE;
    return real(display, mine, to, size, count);
}
EGLSurface eglCreateWindowSurface(EGLDisplay display, EGLConfig config, EGLNativeWindowType window, const EGLint* with) {
    (void)window, (void)with;
    int width = 1280, height = 400;
    if (getenv("SCREEN")) sscanf(getenv("SCREEN"), "%dx%d", &width, &height);
    const EGLint is[] = {EGL_WIDTH, width, EGL_HEIGHT, height, EGL_NONE};
    return eglCreatePbufferSurface(display, config, is);
}

static long s_shown; static double s_last; static int s_state;   // 0: before the counted time, 1: in it, 2: said
__attribute__((destructor)) static void end(void) {             // a program that had nothing to draw never came to the end of it
    if (s_state < 2) fprintf(stderr, "screen: %ld pictures in all, the last %.1f s after the first, and none after it\n", s_shown, s_last);
}

EGLBoolean eglSwapBuffers(EGLDisplay display, EGLSurface surface) {
    REAL(eglSwapBuffers);
    static double first, next, cpu, process, begun; static long frames;
    static double from = 3, to = 63;
    const EGLBoolean is = real(display, surface);
    glFlush();
    // The picture is shown at the display's next beat, and the program waits for it, as it would for a window.
    double t = now(CLOCK_MONOTONIC);
    if (!first) { first = next = t; if (getenv("SCREEN_COUNT")) sscanf(getenv("SCREEN_COUNT"), "%lf,%lf", &from, &to); }
    const double beat = 1.0 / 60;
    const long beats = (long)((t - next) / beat) + 1;
    next += (double)beats * beat;
    const struct timespec until = {(time_t)next, (long)((next - (double)(time_t)next) * 1e9)};
    while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &until, NULL)) {}
    t = s_last = next - first;
    ++s_shown;
    if (s_state == 1) ++frames;
    if (s_state == 0 && t >= from) { s_state = 1; begun = t; memcpy(s_begin, s_all, sizeof s_all); cpu = now(CLOCK_THREAD_CPUTIME_ID); process = now(CLOCK_PROCESS_CPUTIME_ID); }
    if (s_state == 1 && t >= to) {
        s_state = 2;
        const double s = t - begun, mine = now(CLOCK_THREAD_CPUTIME_ID) - cpu, all = now(CLOCK_PROCESS_CPUTIME_ID) - process;
        fprintf(stderr, "screen: %.1f s, %ld pictures (%.1f a second); the drawing thread %.1f %% of a core, %.2f ms a picture; the program %.1f %%\n", s, frames, (double)frames / s, 100 * mine / s,
                1000 * mine / (double)(frames ? frames : 1), 100 * all / s);
        fprintf(stderr, "screen: a second:");
        for (int i = 0; i < Kinds; ++i) fprintf(stderr, " %s %.0f%s", Names[i], (double)(s_all[i] - s_begin[i]) / s, i + 1 < Kinds ? "," : "\n");
        fprintf(stderr, "screen: a picture:");
        for (int i = 0; i < Kinds; ++i) fprintf(stderr, " %s %.1f%s", Names[i], (double)(s_all[i] - s_begin[i]) / (double)(frames ? frames : 1), i + 1 < Kinds ? "," : "\n");
    }
    return is;
}
