/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A camera mod's service: whether a camera of its own is on screen in place of the game's follow camera. A fix to
 * the game's follow camera asks it and stands aside meanwhile. Omni Controls offers it as "omni-controls/camera"
 * (version 1); the table is the same in both mods' sources: change it only by adding members at its end.
 */
#ifndef OMNI_OTHER_CAMERAS_H
#define OMNI_OTHER_CAMERAS_H

#include <stdint.h>

#define OMNI_CONTROLS_CAMERA_SERVICE "omni-controls/camera"
#define OMNI_CONTROLS_CAMERA_SERVICE_VERSION 1u

typedef struct omni_controls_camera {
    uint32_t size; /* sizeof(omni_controls_camera) */
    /* 1 while the mod's own camera is on screen (its ease back to the game's included), else 0. */
    int (*own_camera_shown)(void);
} omni_controls_camera;

#endif /* OMNI_OTHER_CAMERAS_H */
