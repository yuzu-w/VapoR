#include "window_renderer.h"

#include "utils/matrix.h"
#include <cmath>
#include <cstring>

using namespace vapor::windows;

WindowRenderer::WindowRenderer()
{
    this->flatShaderProgram = new OpenGL::ShaderProgram(
        "#version 300 es\n"
        "precision highp float;\n"
        "layout(location = 0) in vec2 a_position;\n"
        "layout(location = 1) in vec2 a_uv;\n"
        "uniform mat4 u_projection;\n"
        "uniform mat4 u_eye;\n"
        "uniform mat4 u_head;\n"
        "uniform mat4 u_transform;\n"
        "uniform float u_width;\n"
        "uniform float u_ratio;\n"
        "out vec2 v_uv;\n"
        "void main() {\n"
        "    gl_Position = transpose(u_projection) * vec4((inverse(transpose(u_eye)) * vec4((inverse(transpose(u_head)) * vec4(((transpose(u_transform)) * vec4(vec2(a_position.x, a_position.y * u_ratio) * u_width, 0.0, 1.0)).xyz, 1.0)).xyz, 1.0)).xyz, 1.0);\n"
        "    v_uv = a_uv;\n"
        "}",
        "#version 300 es\n"
        "precision highp float;\n"
        "uniform sampler2D u_texture;\n"
        "uniform vec4 u_texture_bounds;\n"
        "uniform float u_alpha;\n"
        "uniform int u_cursor_visible;\n"
        "uniform vec2 u_cursor_uv;\n"
        "uniform float u_cursor_pressed;\n"
        "uniform float u_aspect;\n"
        "in vec2 v_uv;\n"
        "layout(location = 0) out vec4 f_color;\n"
        "void main() {\n"
        "   f_color = texture(u_texture, v_uv * (u_texture_bounds.zw - u_texture_bounds.xy) + u_texture_bounds.xy);\n"
        "   f_color.a *= u_alpha;\n"
        "   if (u_cursor_visible != 0) {\n"
        "       vec2 d = (v_uv - u_cursor_uv) * vec2(1.0, u_aspect);\n"
        "       float dist = length(d);\n"
        "       float outerR = mix(0.013, 0.010, u_cursor_pressed);\n"
        "       float innerR = outerR * 0.62;\n"
        "       if (dist < outerR) {\n"
        "           float edge = smoothstep(outerR, outerR - 0.002, dist);\n"
        "           vec3 ringCol = vec3(0.05, 0.05, 0.08);\n"
        "           vec3 fillCol = mix(vec3(0.25, 0.92, 1.0), vec3(1.0, 0.55, 0.15), u_cursor_pressed);\n"
        "           vec3 col = mix(ringCol, fillCol, smoothstep(innerR + 0.002, innerR - 0.001, dist));\n"
        "           f_color = vec4(mix(f_color.rgb, col, edge), max(f_color.a, edge));\n"
        "       }\n"
        "   }\n"
        "}"
    );
    float flatVerticesData[] = {
        -0.5f, -0.5f, 0.0f, 0.0f,
        0.5f, -0.5f, 1.0f, 0.0f,
        0.5f, 0.5f, 1.0f, 1.0f,
        -0.5f, 0.5f, 0.0f, 1.0f
    };
    this->flatVertices = new OpenGL::AttributeBuffer();
    this->flatVertices->data(sizeof(flatVerticesData), flatVerticesData);
    uint32_t flatIndicesData[] = {0, 1, 2, 0, 2, 3};
    this->flatIndices = new OpenGL::AttributeBuffer();
    this->flatIndices->data(sizeof(flatIndicesData), flatIndicesData);
    this->flatVAO = new OpenGL::VertexAttributeArray();
    this->flatVAO->attributePointer(0, 2, *this->flatVertices, sizeof(float) * 4, sizeof(float) * 0);
    this->flatVAO->attributePointer(1, 2, *this->flatVertices, sizeof(float) * 4, sizeof(float) * 2);
    this->flatVAO->elementArrayBuffer(*this->flatIndices);

    this->laserShaderProgram = new OpenGL::ShaderProgram(
        "#version 300 es\n"
        "precision highp float;\n"
        "layout(location = 0) in vec3 a_position;\n"
        "uniform mat4 u_projection;\n"
        "uniform mat4 u_eye;\n"
        "uniform mat4 u_head;\n"
        "void main() {\n"
        "    gl_Position = transpose(u_projection) * vec4((inverse(transpose(u_eye)) * vec4((inverse(transpose(u_head)) * vec4(a_position, 1.0)).xyz, 1.0)).xyz, 1.0);\n"
        "}",
        "#version 300 es\n"
        "precision highp float;\n"
        "uniform vec4 u_color;\n"
        "layout(location = 0) out vec4 f_color;\n"
        "void main() {\n"
        "    f_color = u_color;\n"
        "}"
    );
    this->laserVertices = new OpenGL::AttributeBuffer();
    float initialLaserVertices[24] = {};
    this->laserVertices->data(sizeof(initialLaserVertices), initialLaserVertices);
    uint32_t laserIndicesData[] = {
        0, 1, 2, 0, 2, 3,
        4, 5, 6, 4, 6, 7
    };
    this->laserIndices = new OpenGL::AttributeBuffer();
    this->laserIndices->data(sizeof(laserIndicesData), laserIndicesData);
    this->laserVAO = new OpenGL::VertexAttributeArray();
    this->laserVAO->attributePointer(0, 3, *this->laserVertices, sizeof(float) * 3, 0);
    this->laserVAO->elementArrayBuffer(*this->laserIndices);

    /*this->curvedVertices = new OpenGL::AttributeBuffer();
    this->curvedIndices = new OpenGL::AttributeBuffer();
    this->curvedVAO = new OpenGL::VertexAttributeArray();
    this->curvedVAO->attributePointer(0, 3, *this->curvedVertices, sizeof(float) * 5, sizeof(float) * 0);
    this->curvedVAO->attributePointer(1, 2, *this->curvedVertices, sizeof(float) * 5, sizeof(float) * 3);
    this->curvedVAO->elementArrayBuffer(*this->curvedIndices);*/
}

