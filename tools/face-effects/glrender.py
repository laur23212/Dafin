"""Offscreen GLSL 330 renderer for Dafin effect shaders (Mesa llvmpipe through EGL, via ctypes).

render(frag_source_or_path, rgb_uint8, uniforms) -> rgb_uint8
The source image row 0 is v_texCoord.y == 0, the same top-down convention the face anchors use.
"""
import ctypes as C
import os
import numpy as np

os.environ.setdefault("EGL_PLATFORM", "surfaceless")
egl = C.CDLL("libEGL.so.1")
gl = C.CDLL("libGL.so.1")

EGL_DEFAULT_DISPLAY = C.c_void_p(0)
EGL_NONE = 0x3038
EGL_OPENGL_API = 0x30A2
EGL_SURFACE_TYPE = 0x3033
EGL_PBUFFER_BIT = 0x0001
EGL_RENDERABLE_TYPE = 0x3040
EGL_OPENGL_BIT = 0x0008
EGL_CONTEXT_MAJOR_VERSION = 0x3098
EGL_CONTEXT_MINOR_VERSION = 0x30FB
EGL_CONTEXT_OPENGL_PROFILE_MASK = 0x30FD
EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT = 0x1
EGL_PLATFORM_SURFACELESS_MESA = 0x31DD

egl.eglGetProcAddress.restype = C.c_void_p
egl.eglGetProcAddress.argtypes = [C.c_char_p]
egl.eglGetPlatformDisplay.restype = C.c_void_p
egl.eglGetPlatformDisplay.argtypes = [C.c_uint, C.c_void_p, C.c_void_p]
egl.eglInitialize.argtypes = [C.c_void_p, C.c_void_p, C.c_void_p]
egl.eglChooseConfig.argtypes = [C.c_void_p, C.c_void_p, C.c_void_p, C.c_int, C.c_void_p]
egl.eglCreateContext.restype = C.c_void_p
egl.eglCreateContext.argtypes = [C.c_void_p, C.c_void_p, C.c_void_p, C.c_void_p]
egl.eglMakeCurrent.argtypes = [C.c_void_p, C.c_void_p, C.c_void_p, C.c_void_p]

dpy = egl.eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, None, None)
assert dpy, "no EGL display"
major, minor = C.c_int(), C.c_int()
assert egl.eglInitialize(dpy, C.byref(major), C.byref(minor))
egl.eglBindAPI(EGL_OPENGL_API)
cfg_attr = (C.c_int * 5)(EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT, EGL_NONE, 0, 0)
cfg = C.c_void_p()
n = C.c_int()
if not (egl.eglChooseConfig(dpy, cfg_attr, C.byref(cfg), 1, C.byref(n)) and n.value):
    cfg = C.c_void_p(0)  # EGL_KHR_no_config_context: surfaceless Mesa offers no configs
ctx_attr = (C.c_int * 7)(EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 3,
                         EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT, EGL_NONE)
ctx = egl.eglCreateContext(dpy, cfg, None, ctx_attr)
assert ctx, "no GL 3.3 core context"
assert egl.eglMakeCurrent(dpy, None, None, ctx)


def fn(name, restype, *args):
    p = egl.eglGetProcAddress(name.encode())
    assert p, name
    return C.CFUNCTYPE(restype, *args)(p)


V, U, I, F, P = None, C.c_uint, C.c_int, C.c_float, C.c_void_p
glCreateShader = fn("glCreateShader", U, U)
glShaderSource = fn("glShaderSource", V, U, I, C.POINTER(C.c_char_p), P)
glCompileShader = fn("glCompileShader", V, U)
glGetShaderiv = fn("glGetShaderiv", V, U, U, C.POINTER(I))
glGetShaderInfoLog = fn("glGetShaderInfoLog", V, U, I, P, C.c_char_p)
glCreateProgram = fn("glCreateProgram", U)
glAttachShader = fn("glAttachShader", V, U, U)
glLinkProgram = fn("glLinkProgram", V, U)
glGetProgramiv = fn("glGetProgramiv", V, U, U, C.POINTER(I))
glGetProgramInfoLog = fn("glGetProgramInfoLog", V, U, I, P, C.c_char_p)
glUseProgram = fn("glUseProgram", V, U)
glDeleteProgram = fn("glDeleteProgram", V, U)
glGetUniformLocation = fn("glGetUniformLocation", I, U, C.c_char_p)
glUniform1f = fn("glUniform1f", V, I, F)
glUniform2f = fn("glUniform2f", V, I, F, F)
glUniform3f = fn("glUniform3f", V, I, F, F, F)
glUniform4f = fn("glUniform4f", V, I, F, F, F, F)
glUniform1i = fn("glUniform1i", V, I, I)
glUniform2fv = fn("glUniform2fv", V, I, I, C.POINTER(F))
glGenTextures = fn("glGenTextures", V, I, C.POINTER(U))
glBindTexture = fn("glBindTexture", V, U, U)
glTexImage2D = fn("glTexImage2D", V, U, I, I, I, I, I, U, U, P)
glTexParameteri = fn("glTexParameteri", V, U, U, I)
glActiveTexture = fn("glActiveTexture", V, U)
glGenFramebuffers = fn("glGenFramebuffers", V, I, C.POINTER(U))
glBindFramebuffer = fn("glBindFramebuffer", V, U, U)
glFramebufferTexture2D = fn("glFramebufferTexture2D", V, U, U, U, U, I)
glCheckFramebufferStatus = fn("glCheckFramebufferStatus", U, U)
glViewport = fn("glViewport", V, I, I, I, I)
glGenVertexArrays = fn("glGenVertexArrays", V, I, C.POINTER(U))
glBindVertexArray = fn("glBindVertexArray", V, U)
glDrawArrays = fn("glDrawArrays", V, U, I, I)
glReadPixels = fn("glReadPixels", V, I, I, I, I, U, U, P)
glPixelStorei = fn("glPixelStorei", V, U, I)
glDeleteTextures = fn("glDeleteTextures", V, I, C.POINTER(U))
glDeleteFramebuffers = fn("glDeleteFramebuffers", V, I, C.POINTER(U))
glGetError = fn("glGetError", U)

