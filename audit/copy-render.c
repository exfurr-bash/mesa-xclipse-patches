#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
    if (argc != 2) return 8;
    EGLDisplay d = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (!eglInitialize(d, NULL, NULL))
        return 1;

    EGLint attrs[] = {
        EGL_SURFACE_TYPE, EGL_PBUFFER_BIT,
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
        EGL_RED_SIZE, 8,
        EGL_GREEN_SIZE, 8,
        EGL_BLUE_SIZE, 8,
        EGL_NONE
    };

    EGLConfig cfg;
    EGLint n;

    if (!eglChooseConfig(d, attrs, &cfg, 1, &n) || !n)
        return 2;

    EGLint pbuf[] = {
        EGL_WIDTH, 64,
        EGL_HEIGHT, 64,
        EGL_NONE
    };

    EGLint ctx[] = {
        EGL_CONTEXT_CLIENT_VERSION, 2,
        EGL_NONE
    };

    EGLSurface s = eglCreatePbufferSurface(d, cfg, pbuf);
    EGLContext c = eglCreateContext(d, cfg, EGL_NO_CONTEXT, ctx);

    if (!eglMakeCurrent(d, s, s, c))
        return 3;

    const char *renderer = (const char *)glGetString(GL_RENDERER);
#ifdef AUDIT_TITAN
    if (!renderer || !strstr(renderer, "radeonsi") || !strstr(renderer, "titan")) {
        fprintf(stderr, "Unexpected renderer: %s\n", renderer ? renderer : "none");
        return 9;
    }
    printf("OpenGL ES: %s\n", glGetString(GL_VERSION));
#else
    if (!renderer || !strstr(renderer, "softpipe")) return 9;
#endif
    printf("Renderer: %s\n", renderer);

    const char *vs =
        "attribute vec2 pos;"
        "void main(){gl_Position=vec4(pos,0.0,1.0);}";

    const char *fs =
        "precision mediump float;"
        "void main(){"
        "bool left=gl_FragCoord.x<32.0;"
        "bool bottom=gl_FragCoord.y<32.0;"
        "gl_FragColor=bottom?"
        "(left?vec4(1,0,0,1):vec4(0,1,0,1)):"
        "(left?vec4(0,0,1,1):vec4(1,1,0,1));"
        "}";

    GLuint shaders[2] = {
        glCreateShader(GL_VERTEX_SHADER),
        glCreateShader(GL_FRAGMENT_SHADER)
    };

    const char *sources[] = {vs, fs};

    for (int i = 0; i < 2; i++) {
        glShaderSource(shaders[i], 1, &sources[i], NULL);
        glCompileShader(shaders[i]);

        GLint ok;
        glGetShaderiv(shaders[i], GL_COMPILE_STATUS, &ok);

        if (!ok) {
            char log[4096];
            glGetShaderInfoLog(shaders[i], sizeof(log), NULL, log);
            printf("Shader FAIL: %s\n", log);
            return 5;
        }
    }

    puts("Shader compilation: OK");

    GLuint program = glCreateProgram();
    glAttachShader(program, shaders[0]);
    glAttachShader(program, shaders[1]);
    glBindAttribLocation(program, 0, "pos");
    glLinkProgram(program);

    GLint linked;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (!linked) return 6;

    puts("Program linking: OK");

    GLfloat vertices[] = {
        -1.0f, -1.0f,
         3.0f, -1.0f,
        -1.0f,  3.0f
    };

    unsigned char pixels[64 * 64 * 4];
    glViewport(0, 0, 64, 64);
#ifdef AUDIT_TITAN
    // Vary the boundary on each pass to catch stale or misplaced readbacks.
    for (int i = 0; i < 6; ++i) {
        int split = 3 + 11 * i;
        glDisable(GL_SCISSOR_TEST);
        glClearColor(0, 0, 1, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        glEnable(GL_SCISSOR_TEST);
        glScissor(0, 0, split, 64);
        glClearColor(1, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        glReadPixels(0, 0, 64, 64, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        if (glGetError() != GL_NO_ERROR) return 10;
        for (int j = 0; j < 64 * 64; ++j) {
            const unsigned char *p = pixels + j * 4;
            int red = j % 64 < split ? 255 : 0;
            if (p[0] != red || p[1] || p[2] != 255 - red || p[3] != 255)
                return 11;
        }
    }
    glDisable(GL_SCISSOR_TEST);
    puts("PASS: 6 scissor readbacks, 24576 RGBA pixels");
#endif
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glUseProgram(program);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, vertices);
    glEnableVertexAttribArray(0);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glFinish();

    puts("Draw call: OK");

    glReadPixels(0, 0, 64, 64,
                 GL_RGBA, GL_UNSIGNED_BYTE, pixels);

    int ok = glGetError() == GL_NO_ERROR;

    if (ok) {
        FILE *f = fopen(argv[1], "wbx");
        if (!f) return 7;
        ok = fwrite(pixels, 1, sizeof(pixels), f)
             == sizeof(pixels);
        ok = fclose(f) == 0 && ok;
    }

    eglMakeCurrent(d, EGL_NO_SURFACE,
                   EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglDestroyContext(d, c);
    eglDestroySurface(d, s);
    eglTerminate(d);

    puts(ok ? "PASS" : "FAIL");
    return ok ? 0 : 4;
}
