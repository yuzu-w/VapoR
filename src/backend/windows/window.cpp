#include "window.h"

#include "backend/opengl.h"
#include <cstring>
#include <cmath>

using namespace vapor::windows;

Window::Window()
{
    this->transform = new AbsoluteTransform(openvr::TrackingUniverseOrigin::ORIGIN_STANDING, (openvr::Matrix34) {.m = {{1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}}});
}

Window::~Window()
{
    delete this->transform;
    this->transform = nullptr;

    std::free(cpuImageBuffer);
    cpuImageBuffer = nullptr;
    cpuImageBufferSize = 0;

    // TODO: need to queue OpenGL objects to be deleted on render thread (because destructor is typically called from client thread)
}

void Window::render(WindowRenderer* windowRenderer, const PoseSet& headPose, const OpenXR::View& view)
{
    std::unique_lock<std::recursive_mutex> lock(this->mutex);

    if (this->transform == nullptr)
    {
        return;
    }

    OpenGL::Texture* textureForRender = nullptr;
    int textureWidth, textureHeight;
    if (hasCpuImage)
    {
        if (internalTexture == nullptr)
        {
            internalTexture = new OpenGL::Texture();
        }

        if (hasCpuImageChanged)
        {
            internalTexture->image(cpuImageWidth, cpuImageHeight, GL_RGBA, GL_UNSIGNED_BYTE, GL_RGBA, cpuImageBuffer); // TODO: depth/format
            hasCpuImageChanged = false;
            ABORT_ON_OPENGL_ERROR();
        }

        textureForRender = internalTexture;
        textureWidth = cpuImageWidth;
        textureHeight = cpuImageHeight;
    }
    else if (hasGpuImage)
    {
        const image_capture::ImageCaptureBuffer* buffer = imageCaptureBuffer.getCaptureBufferForDisplay();
        if (buffer != nullptr)
        {
            if (imageCaptureBuffer.hasCaptureBufferChanged())
            {
                std::array<OpenGL::ExternalMemory*, 2> externalMemory = buffer->importOpenGLMemory();
                for (int i = 0; i < 2; i++)
                {
                    delete this->externalMemory[i];
                    delete this->externalTextures[i];
                    this->externalMemory[i] = externalMemory[i];
                    this->externalTextures[i] = new OpenGL::Texture();
                    this->externalTextures[i]->attachExternalMemory(buffer->width, buffer->height, GL_RGBA8, *externalMemory[i], 0);
                    ABORT_ON_OPENGL_ERROR();
                }
            }

            textureForRender = this->externalTextures[buffer->getCurrentDisplayBufferIndex()];
            textureWidth = buffer->width;
            textureHeight = buffer->height;
        }
        else
        {
            for (int i = 0; i < 2; i++)
            {
                delete this->externalMemory[i];
                this->externalMemory[i] = nullptr;
            }
            imageCaptureBuffer.hasCaptureBufferChanged(); // to clear flag
        }
    }
    if (textureForRender == nullptr)
    {
        return;
    }

    if (!this->transform->shouldDisplay())
    {
        return;
    }
    const float (&transformMatrix)[3][4] = this->transform->getOverlayToWorldTransformMatrix();
    float headPoseMatrix[3][4];
    this->transform->getHeadPoseToUse(headPose, &headPoseMatrix);

    // TODO: decide between flat and curved rendering (or other render styles? need to check if cursor/dashboard/etc. requires a different render style)
    this->lastTextureWidth = (uint32_t) textureWidth;
    this->lastTextureHeight = (uint32_t) textureHeight;
    float aspectRatio = ((textureHeight * std::abs(textureBounds[3] - textureBounds[1])) / (textureWidth * std::abs(textureBounds[2] - textureBounds[0]))) / this->texelAspectRatio;
    this->lastAspectRatio = aspectRatio;
    bool drawCursor = this->cursorVisible && ((this->overlayFlags & openvr::OverlayFlags::OVERLAY_FLAG_HIDE_LASER_INTERSECTION) == 0);
    windowRenderer->renderFlat(textureForRender, textureBounds, headPoseMatrix, view, this->widthInMeters, aspectRatio, transformMatrix, alpha, drawCursor, this->cursorU, this->cursorV, this->cursorPressed);
}

