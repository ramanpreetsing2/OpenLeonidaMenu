#include "common/spawn_place.hpp"

#include "common/open_place.hpp"

using namespace ol;

int32_t spawnLocation = static_cast<int32_t>(SpawnLocation::Crosshair);

const char *const spawnLocationNames[] = {
    "At crosshair",
    "Camera center",
    nullptr,
};

namespace {

constexpr Setting settings[] = {
    {"spawn_location", spawnLocation, spawnLocationNames, 0},
};

constexpr Item items[] = {
    Choice("Spawn location", spawnLocation, spawnLocationNames)
        .foundBy("crosshair camera center spawn where")
        .about("Where vehicles, objects and people appear: at your crosshair or ahead of the camera"),
};

} // namespace

Vec3 spawnForward(const Player &player) {
    if (addresses::cameraForward.isKnown()) {
        const Vec3 dir = cameraForward().horizontal().normalized();
        if (dir.lengthSquared() > 0.0001F) {
            return dir;
        }
    }
    const Vec3 fallback = player.forward().horizontal().normalized();
    if (fallback.lengthSquared() > 0.0001F) {
        return fallback;
    }
    return {.x = 0.0F, .y = 1.0F};
}

bool spawnCrosshairHit(const Player &player, Vec3 &hit, float reach) {
    constexpr float start = 0.5F; /* metres in front of the camera */
    if (!areKnown(needs<cameraRayNeeds>)) {
        return false;
    }
    const Vec3 camera = cameraPosition();
    const Vec3 forward = cameraForward();
    if (forward.lengthSquared() <= 0.0001F) {
        return false;
    }
    const Vehicle own = player.vehicle();
    RayEnd end;
    if (!castRay(camera + (forward * start), camera + (forward * reach), RayKind::Solid,
                 own ? static_cast<const Entity &>(own) : static_cast<const Entity &>(player), end) ||
        !end.hit) {
        return false;
    }
    hit = end.position;
    return true;
}

SpawnSpot spawnPlaceVehicle(const Player &player, float distance) {
    constexpr Vec3 above = {.z = 1.0F};
    const Vec3 forward = spawnForward(player);
    Vec3 hit;
    if (spawnLocation == static_cast<int32_t>(SpawnLocation::Crosshair) && spawnCrosshairHit(player, hit)) {
        return {.position = hit + above, .forward = forward, .atCrosshair = true};
    }
    return {
        .position = alongGround(player.position(), forward * distance) + above,
        .forward = forward,
        .atCrosshair = false,
    };
}

SpawnSpot spawnPlaceObject(const Player &player, float distance, float below) {
    const Vec3 forward = spawnForward(player);
    Vec3 hit;
    if (spawnLocation == static_cast<int32_t>(SpawnLocation::Crosshair) && spawnCrosshairHit(player, hit)) {
        return {.position = hit, .forward = forward, .atCrosshair = true};
    }
    const Vec3 step = {.x = forward.x * distance, .y = forward.y * distance, .z = -below};
    return {.position = player.position() + step, .forward = forward, .atCrosshair = false};
}

SpawnSpot spawnPlacePerson(const Player &player, float distance, bool facePlayer) {
    constexpr Vec3 above = {.z = 1.0F};
    const Vec3 forward = spawnForward(player);
    const Vec3 facing = facePlayer ? (forward * -1.0F) : forward;
    Vec3 hit;
    if (spawnLocation == static_cast<int32_t>(SpawnLocation::Crosshair) && spawnCrosshairHit(player, hit)) {
        return {.position = hit + above, .forward = facing, .atCrosshair = true};
    }
    return {.position = openPlaceAlong(player, forward * distance), .forward = facing, .atCrosshair = false};
}

const Feature spawnLocationFeature = {.settings = settings};
const Rows spawnLocationRows = items;
