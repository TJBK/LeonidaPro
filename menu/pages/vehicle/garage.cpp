#include "vehicle/garage.hpp"

#include "common/second_press.hpp"
#include "vehicle/vehicle.hpp"

using namespace ol;

namespace {

/* A vehicle and all that it wears, as numbers for the settings: the two halves of its model, then the parts. */
class SavedCar {
  public:
    static constexpr int32_t partsStart = 2;

    constexpr List<uint32_t> numbers() { return numbers_; }

    [[nodiscard]] bool isEmpty() const { return model() == VehicleModel::None; }

    [[nodiscard]] VehicleModel model() const {
        return static_cast<VehicleModel>((uint64_t{numbers_[1]} << 32U) | numbers_[0]);
    }

    void clear() {
        for (uint32_t &number : numbers_) {
            number = 0;
        }
    }

    void save(const Vehicle &vehicle) {
        VehiclePart room[mostWornParts];
        clear();
        numbers_[0] = static_cast<uint32_t>(vehicle.model());
        numbers_[1] = static_cast<uint32_t>(vehicle.model() >> 32U);
        int32_t used = partsStart;
        for (const VehiclePart &part : vehicle.parts(room)) {
            numbers_[used++] = part.id;
        }
    }

    [[nodiscard]] List<VehiclePart> parts(List<VehiclePart> room) const {
        int32_t used = 0;
        for (int32_t i = partsStart; i < count(numbers_); i++) {
            if (const VehiclePart part = partOf(numbers_[i])) {
                room[used++] = part;
            }
        }
        return {room.begin(), used};
    }

  private:
    uint32_t numbers_[partsStart + mostWornParts] = {};
};

constexpr IntRange banks = {.min = 1, .max = 10, .step = 1, .initial = 1};
constexpr IntRange slots = {.min = 1, .max = 10, .step = 1, .initial = 1};

int32_t bank;
int32_t slot;
SavedCar cars[banks.max * slots.max];

SavedCar &chosen() {
    return cars[((bank - 1) * slots.max) + slot - 1];
}

void writeChosen(TextWriter &out) {
    const SavedCar &car = chosen();
    const VehicleInfo *info = infoOf(car.model());
    if (car.isEmpty()) {
        out.append("Empty");
    } else {
        out.append(info ? nameOf(*info) : "A vehicle");
    }
}

/* Asks before the saved vehicle of the chosen slot goes. A second press only counts for the slot that was named,
 * and for the same row: the other one may have changed what is in it. */
class SlotQuestion {
  public:
    bool confirms(const char *what) {
        if (asked_ != &chosen() || what_ != what) {
            asked_ = &chosen();
            what_ = what;
            press_ = {};
        }
        char text[160];
        TextWriter out(text);
        out.append("Bank ", bank, ", slot ", slot, " has ");
        writeChosen(out);
        out.append(". Press again to ", what, " it.");
        return press_.confirms(text);
    }

  private:
    SecondPress press_;
    const SavedCar *asked_ = nullptr;
    const char *what_ = nullptr;
};

SlotQuestion question;

constexpr const char *replaces = "replace";
constexpr const char *deletes = "delete";

void save() {
    const Vehicle vehicle = Player::current().lastVehicle();
    if (!vehicle) {
        showHelp("Get in a vehicle first.");
    } else if (chosen().isEmpty() || question.confirms(replaces)) {
        chosen().save(vehicle);
        showHelp("Vehicle saved.");
    }
}

void spawn() {
    static VehiclePart room[mostWornParts];
    const SavedCar &car = chosen();
    if (car.isEmpty()) {
        showHelp("This slot is empty.");
    } else {
        spawnVehicle(car.model(), car.parts(room));
    }
}

/* The quick wheel can use this row too, where nothing shows which slot it is. */
void clearChosen() {
    if (chosen().isEmpty()) {
        showHelp("This slot is empty.");
    } else if (question.confirms(deletes)) {
        chosen().clear();
        showHelp("The slot is empty now.");
    }
}

/* --- The saved vehicles by name ----------------------------------------------------------------- */

Item savedItems[count(cars)];
char savedLabels[count(cars)][64];

void pickSaved(const Item &item) {
    const auto index = static_cast<int32_t>(&item.context<SavedCar>() - cars);
    bank = (index / slots.max) + 1;
    slot = (index % slots.max) + 1;
    requestBack();
}

extern Page savedPage;

void openSaved(const Page & /*page*/) {
    int32_t used = 0;
    for (int32_t i = 0; i < count(cars); i++) {
        if (cars[i].isEmpty()) {
            continue;
        }
        const VehicleInfo *const info = infoOf(cars[i].model());
        TextWriter(savedLabels[used])
            .append("Bank ", (i / slots.max) + 1, ", slot ", (i % slots.max) + 1, ": ",
                    info ? nameOf(*info) : "A vehicle");
        savedItems[used] = Action(savedLabels[used], pickSaved).with(&cars[i]);
        used++;
    }
    if (used == 0) {
        savedItems[used++] = Info("Nothing is saved yet", [](TextWriter & /*out*/) {});
    }
    savedPage.items = {savedItems, used};
}

Page savedPage = {.title = "Saved vehicles", .opened = openSaved};

/* --- Settings -------------------------------------------------------------------------------- */

/* One for each vehicle: garage0 to garage99. */
struct Keys {
    char text[count(cars)][12] = {};

    constexpr Keys() {
        for (int32_t i = 0; i < count(cars); i++) {
            char *out = text[i];
            for (const char *name = "garage"; *name; name++) {
                *out++ = *name;
            }
            if (i >= 10) {
                *out++ = static_cast<char>('0' + (i / 10));
            }
            *out = static_cast<char>('0' + (i % 10));
        }
    }
};

constexpr Keys keys;

template <typename T, T... i> struct Settings {
    // NOLINTNEXTLINE(readability-identifier-naming): a constant, which the linter does not see in a template
    static constexpr Setting table[] = {
        {"garage_bank", bank, banks},
        {"garage_slot", slot, slots},
        {keys.text[i], cars[i].numbers()}...,
    };
};

using AllSettings = __make_integer_seq<Settings, int32_t, count(cars)>;

constexpr Item items[] = {
    Section("Slots (10 banks of 10)"),
    Number("Garage bank", bank, banks).about("10 banks with 10 slots each: room for 100 vehicles."),
    Number("Garage slot", slot, slots),
    Info("In this slot", writeChosen),
    Submenu("Saved vehicles", savedPage).about("Pick one by name. It only chooses its bank and slot."),
    Action("Save current car here", save)
        .needs(needs<Vehicle::partNeeds>)
        .about("Keeps the model and its parts. Asks once more before it replaces one."),
    Action("Spawn saved car", spawn).needs(needs<vehicleNeeds, Vehicle::partNeeds>),
    Action("Clear this slot", clearChosen).about("Asks once more before it deletes the saved vehicle."),
};

} // namespace

const Feature garageFeature = {.settings = AllSettings::table};

const Page garagePage = {.title = "Garage", .items = items};
