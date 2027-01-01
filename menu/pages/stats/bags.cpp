#include "stats/bags.hpp"

#include "common/fixed_list.hpp"
#include "common/spawn_place.hpp"

using namespace ol;

namespace bags {

namespace {

constexpr uint64_t duffelBag = 0xcc8b2ec5037e818d;

struct Bag {
    Entity prop;
    int32_t cash = 0;
};

FixedList<Bag, 8> dropped;
int32_t nextCash; /* in the bag that still loads */

void appeared(const Entity &prop) {
    if (!prop) {
        showProblem("The bag did not load. Try again.");
        return;
    }
    prop.keep();
    dropped.add({.prop = prop, .cash = nextCash});
}

/* The place of a person is at the hips, and the bag lies on the ground. */
bool isAtFeet(const Vec3 &way) {
    constexpr float reach = 1.5F; /* metres */
    constexpr float highest = 2.0F;
    return way.horizontalLength() < reach && way.z < highest && way.z > -highest;
}

} // namespace

void drop(int32_t cash) {
    constexpr float distance = 3.0F; /* metres */
    constexpr float below = 0.8F;
    if (dropped.isFull()) {
        showProblem("Pick up some of the other bags first.");
        return;
    }
    const Player player = Player::current();
    const SpawnSpot spot = spawnPlaceObject(player, distance, below);
    if (!spot.atCrosshair && !player.canMoveBy(spot.forward * distance)) {
        showProblem("There is no room in front of you.");
        return;
    }
    if (!requestProp({.model = duffelBag, .position = spot.position, .forward = spot.forward}, appeared)) {
        showProblem("Wait for the last object to appear.");
        return;
    }
    nextCash = cash;
}

int32_t pickUp() {
    const Vec3 place = Player::current().position();
    for (int32_t i = dropped.size() - 1; i >= 0; i--) {
        const Bag bag = dropped[i];
        if (!bag.prop) {
            dropped.remove(i); /* the game took it away */
        } else if (isAtFeet(bag.prop.position() - place) && bag.prop.remove()) {
            dropped.remove(i);
            return bag.cash;
        }
    }
    return 0;
}

} // namespace bags
