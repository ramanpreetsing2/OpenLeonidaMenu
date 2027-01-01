#include "vehicle/vehicle.hpp"

#include "common/game_lists.hpp"
#include "common/new_vehicle.hpp"
#include "common/spawn_place.hpp"
#include "common/spawned.hpp"
#include "vehicle/looks.hpp"
#include "vehicle/tuning.hpp"

using namespace ol;

namespace {

bool spawnInside;
bool deletePrevious;
bool spawnInAir;
bool randomStyle;
bool customised;
bool isClean;

Vehicle lastSpawned;
VehiclePart savedParts[mostWornParts]; /* for the vehicle that is loading */
int32_t savedPartCount;
Task dressing;
Spawned<Vehicle, 8> shots;
Vec3 shotVelocity;

/* Stunt Line Spawner state */
int32_t lineCount = 6;
int32_t lineStartDistance = 8;
int32_t lineSpacing = 6;
int32_t lineFormation = 0; /* 0 = Sideways wall (+90 deg), 1 = Straight column (0 deg) */

constexpr const char *const lineFormations[] = {
    "Sideways wall (+90 deg)",
    "Straight column (0 deg)",
    nullptr,
};

constexpr IntRange lineCountRange = {.min = 1, .max = 50, .step = 1, .initial = 6};
constexpr IntRange lineStartRange = {.min = 4, .max = 30, .step = 1, .initial = 8};
constexpr IntRange lineSpacingRange = {.min = 2, .max = 25, .step = 1, .initial = 6};

struct LineState {
    bool active = false;
    VehicleModel model = VehicleModel::None;
    VehicleVariant look;
    Vec3 origin;
    Vec3 direction;
    Vec3 facing;
    int32_t target = 0;
    int32_t index = 0;
    int32_t spawned = 0;
    int32_t busyRetries = 0;
    int32_t startDist = 8;
    int32_t spacing = 6;
};

LineState lineState;
VehicleModel lastLineModel = VehicleModel::None;
Task lineTask;
Spawned<Vehicle, 64> lineVehicles;

void showLineMessage(const char *prefix, int32_t done, int32_t total, const char *suffix) {
    char message[96];
    TextWriter(message).append(prefix, done, "/", total, suffix);
    showHelp(message);
}

void scheduleNextLineSpawn(int32_t frames = 4);

void onLineVehicleReady(const Vehicle &vehicle, VehicleResult result) {
    if (!lineState.active) {
        return;
    }
    if (!vehicle) {
        lineState.active = false;
        if (result == VehicleResult::Refused) {
            showLineMessage("Line stopped at ", lineState.spawned, lineState.target, " (vehicle pool full).");
        } else {
            showLineMessage("Line stopped at ", lineState.spawned, lineState.target, " (did not load).");
        }
        return;
    }
    lineVehicles.add(vehicle);
    lineState.spawned++;
    lineState.index++;
    lineState.busyRetries = 0;

    if (lineState.index >= lineState.target) {
        lineState.active = false;
        showLineMessage("Spawned ", lineState.spawned, lineState.target, " vehicles in a line.");
        return;
    }
    scheduleNextLineSpawn(4);
}

void spawnNextInLine() {
    if (!lineState.active) {
        return;
    }
    if (lineState.index >= lineState.target) {
        lineState.active = false;
        showLineMessage("Spawned ", lineState.spawned, lineState.target, " vehicles in a line.");
        return;
    }
    constexpr Vec3 above = {.z = 1.0F};
    const float dist = static_cast<float>(lineState.startDist + (lineState.index * lineState.spacing));
    const VehicleRequest request = {
        .model = lineState.model,
        .position = alongGround(lineState.origin, lineState.direction * dist) + above,
        .forward = lineState.facing,
        .look = lineState.look,
        .inTheAir = false,
    };
    if (!requestVehicle(request, onLineVehicleReady)) {
        lineState.busyRetries++;
        if (lineState.busyRetries > 40) {
            lineState.active = false;
            showLineMessage("Line stopped at ", lineState.spawned, lineState.target, " (spawner busy).");
            return;
        }
        scheduleNextLineSpawn(4);
    }
}

void scheduleNextLineSpawn(int32_t frames) {
    lineTask = Scheduler::later({.frames = frames}, spawnNextInLine);
}

void startLineSpawn(VehicleModel model) {
    if (model == VehicleModel::None) {
        showHelp("Pick a vehicle first.");
        return;
    }
    lineTask.cancel();
    const Player player = Player::current();
    const Vec3 dir = spawnForward(player);
    const Vec3 facing = (lineFormation == 0) ? Vec3{.x = -dir.y, .y = dir.x} : dir;
    Vec3 origin = player.position();
    int32_t startDist = lineStartDistance;
    Vec3 hit;
    if (spawnLocation == static_cast<int32_t>(SpawnLocation::Crosshair) && spawnCrosshairHit(player, hit)) {
        origin = hit;
        startDist = 0;
    }

    lineState = {
        .active = true,
        .model = model,
        .look = isClean ? cleanLookOf(model) : VehicleVariant{},
        .origin = origin,
        .direction = dir,
        .facing = facing,
        .target = clamp(lineCount, lineCountRange.min, lineCountRange.max),
        .index = 0,
        .spawned = 0,
        .busyRetries = 0,
        .startDist = startDist,
        .spacing = lineSpacing,
    };
    lastLineModel = model;
    showLineMessage("Spawning ", 0, lineState.target, " vehicles...");
    scheduleNextLineSpawn(1);
}

void spawnLastLineAgain() {
    startLineSpawn(lastLineModel);
}

void cancelLineSpawn() {
    if (!lineState.active) {
        showHelp("No line spawn is running.");
        return;
    }
    lineTask.cancel();
    lineState.active = false;
    showLineMessage("Cancelled at ", lineState.spawned, lineState.target, " vehicles.");
}

void clearLineVehicles() {
    lineTask.cancel();
    lineState.active = false;
    if (lineVehicles.removeAll()) {
        showHelp("Cleared all stunt line vehicles.");
    } else {
        showHelp("No stunt line vehicles to clear.");
    }
}

void chooseLineVehicle(const CatalogEntry &entry) {
    startLineSpawn(vehicleOf(entry));
}

void openLineGroups(const Page & /*page*/) {
    static Catalog lineVehiclesCatalog;
    lineVehiclesCatalog = {
        .groups = vehicleGroups(),
        .choose = chooseLineVehicle,
        .needs = needs<vehicleNeeds>,
        .usesFoundBy = true,
    };
    lineVehiclesCatalog.open(stuntLinePickPage);
}

bool isAircraft(VehicleModel model) {
    const VehicleInfo *info = infoOf(model);
    return info && (info->kind == VehicleKind::Helicopter || info->kind == VehicleKind::Plane);
}

bool startsInAir(VehicleModel model) {
    return spawnInAir && spawnInside && isAircraft(model);
}

/* At the crosshair or ahead of the camera center, a bit above the ground so a slope does not hide part of it. */
VehicleRequest requestAhead(VehicleModel model, float distance) {
    const SpawnSpot spot = spawnPlaceVehicle(Player::current(), distance);
    return {
        .model = model,
        .position = spot.position,
        .forward = spot.forward,
    };
}

void startFlying(const Vehicle &vehicle) {
    constexpr float speed = 50.0F; /* metres per second */
    vehicle.startEngine();
    vehicle.setVelocity(vehicle.forward() * speed);
}

/* Tells the player when there is no new vehicle. */
void showResult(const Vehicle & /*vehicle*/, VehicleResult result) {
    if (result == VehicleResult::NotLoaded) {
        showHelp("The vehicle did not load. Try again.");
    } else if (result == VehicleResult::Refused) {
        showHelp("The game did not accept this vehicle.");
    }
}

void dress(const Vehicle &vehicle) {
    if (!vehicle) {
        return;
    }
    if (savedPartCount > 0) {
        vehicle.wear({savedParts, savedPartCount});
    } else if (customised) {
        customise(vehicle);
    } else if (randomStyle) {
        paintRandomly(vehicle);
    }
}

void spawned(const Vehicle &vehicle, VehicleResult result) {
    showResult(vehicle, result);
    if (!vehicle) {
        return;
    }
    const Vehicle previous = lastSpawned;
    lastSpawned = vehicle;
    if (spawnInside) {
        Player::current().enter(vehicle);
    }
    dressing = onceFinished([vehicle, previous] {
        if (deletePrevious) {
            previous.remove(); /* the player sat in it until now */
        }
        dress(vehicle);
    });
    if (startsInAir(static_cast<VehicleModel>(vehicle.model()))) {
        startFlying(vehicle);
    }
}

void deleteLast() {
    if (!lastSpawned.remove()) {
        showHelp("Nothing to delete, or you are in it.");
    }
}

constexpr Setting settings[] = {
    {"spawn_inside", spawnInside, true},     {"delete_previous", deletePrevious, true},
    {"spawn_in_air", spawnInAir, false},     {"spawn_random_style", randomStyle, false},
    {"spawn_customised", customised, false}, {"spawn_clean", isClean, true},
    {"line_count", lineCount, lineCountRange},
    {"line_start_distance", lineStartDistance, lineStartRange},
    {"line_spacing", lineSpacing, lineSpacingRange},
    {"line_formation", lineFormation, lineFormations, 0},
};

void chooseVehicle(const CatalogEntry &entry) {
    const VehicleModel model = vehicleOf(entry);
    spawnVehicle(model, isClean ? cleanLookOf(model) : VehicleVariant{});
}

void openGroups(const Page & /*page*/) {
    static Catalog vehicles;
    vehicles = {
        .groups = vehicleGroups(),
        .choose = chooseVehicle,
        .needs = needs<vehicleNeeds>,
        .usesFoundBy = true, /* a search for a make lists its vehicles here, and not once more for each other list */
    };
    vehicles.open(spawnPage);
}

constexpr Item optionItems[] = {
    Choice("Spawn location", spawnLocation, spawnLocationNames)
        .foundBy("crosshair camera center spawn where")
        .about("Where vehicles, objects and people appear: at your crosshair or ahead of the camera"),
    Toggle("Spawn inside", spawnInside).about("You sit in every vehicle that you spawn"),
    Toggle("Aircraft spawn in the air", spawnInAir)
        .needs(needs<natives::entitySetVelocity, natives::vehicleKeepEngine, natives::vehicleStartEngine>)
        .about("They start 100 m up and already fly; needs Spawn inside"),
    Toggle("Delete previous spawn", deletePrevious)
        .about("The last vehicle you spawned goes away when you spawn a new one"),
    Toggle("Random style", randomStyle)
        .needs(needs<Vehicle::partNeeds>)
        .about("Every vehicle you spawn gets a random colour"),
    Toggle("Spawn customised", customised)
        .needs(needs<Vehicle::partNeeds>)
        .about("With random parts, a random colour and the best performance"),
    Toggle("Clean cars", isClean).about("No dirt, rust or company logos; Game Ready Vehicles keep theirs"),
    Action("Delete last spawned", deleteLast).needs(needs<Entity::removeNeeds>).about("Not while you sit in it"),
};

constexpr Item lineItems[] = {
    Number("Count", lineCount, lineCountRange).about("How many vehicles to spawn in the line (1-50)"),
    Number("Start distance (m)", lineStartDistance, lineStartRange)
        .about("How far in front of you the first vehicle appears"),
    Number("Spacing (m)", lineSpacing, lineSpacingRange)
        .about("Gap between vehicles (e.g. 6 m for sideways buses, 4 m for bikes/cars)"),
    Choice("Formation", lineFormation, lineFormations)
        .about("Sideways wall (+90 deg) for smash tests, or Straight column (0 deg)"),
    Submenu("Pick vehicle & spawn line", stuntLinePickPage)
        .icon(icons::carSport)
        .about("Pick any bus, truck, bike or car to spawn the full line immediately"),
    Action("Spawn last line again", spawnLastLineAgain)
        .needs(needs<vehicleNeeds>)
        .about("Spawns another straight line of the last vehicle you picked"),
    Action("Cancel line spawn", cancelLineSpawn).about("Stops spawning the rest of the active line"),
    Action("Clear line vehicles", clearLineVehicles)
        .needs(needs<Entity::removeNeeds>)
        .about("Deletes all vehicles spawned by the Stunt Line Spawner"),
};

} // namespace