bool Window::getTextureSize(uint32_t* width, uint32_t* height)
{
    std::unique_lock<std::recursive_mutex> lock(this->mutex);
    if (hasCpuImage && cpuImageWidth > 0 && cpuImageHeight > 0)
    {
        if (width) *width = (uint32_t) cpuImageWidth;
        if (height) *height = (uint32_t) cpuImageHeight;
        return true;
    }
    if (hasGpuImage)
    {
        const image_capture::ImageCaptureBuffer* buffer = imageCaptureBuffer.getCaptureBufferForDisplay();
        if (buffer != nullptr && buffer->width > 0 && buffer->height > 0)
        {
            if (width) *width = (uint32_t) buffer->width;
            if (height) *height = (uint32_t) buffer->height;
            return true;
        }
    }
    if (lastTextureWidth > 0 && lastTextureHeight > 0)
    {
        if (width) *width = lastTextureWidth;
        if (height) *height = lastTextureHeight;
        return true;
    }
    return false;
}

float Window::getAspectRatio()
{
    std::unique_lock<std::recursive_mutex> lock(this->mutex);
    uint32_t texW = 0, texH = 0;
    if (getTextureSize(&texW, &texH) && texW > 0 && texH > 0)
    {
        float du = std::abs(textureBounds[2] - textureBounds[0]);
        float dv = std::abs(textureBounds[3] - textureBounds[1]);
        if (du > 1e-6f && dv > 1e-6f && texelAspectRatio > 1e-6f)
        {
            lastAspectRatio = ((texH * dv) / (texW * du)) / texelAspectRatio;
        }
    }
    return lastAspectRatio;
}

bool Window::intersectRay(const float (&origin)[3], const float (&direction)[3],
                          float* outDistance, float* outU, float* outV,
                          float (*outHitPoint)[3], float (*outNormal)[3])
{
    std::unique_lock<std::recursive_mutex> lock(this->mutex);
    if (this->transform == nullptr || !this->transform->shouldDisplay())
    {
        return false;
    }
    float width = this->widthInMeters;
    float aspect = this->getAspectRatio();
    float height = width * aspect;
    if (width <= 1e-5f || height <= 1e-5f)
    {
        return false;
    }

    const float (&m)[3][4] = this->transform->getOverlayToWorldTransformMatrix();

    // Compute inverse of upper-left 3x3 linear part of transform matrix
    float a00 = m[0][0], a01 = m[0][1], a02 = m[0][2];
    float a10 = m[1][0], a11 = m[1][1], a12 = m[1][2];
    float a20 = m[2][0], a21 = m[2][1], a22 = m[2][2];

    float c00 =  (a11 * a22 - a12 * a21);
    float c01 = -(a10 * a22 - a12 * a20);
    float c02 =  (a10 * a21 - a11 * a20);
    float c10 = -(a01 * a22 - a02 * a21);
    float c11 =  (a00 * a22 - a02 * a20);
    float c12 = -(a00 * a21 - a01 * a20);
    float c20 =  (a01 * a12 - a02 * a11);
    float c21 = -(a00 * a12 - a02 * a10);
    float c22 =  (a00 * a11 - a01 * a10);

    float det = a00 * c00 + a01 * c01 + a02 * c02;
    if (std::abs(det) < 1e-7f)
    {
        return false;
    }
    float invDet = 1.0f / det;

    float inv[3][3] = {
        {c00 * invDet, c10 * invDet, c20 * invDet},
        {c01 * invDet, c11 * invDet, c21 * invDet},
        {c02 * invDet, c12 * invDet, c22 * invDet}
    };

    float ox = origin[0] - m[0][3];
    float oy = origin[1] - m[1][3];
    float oz = origin[2] - m[2][3];

    float oLocalX = inv[0][0] * ox + inv[0][1] * oy + inv[0][2] * oz;
    float oLocalY = inv[1][0] * ox + inv[1][1] * oy + inv[1][2] * oz;
    float oLocalZ = inv[2][0] * ox + inv[2][1] * oy + inv[2][2] * oz;

    float dLocalX = inv[0][0] * direction[0] + inv[0][1] * direction[1] + inv[0][2] * direction[2];
    float dLocalY = inv[1][0] * direction[0] + inv[1][1] * direction[1] + inv[1][2] * direction[2];
    float dLocalZ = inv[2][0] * direction[0] + inv[2][1] * direction[1] + inv[2][2] * direction[2];

    // Overlay front face is +Z in local space; ray hits front face when dLocalZ < 0
    if (dLocalZ >= -1e-5f)
    {
        return false;
    }

    float t = -oLocalZ / dLocalZ;
    if (t <= 0.01f || t > 50.0f)
    {
        return false;
    }

    float hx = oLocalX + t * dLocalX;
    float hy = oLocalY + t * dLocalY;
    float halfW = width * 0.5f;
    float halfH = height * 0.5f;
    if (hx < -halfW || hx > halfW || hy < -halfH || hy > halfH)
    {
        return false;
    }

    float u = (hx / width) + 0.5f;
    float v = (hy / height) + 0.5f;

    if (outDistance != nullptr) *outDistance = t;
    if (outU != nullptr) *outU = u;
    if (outV != nullptr) *outV = v;
    if (outHitPoint != nullptr)
    {
        (*outHitPoint)[0] = origin[0] + t * direction[0];
        (*outHitPoint)[1] = origin[1] + t * direction[1];
        (*outHitPoint)[2] = origin[2] + t * direction[2];
    }
    if (outNormal != nullptr)
    {
        float nx = a02, ny = a12, nz = a22;
        float nLen = std::sqrt(nx * nx + ny * ny + nz * nz);
        if (nLen > 1e-6f)
        {
            (*outNormal)[0] = nx / nLen;
            (*outNormal)[1] = ny / nLen;
            (*outNormal)[2] = nz / nLen;
        }
        else
        {
            (*outNormal)[0] = 0.0f;
            (*outNormal)[1] = 0.0f;
            (*outNormal)[2] = 1.0f;
        }
    }
    return true;
}

