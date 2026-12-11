#pragma once

#include "backend/opengl.h"
#include "backend/openxr.h"
#include <cstdint>

namespace vapor
{
    namespace windows
    {
        class WindowRenderer
        {
            public:
                WindowRenderer();
                ~WindowRenderer();

                void renderFlat(OpenGL::Texture* texture, const float (&textureBounds)[4], const float (&headPoseMatrix)[3][4], const OpenXR::View& view, float widthInMeters, float aspectRatio, const float (&transformMatrix)[3][4], float alpha, bool cursorVisible = false, float cursorU = 0.0f, float cursorV = 0.0f, bool cursorPressed = false);
                void renderLaserBeam(const float (&headPoseMatrix)[3][4], const OpenXR::View& view, const float (&startPos)[3], const float (&endPos)[3], bool hitting, bool pressed);
                //void renderCurved();

            private:
                OpenGL::ShaderProgram* flatShaderProgram;
                OpenGL::AttributeBuffer* flatVertices;
                OpenGL::AttributeBuffer* flatIndices;
                OpenGL::VertexAttributeArray* flatVAO;

                OpenGL::ShaderProgram* laserShaderProgram;
                OpenGL::AttributeBuffer* laserVertices;
                OpenGL::AttributeBuffer* laserIndices;
                OpenGL::VertexAttributeArray* laserVAO;

                OpenGL::AttributeBuffer* curvedVertices;
                OpenGL::AttributeBuffer* curvedIndices;
                OpenGL::VertexAttributeArray* curvedVAO;
        };
    }
}