WindowRenderer::~WindowRenderer()
{
    delete this->flatShaderProgram;
    delete this->flatVAO;
    delete this->flatVertices;
    delete this->flatIndices;

    delete this->laserShaderProgram;
    delete this->laserVAO;
    delete this->laserVertices;
    delete this->laserIndices;

    /*delete this->curvedShaderProgram;
    delete this->curvedVAO;
    delete this->curvedVertices;
    delete this->curvedIndices;*/
}

void WindowRenderer::renderFlat(OpenGL::Texture* texture, const float (&textureBounds)[4], const float (&headPoseMatrix)[3][4], const OpenXR::View& view, float widthInMeters, float aspectRatio, const float (&transformMatrix)[3][4], float alpha, bool cursorVisible, float cursorU, float cursorV, bool cursorPressed)
{
    float eyeMatrix[4][4];
    float projectionMatrix[4][4];
    utils::poseToMatrix(view.pose, (float (*)[3][4]) &eyeMatrix);
    eyeMatrix[3][0] = 0.0f; eyeMatrix[3][1] = 0.0f; eyeMatrix[3][2] = 0.0f; eyeMatrix[3][3] = 1.0f;
    utils::getProjectionMatrix(view.fov, 0.01f, 100.0f, &projectionMatrix, nullptr, nullptr, nullptr, nullptr);
    float headPoseMatrix4[4][4];
    std::memcpy(headPoseMatrix4, headPoseMatrix, sizeof(float) * 12);
    headPoseMatrix4[3][0] = 0.0f; headPoseMatrix4[3][1] = 0.0f; headPoseMatrix4[3][2] = 0.0f; headPoseMatrix4[3][3] = 1.0f;
    float transformMatrix4[4][4];
    std::memcpy(transformMatrix4, transformMatrix, sizeof(float) * 12);
    transformMatrix4[3][0] = 0.0f; transformMatrix4[3][1] = 0.0f; transformMatrix4[3][2] = 0.0f; transformMatrix4[3][3] = 1.0f;

    this->flatShaderProgram->bindUniform("u_projection", projectionMatrix);
    this->flatShaderProgram->bindUniform("u_eye", eyeMatrix);
    this->flatShaderProgram->bindUniform("u_head", headPoseMatrix4);
    this->flatShaderProgram->bindUniform("u_transform", transformMatrix4);
    this->flatShaderProgram->bindUniform("u_width", widthInMeters);
    this->flatShaderProgram->bindUniform("u_ratio", aspectRatio);
    this->flatShaderProgram->bindUniform("u_texture", 0);
    this->flatShaderProgram->bindUniform("u_texture_bounds", textureBounds);
    this->flatShaderProgram->bindUniform("u_alpha", alpha);
    this->flatShaderProgram->bindUniform("u_cursor_visible", (int32_t) (cursorVisible ? 1 : 0));
    this->flatShaderProgram->bindUniform("u_cursor_uv", cursorU, cursorV);
    this->flatShaderProgram->bindUniform("u_cursor_pressed", cursorPressed ? 1.0f : 0.0f);
    this->flatShaderProgram->bindUniform("u_aspect", aspectRatio);

    glBindVertexArray(this->flatVAO->id);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture->id);
    glEnable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    this->flatShaderProgram->draw(6);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void WindowRenderer::renderLaserBeam(const float (&headPoseMatrix)[3][4], const OpenXR::View& view, const float (&startPos)[3], const float (&endPos)[3], bool hitting, bool pressed)
{
    float dx = endPos[0] - startPos[0];
    float dy = endPos[1] - startPos[1];
    float dz = endPos[2] - startPos[2];
    float len = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (len < 1e-4f)
    {
        return;
    }
    dx /= len; dy /= len; dz /= len;

    // Build two orthogonal axes perpendicular to ray direction for a crossed ribbon beam
    float refX = (std::abs(dy) < 0.9f) ? 0.0f : 1.0f;
    float refY = (std::abs(dy) < 0.9f) ? 1.0f : 0.0f;
    float refZ = 0.0f;

    float ux = dy * refZ - dz * refY;
    float uy = dz * refX - dx * refZ;
    float uz = dx * refY - dy * refX;
    float uLen = std::sqrt(ux * ux + uy * uy + uz * uz);
    if (uLen < 1e-6f)
    {
        return;
    }
    ux /= uLen; uy /= uLen; uz /= uLen;

    float vx = dy * uz - dz * uy;
    float vy = dz * ux - dx * uz;
    float vz = dx * uy - dy * ux;

    float halfWidth = hitting ? 0.0022f : 0.0016f;
    float uxw = ux * halfWidth, uyw = uy * halfWidth, uzw = uz * halfWidth;
    float vxw = vx * halfWidth, vyw = vy * halfWidth, vzw = vz * halfWidth;

    float verts[24] = {
        startPos[0] - uxw, startPos[1] - uyw, startPos[2] - uzw,
        startPos[0] + uxw, startPos[1] + uyw, startPos[2] + uzw,
        endPos[0]   + uxw, endPos[1]   + uyw, endPos[2]   + uzw,
        endPos[0]   - uxw, endPos[1]   - uyw, endPos[2]   - uzw,

        startPos[0] - vxw, startPos[1] - vyw, startPos[2] - vzw,
        startPos[0] + vxw, startPos[1] + vyw, startPos[2] + vzw,
        endPos[0]   + vxw, endPos[1]   + vyw, endPos[2]   + vzw,
        endPos[0]   - vxw, endPos[1]   - vyw, endPos[2]   - vzw,
    };
    this->laserVertices->data(sizeof(verts), verts);

    float eyeMatrix[4][4];
    float projectionMatrix[4][4];
    utils::poseToMatrix(view.pose, (float (*)[3][4]) &eyeMatrix);
    eyeMatrix[3][0] = 0.0f; eyeMatrix[3][1] = 0.0f; eyeMatrix[3][2] = 0.0f; eyeMatrix[3][3] = 1.0f;
    utils::getProjectionMatrix(view.fov, 0.01f, 100.0f, &projectionMatrix, nullptr, nullptr, nullptr, nullptr);
    float headPoseMatrix4[4][4];
    std::memcpy(headPoseMatrix4, headPoseMatrix, sizeof(float) * 12);
    headPoseMatrix4[3][0] = 0.0f; headPoseMatrix4[3][1] = 0.0f; headPoseMatrix4[3][2] = 0.0f; headPoseMatrix4[3][3] = 1.0f;

    float color[4];
    if (pressed)
    {
        color[0] = 1.0f; color[1] = 0.58f; color[2] = 0.18f; color[3] = 0.90f;
    }
    else if (hitting)
    {
        color[0] = 0.25f; color[1] = 0.92f; color[2] = 1.0f; color[3] = 0.85f;
    }
    else
    {
        color[0] = 0.65f; color[1] = 0.85f; color[2] = 1.0f; color[3] = 0.40f;
    }

    this->laserShaderProgram->bindUniform("u_projection", projectionMatrix);
    this->laserShaderProgram->bindUniform("u_eye", eyeMatrix);
    this->laserShaderProgram->bindUniform("u_head", headPoseMatrix4);
    this->laserShaderProgram->bindUniform("u_color", color);

    glBindVertexArray(this->laserVAO->id);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    this->laserShaderProgram->draw(12);
    glDisable(GL_BLEND);
    glBindVertexArray(0);
}

/*void WindowRenderer::renderCurved()
{
    // TODO
}*/
