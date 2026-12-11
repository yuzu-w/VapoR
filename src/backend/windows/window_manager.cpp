#include "window_manager.h"
#include "utils/matrix.h"

#include <vector>
#include <tuple>
#include <algorithm>
#include <cmath>
#include <cstring>

using namespace vapor::windows;

WindowManager::WindowManager()
{
    // TODO
}

WindowManager::~WindowManager()
{
    // TODO
}

void WindowManager::addWindow(Window* window)
{
    mutex.lock();
    this->windows.push_back(window);
    mutex.unlock();
}

void WindowManager::removeWindow(Window* window)
{
    mutex.lock();
    if (this->hoveredWindow == window)
    {
        this->hoveredWindow = nullptr;
        this->mouseButtonDown = false;
    }
    this->windows.remove(window);
    mutex.unlock();
}

const std::list<Window*>& WindowManager::getWindows()
{
    return this->windows;
}

std::list<Window*> WindowManager::getWindowsForRender(const PoseSet& head, bool dashboardIsOpen)
{
    // TODO: properly handle dashboard visibility (I think there's a flag that causes a non-dashboard overlay to be hidden when the dashboard is open?)
    // TODO: group subview overlays with parent
    // TODO: how are we supposed to handle OverlayRelativeTransform?

    std::vector<std::tuple<int64_t, float, Window*>> windowsSorted;
    mutex.lock();
    for (auto& it: windows)
    {
        windows::Window* window = it;
        window->lock();
        if ((!window->dashboard && !window->visible) || (window->dashboard && !dashboardIsOpen))
        {
            window->unlock();
            continue;
        }
        if (window->transform == nullptr)
        {
            window->unlock();
            continue;
        }
        float headPose[3][4];
        window->transform->getHeadPoseToUse(head, &headPose);
        const float (&windowPose)[3][4] = window->transform->getOverlayToWorldTransformMatrix();
        float dx = windowPose[0][3] - headPose[0][3];
        float dy = windowPose[1][3] - headPose[1][3];
        float dz = windowPose[2][3] - headPose[2][3];
        float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
        windowsSorted.push_back(std::tuple<int64_t, float, Window*>(-static_cast<int64_t>(window->sortOrder), distance, window));
        window->unlock();
    }
    mutex.unlock();

    std::sort(windowsSorted.begin(), windowsSorted.end());
    std::reverse(windowsSorted.begin(), windowsSorted.end());

    std::list<Window*> renderWindows;
    for (auto& it: windowsSorted)
    {
        renderWindows.push_back(std::get<2>(it));
    }
    return renderWindows;
}

static inline void extractAimRay(const OpenXR::PoseAndVelocity& aimPose, float (&origin)[3], float (&dir)[3])
{
    float aimMat[3][4];
    utils::poseToMatrix(aimPose.pose, &aimMat);
    origin[0] = aimPose.pose.position.x;
    origin[1] = aimPose.pose.position.y;
    origin[2] = aimPose.pose.position.z;
    // OpenXR aim pose points along -Z
    dir[0] = -aimMat[0][2];
    dir[1] = -aimMat[1][2];
    dir[2] = -aimMat[2][2];
}

