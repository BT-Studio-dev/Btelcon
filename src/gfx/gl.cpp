#include "falcon/gfx/gl.hpp"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <sstream>
#include <vector>

namespace falcon::gl {

#define FALCON_GL_DEFINE(ret, name, args) PFN_##name name = nullptr;
FALCON_GL_FUNCTIONS(FALCON_GL_DEFINE)
FALCON_GL_OPTIONAL_FUNCTIONS(FALCON_GL_DEFINE)
#undef FALCON_GL_DEFINE

int contextMajor = 0;
int contextMinor = 0;
namespace {
bool gOpenGl31 = false;
bool gGles = false;
void APIENTRY noFragDataLocation(GLuint, GLuint, const GLchar*) {}  // (ES shaders name their output places themselves)
using DepthRangeF = void(APIENTRY*)(float, float);
using QueryUnsigned = void(APIENTRY*)(GLuint, GLenum, GLuint*);
DepthRangeF gDepthRangeF = nullptr;
QueryUnsigned gQueryUnsigned = nullptr;
void APIENTRY esDepthRange(double from, double to) { gDepthRangeF(static_cast<float>(from), static_cast<float>(to)); }
void APIENTRY esQueryObjectiv(GLuint query, GLenum name, GLint* out) {
    GLuint value = 0;
    gQueryUnsigned(query, name, &value);
    *out = static_cast<GLint>(value);
}

// OpenGL ES has some of these under another name only, and no desktop-only one: a driver's answer for those names cannot be trusted.
void useEsNames(std::string& missing) {
    const auto found = [&missing](const char* name) {
        if (const std::size_t at = missing.find(name); at != std::string::npos) missing.erase(at, std::char_traits<char>::length(name));
    };
    gDepthRangeF = reinterpret_cast<DepthRangeF>(glfwGetProcAddress("glDepthRangef"));
    gQueryUnsigned = reinterpret_cast<QueryUnsigned>(glfwGetProcAddress("glGetQueryObjectuiv"));
    if (gDepthRangeF != nullptr) {
        DepthRange = esDepthRange;
        found(" glDepthRange");
    }
    if (gQueryUnsigned != nullptr) {
        GetQueryObjectiv = esQueryObjectiv;
        found(" glGetQueryObjectiv");
    }
    BindFragDataLocation = noFragDataLocation;
    found(" glBindFragDataLocation");
}
}

void load() {
    std::string missing;
#define FALCON_GL_LOAD(ret, name, args)                                                  \
    name = reinterpret_cast<PFN_##name>(glfwGetProcAddress("gl" #name));               \
    if (name == nullptr) missing += " gl" #name;
    FALCON_GL_FUNCTIONS(FALCON_GL_LOAD)
#undef FALCON_GL_LOAD
    if (gGles) useEsNames(missing);
    if (!missing.empty()) {
        throw std::runtime_error("OpenGL 3.1 is required; missing entry points:" + missing);
    }
    // The newer entry points are optional: their absence only means the older way of drawing is used.
#define FALCON_GL_LOAD_OPTIONAL(ret, name, args) name = reinterpret_cast<PFN_##name>(glfwGetProcAddress("gl" #name));
    FALCON_GL_OPTIONAL_FUNCTIONS(FALCON_GL_LOAD_OPTIONAL)
#undef FALCON_GL_LOAD_OPTIONAL
    if (gGles) {  // (not part of ES: see useEsNames)
        MultiDrawElementsIndirect = nullptr;
        MultiDrawElementsBaseVertex = nullptr;
        GetQueryObjectui64v = nullptr;
        GetShadingRateImagePaletteNV = nullptr;
    }
    const char* version = reinterpret_cast<const char*>(GetString(VERSION));
    bool versionRead = false;
    if (version != nullptr && gGles) {
        // GL ES reports "OpenGL ES 3.2", not a leading numeric version. Keep the real
        // 3.2 capabilities instead of treating every ES context as desktop 3.3.
        if (const char* es = std::strstr(version, "ES"); es != nullptr) {
            versionRead = std::sscanf(es + 2, "%d.%d", &contextMajor, &contextMinor) == 2;
        }
    }
    if (!versionRead && version != nullptr) versionRead = std::sscanf(version, "%d.%d", &contextMajor, &contextMinor) == 2;
    if (!versionRead) {
        contextMajor = 3;
        contextMinor = gGles ? 2 : 3;
    }
    if (std::getenv("FALCON_NO_BASEVERTEX") != nullptr) DrawElementsBaseVertex = nullptr;  // (to test the 3.1 fallback on a newer driver)
}

void requestOpenGl31(bool on) { gOpenGl31 = on; }

bool openGl31Mode() { return gOpenGl31; }

void requestGles(bool on) { gGles = on; }

bool glesMode() { return gGles; }

namespace {

std::string adaptShaderToEs(const std::string& source) {
    const std::string header = "#version 320 es\nprecision highp float;\nprecision highp int;\nprecision highp sampler2D;\nprecision highp sampler2DArray;\nprecision highp sampler3D;\n";
    std::size_t lineStart = 0;
    while (lineStart <= source.size()) {
        const std::size_t lineEnd = source.find('\n', lineStart);
        const std::size_t end = lineEnd == std::string::npos ? source.size() : lineEnd;
        const std::size_t first = source.find_first_not_of(" \t\r", lineStart);
        if (first != std::string::npos && first < end && source.compare(first, 8, "#version") == 0 &&
            first + 8 < end && std::isspace(static_cast<unsigned char>(source[first + 8])) != 0) {
            const std::string version = source.substr(first, end - first);
            std::istringstream fields(version.substr(8));
            int number = 0;
            std::string profile;
            const bool parsed = static_cast<bool>(fields >> number >> profile);
            const std::size_t replaceEnd = lineEnd == std::string::npos ? source.size() : lineEnd + 1;
            if (parsed && profile == "es") {
                if (first == 0) return source;  // already an ES shader with its version on line one
                // ES also rejects comments before #version. Keep any leading Vulkan marker or
                // whitespace, but move it after the version line rather than leaving it in front.
                std::string out = source.substr(first, replaceEnd - first);
                if (out.empty() || out.back() != '\n') out += '\n';
                out += source.substr(0, first);
                out += source.substr(replaceEnd);
                return out;
            }
            // The game's Vulkan twin markers are comments before #version on desktop. ES requires
            // the version directive on the first line, so put those comments after the new header.
            std::string out = header;
            out += source.substr(0, first);
            out += source.substr(replaceEnd);
            return out;
        }
        if (lineEnd == std::string::npos) break;
        lineStart = lineEnd + 1;
    }
    return header + source;
}

}  // namespace

void shaderSource(GLuint shader, GLsizei count, const GLchar* const* strings, const GLint* lengths) {
    if (!gGles || count <= 0 || strings == nullptr) {
        ShaderSource(shader, count, strings, lengths);
        return;
    }
    // glShaderSource concatenates its segments. Adapt the combined source once: adapting each
    // segment separately would put a second #version directive in the middle of the shader.
    std::string source;
    for (GLsizei i = 0; i < count; ++i) {
        if (strings[i] == nullptr) continue;
        const GLchar* text = strings[i];
        if (lengths != nullptr && lengths[i] >= 0) source.append(text, static_cast<std::size_t>(lengths[i]));
        else source += text;
    }
    std::string adapted = adaptShaderToEs(source);
    const GLchar* text = adapted.c_str();
    const GLint length = static_cast<GLint>(adapted.size());
    // The driver copies the string during this call; adapted stays alive until it returns.
    ShaderSource(shader, 1, &text, &length);
}

int glslVersion() {
    if (gGles) return 330;  // (no 1.40 rewrite: ES has layout(location = N))
    if (gOpenGl31) return 140;
    static const bool force140 = std::getenv("FALCON_GLSL140") != nullptr;  // (to test the 1.40 shader rewrite on a newer context)
    if (force140) return 140;
    return (contextMajor > 3 || (contextMajor == 3 && contextMinor >= 3)) ? 330 : 140;
}

bool multiDrawIndirectAvailable() {
    if (gOpenGl31) return false;  // (the 3.1 path does not use 4.3 entry points, even where a compatibility driver happens to have them)
    static const bool forcedOff = std::getenv("FALCON_NO_MDI") != nullptr;  // (to compare with the one-call-per-section way of drawing)
    return !forcedOff && MultiDrawElementsIndirect != nullptr && (contextMajor > 4 || (contextMajor == 4 && contextMinor >= 3));
}

bool computeShadersAvailable() {
    if (gOpenGl31) return false;
    static const bool forcedOff = std::getenv("FALCON_NO_COMPUTE") != nullptr;
    return !forcedOff && DispatchCompute != nullptr && (contextMajor > 4 || (contextMajor == 4 && contextMinor >= 3));
}

bool vrsAvailable() {
    if (gOpenGl31) return false;
    static const bool forcedOff = std::getenv("FALCON_NO_VRS") != nullptr;
    // VRS requires GL_EXT_shading_rate_image or GL_NV_shading_rate_image
    // Check for the palette function which is part of the extension
    return !forcedOff && GetShadingRateImagePaletteNV != nullptr &&
           (contextMajor > 4 || (contextMajor == 4 && contextMinor >= 5));
}

}  // namespace falcon::gl
