// Small helpers for the OpenGL features that raylib does not offer: cube maps, 3D textures, 16-bit targets, read-back.
#pragma once
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#if defined(__APPLE__)
#include <OpenGL/gl3.h>
#else
#include "external/glad.h" // raylib's own OpenGL loader.
#endif

#include "geometry.h"

#include <stdexcept>
#include <string>
#include <unordered_map>

// A shader whose uniforms are set by name. Setting one also makes the shader active.
class GpuShader {
public:
    GpuShader() = default;
    GpuShader(const char* vertex, const char* fragment, const char* name) {
        shader = LoadShaderFromMemory(vertex, fragment);
        if (shader.id == rlGetShaderIdDefault()) throw std::runtime_error(std::string("Could not compile the shader for ") + name);
    }
    ~GpuShader() { if (shader.id) UnloadShader(shader); }
    GpuShader(GpuShader&& other) noexcept { *this = std::move(other); }
    GpuShader& operator=(GpuShader&& other) noexcept { std::swap(shader, other.shader); std::swap(places, other.places); return *this; }

    void use() const { glUseProgram(shader.id); }
    void set(const char* name, float v) const { use(); glUniform1f(at(name), v); }
    void set(const char* name, int v) const { use(); glUniform1i(at(name), v); }
    void set(const char* name, unsigned v) const { use(); glUniform1ui(at(name), v); }
    void set(const char* name, Vector2 v) const { use(); glUniform2f(at(name), v.x, v.y); }
    void set(const char* name, Vector3 v) const { use(); glUniform3f(at(name), v.x, v.y, v.z); }
    void set(const char* name, int x, int y) const { use(); glUniform2i(at(name), x, y); }
    void set(const char* name, const Matrix& m) const { use(); const float16 f = MatrixToFloatV(m); glUniformMatrix4fv(at(name), 1, GL_FALSE, f.v); }
    // A 3x3 matrix with these columns.
    void set(const char* name, Vector3 a, Vector3 b, Vector3 c) const {
        use();
        const float f[9] = {a.x, a.y, a.z, b.x, b.y, b.z, c.x, c.y, c.z};
        glUniformMatrix3fv(at(name), 1, GL_FALSE, f);
    }
    void set(const char* name, const Vector4* v, int count) const { use(); glUniform4fv(at(name), count, &v->x); }
    void set(const char* name, const float* v, int count) const { use(); glUniform1fv(at(name), count, v); }
    // Puts a texture in a slot and tells the shader about it.
    void texture(const char* name, int slot, unsigned id, unsigned target = GL_TEXTURE_2D) const {
        set(name, slot);
        glActiveTexture(GLenum(GL_TEXTURE0 + slot));
        glBindTexture(target, id);
        glActiveTexture(GL_TEXTURE0);
    }
    // Names are written in the code, so their address is enough to know them again. That is much faster than comparing text.
    int at(const char* name) const {
        const auto found = places.find(name);
        if (found != places.end()) return found->second;
        return places[name] = glGetUniformLocation(shader.id, name);
    }

private:
    Shader shader{};
    mutable std::unordered_map<const char*, int> places;
};

// Covers the whole target with one triangle at the far end of the depth range.
inline const char* const FULLSCREEN_VERTEX_SHADER = R"(#version 330
void main() {
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    gl_Position = vec4(p * 2.0 - 1.0, 1.0, 1.0);
}
)";
inline void drawFullscreen() {
    static unsigned empty = 0;
    if (!empty) glGenVertexArrays(1, &empty);
    glBindVertexArray(empty);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
}

// Leaves OpenGL as raylib expects to find it.
inline void restoreRaylibState(int usedSlots = 24) {
    for (int i = usedSlots; i >= 0; --i) {
        glActiveTexture(GLenum(GL_TEXTURE0 + i));
        glBindTexture(GL_TEXTURE_2D, 0);
        glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
        glBindTexture(GL_TEXTURE_3D, 0);
        glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
    }
    glUseProgram(0);
    glBindVertexArray(0);
}

inline unsigned makeTexture2D(int width, int height, int internal, unsigned format, unsigned type, unsigned filter = GL_LINEAR) {
    unsigned id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexImage2D(GL_TEXTURE_2D, 0, internal, width, height, 0, format, type, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, int(filter));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, int(filter));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    return id;
}

inline void drawVertices(const Mesh& mesh, int instances = 0) {
    glBindVertexArray(mesh.vaoId);
    if (instances > 0) {
        if (mesh.indices) glDrawElementsInstanced(GL_TRIANGLES, mesh.triangleCount * 3, GL_UNSIGNED_SHORT, nullptr, instances);
        else glDrawArraysInstanced(GL_TRIANGLES, 0, mesh.vertexCount, instances);
    } else if (mesh.indices) glDrawElements(GL_TRIANGLES, mesh.triangleCount * 3, GL_UNSIGNED_SHORT, nullptr);
    else glDrawArrays(GL_TRIANGLES, 0, mesh.vertexCount);
}
