#include "war.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <stdexcept>

#include "catalogue.hpp"
#include "json.hpp"

namespace sandbox {
namespace {

namespace json = annihilation::json;

constexpr int kFormat = 1;
constexpr const char* kSides[] = {"enemy", "ally", "neutral"};

int sum(const std::vector<Fighter>& who) {
    int all = 0;
    for (const Fighter& each : who) all += each.weight;
    return all;
}

double number(const json::Value& from, const char* key, double usual, double least, double most) {
    const json::Value* const value = from.find(key);
    return value && value->is_number() && std::isfinite(value->as_double()) ? std::clamp(value->as_double(), least, most) : usual;
}

}  // namespace

const Fighter* Warfare::draw(float part) const {
    const int all = sum(who);
    float left = std::clamp(part, 0.0f, 0.999999f) * static_cast<float>(all);
    for (const Fighter& each : who) {
        left -= static_cast<float>(each.weight);
        if (each.weight > 0 && left < 0) return &each;
    }
    return nullptr;
}

int Warfare::share(int weight) const {
    const int all = sum(who);
    return all ? static_cast<int>(std::lround(100.0 * weight / all)) : 0;
}

std::vector<Fighter>::iterator Warfare::find(const Toy& toy) {
    return std::find_if(who.begin(), who.end(), [&toy](const Fighter& each) { return each.toy == toy; });
}

Warfare usual_war() {
    Warfare war;
    const auto add = [&war](int oclass, int level, int look, Side side, int weight) {
        if (!annihilation::has_class(oclass, level)) return;
        Toy toy = somebody(oclass, level);
        toy.look = look;
        war.who.push_back({toy, side, weight});
    };
    add(annihilation::kTeamRanger, annihilation::kOnlineLevel, annihilation::kBlueTeam, Side::Friend, 60);
    add(annihilation::kTeamRanger, annihilation::kOnlineLevel, annihilation::kRedTeam, Side::Enemy, 30);
    add(0x16E4, 1, 0, Side::Enemy, 20);     // Two-Eyed Tyhrranoid
    add(0x16BD, 1, 0, Side::Enemy, 20);     // Tyhrranoid
    return war;
}

std::string warfare_text(const Warfare& war) {
    json::Value out = json::Value::object();
    out.set("warfare", kFormat);
    out.set("max_alive", war.alive);
    out.set("interval", static_cast<double>(war.every));
    out.set("per_spawn", war.at_once);
    out.set("min_radius", static_cast<double>(war.least));
    out.set("max_radius", static_cast<double>(war.most));
    json::Value list = json::Value::array();
    for (const Fighter& each : war.who) {
        json::Value one = json::Value::object();
        one.set("what", code_of(each.toy));
        one.set("called", name_of(each.toy));   // for whoever reads the file
        one.set("faction", kSides[static_cast<int>(each.side)]);
        one.set("weight", each.weight);
        list.push_back(std::move(one));
    }
    out.set("npcs", std::move(list));
    return json::dump(out, 1) + "\n";
}

Warfare read_warfare(const std::string& text) {
    json::Value all;
    try {
        all = json::parse(text);
    } catch (const json::Error& error) {
        throw std::runtime_error(error.what());
    }
    if (!all.is_object() || !all.contains("warfare")) throw std::runtime_error("this is not a Warfare setup");
    Warfare war;
    war.alive = static_cast<int>(number(all, "max_alive", war.alive, 1, kAliveMost));
    war.every = static_cast<float>(number(all, "interval", war.every, kWarEveryLeast, kWarEveryMost));
    war.at_once = static_cast<int>(number(all, "per_spawn", war.at_once, 1, 10));
    war.least = static_cast<float>(number(all, "min_radius", war.least, kWarNearLeast, kWarNearMost));
    war.most = std::max(war.least, static_cast<float>(number(all, "max_radius", war.most, kWarNearLeast, kWarNearMost)));
    const json::Value* const list = all.find("npcs");
    if (!list || !list->is_array()) return war;
    for (const json::Value& one : list->elements()) {
        const json::Value* const what = one.is_object() ? one.find("what") : nullptr;
        const auto toy = what && what->is_string() ? toy_of(what->text()) : std::nullopt;
        if (!toy || !toy->lives || only_stands(*toy) || war.who.size() >= kFightersMost || war.find(*toy) != war.who.end()) continue;
        Fighter fighter{*toy, usual_ally(*toy) ? Side::Friend : Side::Enemy, static_cast<int>(number(one, "weight", 50, 0, kWeightMost))};
        if (const json::Value* const side = one.find("faction"); side && side->is_string())
            for (int i = 0; i < 3; ++i)
                if (side->text() == kSides[i]) fighter.side = static_cast<Side>(i);
        war.who.push_back(fighter);
    }
    return war;
}

}  // namespace sandbox