GL_FRAGMENT_SHADER, GL_VERTEX_SHADER = 0x8B30, 0x8B31
GL_COMPILE_STATUS, GL_LINK_STATUS = 0x8B81, 0x8B82
GL_TEXTURE_2D, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE = 0x0DE1, 0x8058, 0x1908, 0x1401
GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER, GL_LINEAR = 0x2801, 0x2800, 0x2601
GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE = 0x2802, 0x2803, 0x812F
GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0 = 0x8D40, 0x8CE0
GL_TRIANGLE_STRIP, GL_TEXTURE0 = 0x0005, 0x84C0

VERT = b"""#version 330 core
out vec2 v_texCoord;
void main() {
    vec2 p = vec2((gl_VertexID & 1) != 0 ? 1.0 : -1.0, (gl_VertexID & 2) != 0 ? 1.0 : -1.0);
    v_texCoord = p * 0.5 + 0.5;
    gl_Position = vec4(p, 0.0, 1.0);
}
"""


class ShaderError(Exception):
    pass


def _compile(kind, src):
    s = glCreateShader(kind)
    arr = (C.c_char_p * 1)(src)
    glShaderSource(s, 1, arr, None)
    glCompileShader(s)
    ok = I()
    glGetShaderiv(s, GL_COMPILE_STATUS, C.byref(ok))
    if not ok.value:
        buf = C.create_string_buffer(8192)
        glGetShaderInfoLog(s, 8192, None, buf)
        raise ShaderError(buf.value.decode())
    return s


_vao = U()
glGenVertexArrays(1, C.byref(_vao))
_cache = {}


def program(frag_src):
    if frag_src in _cache:
        return _cache[frag_src]
    p = glCreateProgram()
    glAttachShader(p, _compile(GL_VERTEX_SHADER, VERT))
    glAttachShader(p, _compile(GL_FRAGMENT_SHADER, frag_src))
    glLinkProgram(p)
    ok = I()
    glGetProgramiv(p, GL_LINK_STATUS, C.byref(ok))
    if not ok.value:
        buf = C.create_string_buffer(8192)
        glGetProgramInfoLog(p, 8192, None, buf)
        raise ShaderError(buf.value.decode())
    _cache[frag_src] = p
    return p


def _tex(img):
    h, w = img.shape[:2]
    rgba = np.ascontiguousarray(np.dstack([img, np.full((h, w), 255, np.uint8)]) if img.shape[2] == 3 else img)
    t = U()
    glGenTextures(1, C.byref(t))
    glBindTexture(GL_TEXTURE_2D, t)
    glPixelStorei(0x0CF5, 1)
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.ctypes.data)
    for k, v in ((GL_TEXTURE_MIN_FILTER, GL_LINEAR), (GL_TEXTURE_MAG_FILTER, GL_LINEAR),
                 (GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE), (GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE)):
        glTexParameteri(GL_TEXTURE_2D, k, v)
    return t


def render(frag, img, uniforms=None, out_size=None):
    if isinstance(frag, str) and os.path.exists(frag):
        frag = open(frag, "rb").read()
    elif isinstance(frag, str):
        frag = frag.encode()
    p = program(frag)
    h, w = img.shape[:2]
    ow, oh = out_size or (w, h)
    src = _tex(img)
    dst = _tex(np.zeros((oh, ow, 4), np.uint8))
    fbo = U()
    glGenFramebuffers(1, C.byref(fbo))
    glBindFramebuffer(GL_FRAMEBUFFER, fbo)
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, dst, 0)
    assert glCheckFramebufferStatus(GL_FRAMEBUFFER) == 0x8CD5
    glViewport(0, 0, ow, oh)
    glUseProgram(p)
    glActiveTexture(GL_TEXTURE0)
    glBindTexture(GL_TEXTURE_2D, src)
    u = {"u_currentTexture": ("i", 0), "u_resolution": (float(ow), float(oh)), "u_time": 0.0}
    u.update(uniforms or {})
    for name, val in u.items():
        loc = glGetUniformLocation(p, name.encode())
        if loc < 0:
            continue
        if isinstance(val, tuple) and len(val) == 2 and val[0] == "i":
            glUniform1i(loc, val[1])
        elif isinstance(val, (int, float, bool, np.floating)):
            glUniform1f(loc, float(val))
        elif isinstance(val, list):
            flat = (F * (2 * len(val)))(*[c for pt in val for c in pt])
            glUniform2fv(loc, len(val), flat)
        elif len(val) == 2:
            glUniform2f(loc, *map(float, val))
        elif len(val) == 3:
            glUniform3f(loc, *map(float, val))
        elif len(val) == 4:
            glUniform4f(loc, *map(float, val))
    glBindVertexArray(_vao)
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4)
    out = np.zeros((oh, ow, 4), np.uint8)
    glReadPixels(0, 0, ow, oh, GL_RGBA, GL_UNSIGNED_BYTE, out.ctypes.data)
    glBindFramebuffer(GL_FRAMEBUFFER, 0)
    glDeleteFramebuffers(1, C.byref(fbo))
    glDeleteTextures(1, C.byref(src))
    glDeleteTextures(1, C.byref(dst))
    err = glGetError()
    assert err == 0, hex(err)
    return out[:, :, :3]
