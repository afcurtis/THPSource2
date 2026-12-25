// Not retail: the launcher's camera views (Settings > Gameplay > Skating, docs/launcher/settings.md "Camera views, Remember last used camera"). The ids are the
// launcher's: 0 Default close (the game's first position), 1 Default far (its second), 2 High, 3 Low, 4 Wide, 5 First person (the four with OT_CAMERA_VIEWS only, core_display.cpp).
#pragma once

#include "host_options.hpp"

namespace opentony::runtime::camera_choice {

// The camera a level starts on for a wanted one (0..5) with the views the view button goes round (2 or 6): one the views do not have (High, Low, Wide or First person with
// the game's two, or anything out of range) is the game's first, Default close
constexpr int start(int wanted, int views) { return wanted >= 0 && wanted < views && wanted < 6 ? wanted : 0; }

// The player chose `camera` with the view button (single-screen play). With the remember-camera host (camera_chosen set: OT_REMEMBER_CAMERA) the next level of the
// launch starts on it too and the host keeps it for the next launch; without one the game's own: every level starts on host.default_camera
inline void chosen(HostOptions& host, int camera) {
    if (host.camera_chosen == nullptr) {
        return;
    }
    host.default_camera = start(camera, host.camera_views);
    host.camera_chosen(host.default_camera);
}

}  // namespace opentony::runtime::camera_choice
