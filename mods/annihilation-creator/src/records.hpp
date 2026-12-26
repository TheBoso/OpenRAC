// How often each challenge has been won in the game in progress, kept with the game's saves.
#pragma once

#include <map>
#include <openrac/mod.hpp>
#include <string>
#include <vector>

#include "challenge.hpp"
#include "json.hpp"

namespace annihilation {

class Records {
public:
    // From the mod's load on.
    void follow(openrac::Mod& mod) {
        if (!mod.has_save_data()) return;
        mod.on_save_data([this, &mod] { read(mod.save_data()); });
        read(mod.save_data());
    }

    int wins(const Challenge& challenge) const {
        const auto at = wins_.find(challenge.name);
        return at == wins_.end() ? 0 : at->second;
    }

    void add_win(const openrac::Mod& mod, const Challenge& challenge) {
        ++wins_[challenge.name];
        json::Value wins = json::Value::object();
        for (const auto& [name, count] : wins_) wins.set(name, count);
        json::Value root = json::Value::object();
        root.set("wins", wins);
        const std::string text = json::dump(root);
        if (!mod.save_data_set(text.data(), text.size())) mod.warn("the win could not be kept with the save");
    }

private:
    void read(const std::vector<std::uint8_t>& bytes) {
        wins_.clear();
        if (bytes.empty()) return;
        try {
            const json::Value root = json::parse(std::string(bytes.begin(), bytes.end()));
            const json::Value* wins = root.find("wins");
            if (!wins || !wins->is_object()) return;
            for (const auto& member : wins->members())
                if (const auto count = member.value.as_int64(); count && *count > 0 && *count < 1000000)
                    wins_[member.key] = static_cast<int>(*count);
        } catch (const json::Error&) {
            // Not what this wrote: the counts start again.
        }
    }

    std::map<std::string, int> wins_;
};

}  // namespace annihilation
