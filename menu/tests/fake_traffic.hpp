#pragma once

#include "fake_entities.hpp"
#include "fake_natives.hpp"
#include "recorded.hpp"

#include "ol/ol.hpp"

#include <cstring>

/* People and cars that sit, stand and drive where a test puts them. Slot 0 is the player's car. */
class FakeTraffic {
  public:
    static constexpr int32_t size = 12;
    using Entities = ol::test::FakeEntities<size>;

    static inline ol::Vec3 places[size];
    static inline ol::Vec3 speeds[size];
    static inline ol::Handle rides[size + 1]; /* what each one is in; the last is the player */
    static constexpr int32_t player = size;

    /* Call it after test::start(). */
    static void use() {
        namespace test = ol::test;
        Entities::use(ol::EntityKind::Vehicle);
        Entities::listAs(ol::EntityKind::Person);
        for (int32_t i = 0; i < size; i++) {
            places[i] = speeds[i] = {};
        }
        for (ol::Handle &ride : rides) {
            ride = {};
        }
        test::put(ol::values::entityKind, 0x30);
        test::put(ol::values::entityForward, 0x50);
        test::put(ol::values::entityId, 0x9c);
        test::put(ol::values::entityArchetype, 0x20);
        test::put(ol::values::archetypeModel, 0x60);
        const auto model = static_cast<uint64_t>(ol::VehicleModel::Granger);
        std::memcpy(archetype + 0x60, &model, sizeof model);
        test::put(ol::natives::entityPosition, answer<places>);
        test::put(ol::natives::entityVelocity, answer<speeds>);
        test::put(ol::natives::entitySetVelocity, +[](ol::NativeContext *context) {
            std::memcpy(&speeds[slotOf(context)], &context->args[2], sizeof(ol::Vec3));
        });
        test::put(ol::natives::entityMove, +[](ol::NativeContext *context) {
            std::memcpy(&places[slotOf(context)], &context->args[2], sizeof(ol::Vec3));
        });
        test::put(ol::natives::pedVehicle, +[](ol::NativeContext *context) {
            std::memcpy(context->result, &rides[slotOf(context)], sizeof(ol::Handle));
        });
        test::put(ol::natives::pedIntoVehicle, +[](ol::NativeContext *context) {
            std::memcpy(&rides[slotOf(context)], &context->args[2], sizeof(ol::Handle));
        });
    }

    static void addCar(int32_t slot, uint32_t id) {
        Entities::set(slot, 0x20, static_cast<const uint8_t *>(archetype));
        Entities::set(slot, 0x50, ol::Vec3{.x = 0.0F, .y = 1.0F, .z = 0.0F});
        Entities::set(slot, 0x9c, id);
        Entities::set(slot, 0x30, ol::EntityKind::Vehicle);
    }

    static ol::Person addPerson(int32_t slot) {
        Entities::set(slot, 0x30, ol::EntityKind::Person);
        return ol::Person(Entities::handle(slot));
    }

    static int32_t slotOf(const ol::NativeContext *context) {
        const uint64_t slot = context->args[0].u - Entities::firstHandle;
        return slot < size ? static_cast<int32_t>(slot) : player;
    }

  private:
    template <ol::Vec3 (&list)[size]> static void answer(ol::NativeContext *context) {
        const int32_t slot = slotOf(context);
        const ol::Vec3 value = slot == player ? ol::Vec3{} : list[slot];
        std::memcpy(context->result, &value, sizeof value);
    }

    alignas(8) static inline uint8_t archetype[0x80];
};
