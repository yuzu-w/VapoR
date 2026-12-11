#pragma once

#include <list>
#include <map>

#include "window.h"

#include "backend/pose_set.h"

#include <mutex>

namespace vapor
{
    namespace windows
    {
        class WindowManager
        {
            public:
                struct LaserVisual
                {
                    bool active = false;
                    openvr::TrackingUniverseOrigin universe = openvr::TrackingUniverseOrigin::ORIGIN_STANDING;
                    float start[3] = {0.0f, 0.0f, 0.0f};
                    float end[3] = {0.0f, 0.0f, 0.0f};
                    bool hitting = false;
                    bool pressed = false;
                };

                WindowManager();
                ~WindowManager();

                void addWindow(Window* window);
                void removeWindow(Window* window);
                const std::list<Window*>& getWindows();

                std::list<Window*> getWindowsForRender(const PoseSet& head, bool dashboardIsOpen);

                void updatePointerInteraction(const PoseSet (&aimPoses)[2], const float (&triggerValues)[2]);
                LaserVisual getLaserVisual();
                uint32_t getActiveLaserDeviceIndex();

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
                std::list<Window*> windows;

                int activeLaserHand = 1; // default right hand
                bool handTriggerDown[2] = {false, false};
                Window* hoveredWindow = nullptr;
                bool mouseButtonDown = false;
                float lastHoverU = -1.0f;
                float lastHoverV = -1.0f;
                float lastMouseX = 0.0f;
                float lastMouseY = 0.0f;
                LaserVisual laserVisual;

                std::recursive_mutex mutex;
        };
    }
}
