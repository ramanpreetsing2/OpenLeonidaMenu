#pragma once

#include "common/arranged.hpp"
#include "ol/ol.hpp"

/* Where spawned vehicles, objects and people appear: at the crosshair hit point or ahead of the camera center. */
enum class SpawnLocation : int32_t {
    Crosshair = 0,
    CameraCenter = 1,
};

struct SpawnSpot {
    ol::Vec3 position;
    ol::Vec3 forward;
    bool atCrosshair = false;
};

extern int32_t spawnLocation;
extern const char *const spawnLocationNames[];
extern const ol::Feature spawnLocationFeature;
extern const Rows spawnLocationRows;

/* Horizontal unit direction of the camera center (falls back only if camera offsets are unavailable). */
ol::Vec3 spawnForward(const ol::Player &player);

/* World point under the crosshair, up to `reach` metres away. Ignores the player and their current vehicle. */
bool spawnCrosshairHit(const ol::Player &player, ol::Vec3 &hit, float reach = 150.0F);

/* Spawn spot for vehicles (includes +1 m ground clearance). */
SpawnSpot spawnPlaceVehicle(const ol::Player &player, float distance);

/* Spawn spot for objects/props (exact surface point at crosshair, or camera-center offset ahead). */
SpawnSpot spawnPlaceObject(const ol::Player &player, float distance, float below = 0.8F);

/* Spawn spot for people/animals (includes +1 m ground clearance at crosshair, or openPlaceAlong ahead of camera). */
SpawnSpot spawnPlacePerson(const ol::Player &player, float distance, bool facePlayer = false);
