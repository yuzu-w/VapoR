#pragma once

#include <string>
#include <deque>

#include "transform.h"
#include "window_renderer.h"
#include "backend/pose_set.h"
#include "backend/openxr.h"
#include "openvr/types_event.h"
#include "openvr/types_overlay.h"

#include "backend/image_capture/image_capture_buffer_manager.h"
#include "backend/opengl.h"
#include <mutex>

namespace vapor
{
    namespace windows
    {
        class WindowManager;

        class Window
        {
            friend class WindowManager;

            public:
                Window();
                ~Window();

                //

                void render(WindowRenderer* windowRenderer, const PoseSet& headPose, const OpenXR::View& view);

                //

                void clearImage();
                image_capture::ImageCaptureBufferManager<int>& getImageCaptureBuffer();
                void activateGpuImage();
                void submitCpuImage(void* buffer, int width, int height, int depth);

                bool getTextureSize(uint32_t* width, uint32_t* height);
                float getAspectRatio();
                bool intersectRay(const float (&origin)[3], const float (&direction)[3],
                                  float* outDistance, float* outU, float* outV,
                                  float (*outHitPoint)[3] = nullptr, float (*outNormal)[3] = nullptr);

                void pushOverlayEvent(const openvr::Event_0_9_15& event);
                bool pollOverlayEvent(openvr::Event_0_9_15* event, uint32_t bufferSize);

                //

                std::string title;

                bool visible = false;
                bool dashboard = false;
                uint32_t sortOrder = 0;

                float alpha = 1.0f;

                float texelAspectRatio = 1.0f;
                float widthInMeters = 1.0f;
                // TODO: curvature properties

                float textureBounds[4] = {0.0f, 0.0f, 1.0f, 1.0f};

                Transform* transform = nullptr;

                uint32_t overlayFlags = 0;
                openvr::OverlayInputMethod inputMethod = openvr::OverlayInputMethod::OVERLAY_INPUT_METHOD_NONE;
                float mouseScaleX = 1.0f;
                float mouseScaleY = 1.0f;

                bool cursorVisible = false;
                float cursorU = 0.0f;
                float cursorV = 0.0f;
                bool cursorPressed = false;

                //

                inline void lock()
                {
                    mutex.lock();
                }

                inline void unlock()
                {
                    mutex.unlock();
                }

            private:
                bool hasGpuImage = false;
                bool hasCpuImage = false;
                bool hasCpuImageChanged = false;
                image_capture::ImageCaptureBufferManager<int> imageCaptureBuffer;
                void* cpuImageBuffer = nullptr;
                int cpuImageWidth = 0;
                int cpuImageHeight = 0;
                int cpuImageDepth = 0;
                int cpuImageBufferSize = 0;
                uint32_t lastTextureWidth = 0;
                uint32_t lastTextureHeight = 0;
                float lastAspectRatio = 1.0f;
                OpenGL::Texture* internalTexture = nullptr;
                OpenGL::Texture* externalTextures[2] = {nullptr, nullptr};
                OpenGL::ExternalMemory* externalMemory[2] = {nullptr, nullptr};

                std::deque<openvr::Event_0_9_15> eventQueue;

                std::recursive_mutex mutex;
        };
    }
}