void Window::pushOverlayEvent(const openvr::Event_0_9_15& event)
{
    std::unique_lock<std::recursive_mutex> lock(this->mutex);
    if (event.type == openvr::EventType::EVENT_MOUSE_MOVE &&
        !this->eventQueue.empty() &&
        this->eventQueue.back().type == openvr::EventType::EVENT_MOUSE_MOVE &&
        this->eventQueue.back().trackedDeviceIndex == event.trackedDeviceIndex)
    {
        this->eventQueue.back() = event;
        return;
    }
    if (this->eventQueue.size() >= 128)
    {
        this->eventQueue.pop_front();
    }
    this->eventQueue.push_back(event);
}

bool Window::pollOverlayEvent(openvr::Event_0_9_15* event, uint32_t bufferSize)
{
    std::unique_lock<std::recursive_mutex> lock(this->mutex);
    if (this->eventQueue.empty() || event == nullptr || bufferSize == 0)
    {
        return false;
    }
    openvr::Event_0_9_15 front = this->eventQueue.front();
    this->eventQueue.pop_front();
    size_t copySize = bufferSize < sizeof(openvr::Event_0_9_15) ? bufferSize : sizeof(openvr::Event_0_9_15);
    std::memcpy(event, &front, copySize);
    return true;
}

void Window::clearImage()
{
    mutex.lock();

    hasCpuImage = false;
    hasGpuImage = false;

    std::free(cpuImageBuffer);
    cpuImageBuffer = nullptr;
    cpuImageBufferSize = 0;

    mutex.unlock();
}

vapor::image_capture::ImageCaptureBufferManager<int>& Window::getImageCaptureBuffer()
{
    return imageCaptureBuffer;
}

void Window::activateGpuImage()
{
    mutex.lock();

    hasGpuImage = true;

    hasCpuImage = false;
    std::free(cpuImageBuffer);
    cpuImageBuffer = nullptr;
    cpuImageBufferSize = 0;

    mutex.unlock();
}

void Window::submitCpuImage(void* buffer, int width, int height, int depth)
{
    mutex.lock();

    int bufferSize = width * height * depth;
    if (cpuImageBufferSize < bufferSize)
    {
        std::free(cpuImageBuffer);
        cpuImageBuffer = std::malloc(width * height * depth);
        cpuImageBufferSize = bufferSize;
    }

    cpuImageWidth = width;
    cpuImageHeight = height;
    cpuImageDepth = depth;
    //std::memcpy(cpuImageBuffer, buffer, bufferSize);
    for (int row = 0; row < height; row++)
    {
        std::memcpy(cpuImageBuffer + (height - row - 1) * width * depth, buffer + row * width * depth, width * depth);
    }
    hasCpuImageChanged = true;

    hasCpuImage = true;
    hasGpuImage = false;

    mutex.unlock();
}