void WindowManager::updatePointerInteraction(const PoseSet (&aimPoses)[2], const float (&triggerValues)[2])
{
    std::unique_lock<std::recursive_mutex> lock(this->mutex);

    bool isDown[2];
    bool justPressed[2];
    bool justReleased[2];
    for (int h = 0; h < 2; h++)
    {
        bool wasDown = this->handTriggerDown[h];
        isDown[h] = wasDown ? (triggerValues[h] > 0.35f) : (triggerValues[h] >= 0.55f);
        justPressed[h] = !wasDown && isDown[h];
        justReleased[h] = wasDown && !isDown[h];
    }

    struct HitResult
    {
        Window* window = nullptr;
        uint32_t sortOrder = 0;
        float distance = 1e9f;
        float u = 0.0f;
        float v = 0.0f;
        float origin[3] = {0.0f, 0.0f, 0.0f};
        float hitPoint[3] = {0.0f, 0.0f, 0.0f};
        openvr::TrackingUniverseOrigin universe = openvr::TrackingUniverseOrigin::ORIGIN_STANDING;
    };

    HitResult hits[2];
    bool anyInteractiveVisible = false;
    openvr::TrackingUniverseOrigin fallbackUniverse = openvr::TrackingUniverseOrigin::ORIGIN_STANDING;

    for (auto& window : this->windows)
    {
        window->lock();
        bool interactive = !window->dashboard && window->visible &&
                           window->transform != nullptr && window->transform->shouldDisplay() &&
                           (window->inputMethod == openvr::OverlayInputMethod::OVERLAY_INPUT_METHOD_MOUSE ||
                            (window->overlayFlags & openvr::OverlayFlags::OVERLAY_FLAG_MAKE_INTERACTIVE_IF_VISIBLE) != 0);
        if (!interactive)
        {
            window->unlock();
            continue;
        }
        openvr::TrackingUniverseOrigin universe = window->transform->getTrackingUniverse();
        if (!anyInteractiveVisible)
        {
            anyInteractiveVisible = true;
            fallbackUniverse = universe;
        }

        for (int h = 0; h < 2; h++)
        {
            const OpenXR::PoseAndVelocity& aim = (universe == openvr::TrackingUniverseOrigin::ORIGIN_SEATED)
                                                     ? aimPoses[h].local
                                                     : aimPoses[h].localFloor;
            if (!aim.poseValid)
            {
                continue;
            }
            float origin[3], dir[3];
            extractAimRay(aim, origin, dir);
            float dist = 0.0f, u = 0.0f, v = 0.0f;
            float hitPt[3] = {0.0f, 0.0f, 0.0f};
            if (window->intersectRay(origin, dir, &dist, &u, &v, &hitPt, nullptr))
            {
                bool better = (hits[h].window == nullptr) ||
                              (window->sortOrder > hits[h].sortOrder) ||
                              (window->sortOrder == hits[h].sortOrder && dist < hits[h].distance);
                if (better)
                {
                    hits[h].window = window;
                    hits[h].sortOrder = window->sortOrder;
                    hits[h].distance = dist;
                    hits[h].u = u;
                    hits[h].v = v;
                    std::memcpy(hits[h].origin, origin, sizeof(origin));
                    std::memcpy(hits[h].hitPoint, hitPt, sizeof(hitPt));
                    hits[h].universe = universe;
                }
            }
        }
        window->unlock();
    }

    // Select active laser hand
    if (hits[0].window != nullptr && justPressed[0])
    {
        this->activeLaserHand = 0;
    }
    else if (hits[1].window != nullptr && justPressed[1])
    {
        this->activeLaserHand = 1;
    }
    else if (hits[this->activeLaserHand].window == nullptr && hits[1 - this->activeLaserHand].window != nullptr)
    {
        this->activeLaserHand = 1 - this->activeLaserHand;
    }
    else if (hits[0].window == nullptr && hits[1].window == nullptr)
    {
        const OpenXR::PoseAndVelocity& curAim = (fallbackUniverse == openvr::TrackingUniverseOrigin::ORIGIN_SEATED)
                                                    ? aimPoses[this->activeLaserHand].local
                                                    : aimPoses[this->activeLaserHand].localFloor;
        const OpenXR::PoseAndVelocity& otherAim = (fallbackUniverse == openvr::TrackingUniverseOrigin::ORIGIN_SEATED)
                                                      ? aimPoses[1 - this->activeLaserHand].local
                                                      : aimPoses[1 - this->activeLaserHand].localFloor;
        if (!curAim.poseValid && otherAim.poseValid)
        {
            this->activeLaserHand = 1 - this->activeLaserHand;
        }
    }

    int hand = this->activeLaserHand;
    uint32_t deviceIndex = (uint32_t) (hand + 1);
    const HitResult& hit = hits[hand];

    auto leaveHovered = [&]() {
        if (this->hoveredWindow != nullptr)
        {
            this->hoveredWindow->lock();
            if (this->mouseButtonDown)
            {
                openvr::Event_0_9_15 upEv{};
                upEv.type = openvr::EventType::EVENT_MOUSE_BUTTON_UP;
                upEv.trackedDeviceIndex = deviceIndex;
                upEv.ageSeconds = 0.0f;
                upEv.data.mouse = {this->lastMouseX, this->lastMouseY, 1, 0};
                this->hoveredWindow->pushOverlayEvent(upEv);
                this->mouseButtonDown = false;
            }
            openvr::Event_0_9_15 leaveEv{};
            leaveEv.type = openvr::EventType::EVENT_FOCUS_LEAVE;
            leaveEv.trackedDeviceIndex = deviceIndex;
            leaveEv.ageSeconds = 0.0f;
            this->hoveredWindow->pushOverlayEvent(leaveEv);
            this->hoveredWindow->cursorVisible = false;
            this->hoveredWindow->cursorPressed = false;
            this->hoveredWindow->unlock();
            this->hoveredWindow = nullptr;
        }
    };

    if (hit.window != nullptr)
    {
        bool enteredNew = (this->hoveredWindow != hit.window);
        if (enteredNew)
        {
            leaveHovered();
        }

        Window* target = hit.window;
        target->lock();
        float mx = hit.u * target->mouseScaleX;
        float my = hit.v * target->mouseScaleY;

        if (enteredNew)
        {
            openvr::Event_0_9_15 enterEv{};
            enterEv.type = openvr::EventType::EVENT_FOCUS_ENTER;
            enterEv.trackedDeviceIndex = deviceIndex;
            enterEv.ageSeconds = 0.0f;
            target->pushOverlayEvent(enterEv);
        }

        if (enteredNew || std::abs(hit.u - this->lastHoverU) > 1e-4f || std::abs(hit.v - this->lastHoverV) > 1e-4f)
        {
            openvr::Event_0_9_15 moveEv{};
            moveEv.type = openvr::EventType::EVENT_MOUSE_MOVE;
            moveEv.trackedDeviceIndex = deviceIndex;
            moveEv.ageSeconds = 0.0f;
            moveEv.data.mouse = {mx, my, 0, 0};
            target->pushOverlayEvent(moveEv);
        }

        if (justPressed[hand])
        {
            openvr::Event_0_9_15 downEv{};
            downEv.type = openvr::EventType::EVENT_MOUSE_BUTTON_DOWN;
            downEv.trackedDeviceIndex = deviceIndex;
            downEv.ageSeconds = 0.0f;
            downEv.data.mouse = {mx, my, 1, 0};
            target->pushOverlayEvent(downEv);
            this->mouseButtonDown = true;
        }
        else if (justReleased[hand] && this->mouseButtonDown)
        {
            openvr::Event_0_9_15 upEv{};
            upEv.type = openvr::EventType::EVENT_MOUSE_BUTTON_UP;
            upEv.trackedDeviceIndex = deviceIndex;
            upEv.ageSeconds = 0.0f;
            upEv.data.mouse = {mx, my, 1, 0};
            target->pushOverlayEvent(upEv);
            this->mouseButtonDown = false;
        }

        target->cursorVisible = true;
        target->cursorU = hit.u;
        target->cursorV = hit.v;
        target->cursorPressed = this->mouseButtonDown;
        target->unlock();

        this->hoveredWindow = target;
        this->lastHoverU = hit.u;
        this->lastHoverV = hit.v;
        this->lastMouseX = mx;
        this->lastMouseY = my;

        this->laserVisual.active = true;
        this->laserVisual.universe = hit.universe;
        std::memcpy(this->laserVisual.start, hit.origin, sizeof(hit.origin));
        std::memcpy(this->laserVisual.end, hit.hitPoint, sizeof(hit.hitPoint));
        this->laserVisual.hitting = true;
        this->laserVisual.pressed = this->mouseButtonDown;
    }
    else
    {
        leaveHovered();
        if (!isDown[hand])
        {
            this->mouseButtonDown = false;
        }

        if (anyInteractiveVisible)
        {
            const OpenXR::PoseAndVelocity& aim = (fallbackUniverse == openvr::TrackingUniverseOrigin::ORIGIN_SEATED)
                                                     ? aimPoses[hand].local
                                                     : aimPoses[hand].localFloor;
            if (aim.poseValid)
            {
                float origin[3], dir[3];
                extractAimRay(aim, origin, dir);
                this->laserVisual.active = true;
                this->laserVisual.universe = fallbackUniverse;
                std::memcpy(this->laserVisual.start, origin, sizeof(origin));
                this->laserVisual.end[0] = origin[0] + dir[0] * 1.5f;
                this->laserVisual.end[1] = origin[1] + dir[1] * 1.5f;
                this->laserVisual.end[2] = origin[2] + dir[2] * 1.5f;
                this->laserVisual.hitting = false;
                this->laserVisual.pressed = isDown[hand];
            }
            else
            {
                this->laserVisual.active = false;
            }
        }
        else
        {
            this->laserVisual.active = false;
        }
    }

    this->handTriggerDown[0] = isDown[0];
    this->handTriggerDown[1] = isDown[1];
}

WindowManager::LaserVisual WindowManager::getLaserVisual()
{
    std::unique_lock<std::recursive_mutex> lock(this->mutex);
    return this->laserVisual;
}

uint32_t WindowManager::getActiveLaserDeviceIndex()
{
    std::unique_lock<std::recursive_mutex> lock(this->mutex);
    return (uint32_t) (this->activeLaserHand + 1);
}