void spawnVehicle(VehicleModel model, const VehicleVariant &look, List<const VehiclePart> parts) {
    constexpr float distance = 6.0F; /* metres */
    constexpr Vec3 sky = {.z = 100.0F};
    VehicleRequest request = requestAhead(model, distance);
    request.look = look;
    if (startsInAir(model)) {
        request.inTheAir = true;
        request.position += sky;
    }
    if (!requestVehicle(request, spawned)) {
        return;
    }
    dressing.cancel();
    savedPartCount = 0;
    for (const VehiclePart &part : parts) {
        savedParts[savedPartCount++] = part;
    }
    if (deletePrevious) {
        lastSpawned.remove();
    }
}

void spawnTrailer(VehicleModel model) {
    constexpr float distance = 10.0F; /* metres */
    requestVehicle(requestAhead(model, distance), showResult);
}

void shootVehicle(VehicleModel model, const Vec3 &from, const Vec3 &velocity) {
    const VehicleRequest request = {.model = model, .position = from, .forward = velocity, .inTheAir = true};
    const bool isAccepted = requestVehicle(request, [](const Vehicle &vehicle, VehicleResult /*result*/) {
        if (vehicle) {
            vehicle.setVelocity(shotVelocity);
            shots.add(vehicle);
        }
    });
    if (isAccepted) {
        shotVelocity = velocity;
    }
}

const Feature spawnFeature = {
    .settings = settings,
    .init = [] {
        lastSpawned = {};
        lineState = {};
        lastLineModel = VehicleModel::None;
        lineTask.cancel();
        lineVehicles.forgetAll();
    },
};

Page spawnPage = {.title = "Spawn Vehicle", .opened = openGroups, .keepsRows = true};

Page stuntLinePickPage = {.title = "Pick Line Vehicle", .opened = openLineGroups, .keepsRows = true};

const Page stuntLinePage = {.title = "Stunt Line Spawner", .items = lineItems};

const Page spawnOptionsPage = {.title = "Spawn Options Menu", .items = optionItems};
