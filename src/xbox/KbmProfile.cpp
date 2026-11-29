// SPDX-License-Identifier: GPL-3.0-only
#include "veyra/xbox/KbmProfile.h"

#include <cctype>
#include <cmath>
#include <cstdlib>
#include <map>

#include <nlohmann/json.hpp>

namespace veyra::xbox::kbm {
namespace {

using json = nlohmann::json;

bool isComment(const std::string& key) { return !key.empty() && key[0] == '_'; }

struct Range { double lo, hi; };

// Reads an optional number into `target`, clamping with a warning.
bool readNumber(const json& object, const char* key, double& target, Range range, const std::string& where,
                ProfileLoad& result) {
    if (!object.contains(key)) return true;
    const auto& v = object[key];
    if (!v.is_number()) { result.error = where + "." + key + " must be a number"; return false; }
    double d = v.get<double>();
    if (!std::isfinite(d)) { result.error = where + "." + key + " must be a finite number"; return false; }
    if (d < range.lo || d > range.hi) {
        const double clamped = d < range.lo ? range.lo : range.hi;
        result.warnings.push_back(where + "." + key + " " + std::to_string(d) + " is out of range; using " + std::to_string(clamped));
        d = clamped;
    }
    target = d;
    return true;
}

bool readBool(const json& object, const char* key, bool& target, const std::string& where, ProfileLoad& result) {
    if (!object.contains(key)) return true;
    if (!object[key].is_boolean()) { result.error = where + "." + key + " must be true or false"; return false; }
    target = object[key].get<bool>();
    return true;
}

void warnUnknown(const json& object, std::initializer_list<const char*> known, const std::string& where, ProfileLoad& result) {
    for (auto it = object.begin(); it != object.end(); ++it) {
        if (isComment(it.key())) continue;
        bool found = false;
        for (const char* k : known) if (it.key() == k) { found = true; break; }
        if (!found) result.warnings.push_back(where + "." + it.key() + " is not a known setting; ignored");
    }
}

std::string lower(std::string s) {
    for (auto& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

} // namespace

ProfileLoad parseProfile(const std::string& text) {
    ProfileLoad result;
    json root;
    try {
        root = json::parse(text, nullptr, true, /*ignore_comments=*/true);
    } catch (const json::parse_error& e) {
        result.error = std::string("not valid JSON: ") + e.what();
        return result;
    }
    if (!root.is_object()) { result.error = "the file must contain one JSON object"; return result; }
    warnUnknown(root, {"format", "version", "name", "mouse", "keyboard", "layers"}, "profile", result);
    if (root.contains("format") && root["format"] != "veyra-xbox-kbm") { result.error = "format must be \"veyra-xbox-kbm\""; return result; }
    if (root.contains("version") && (!root["version"].is_number_integer() || root["version"].get<int>() != 1)) {
        result.error = "version must be 1";
        return result;
    }

    Profile p;
    p.layerNames.clear();
    if (root.contains("name")) {
        if (!root["name"].is_string()) { result.error = "name must be text"; return result; }
        p.name = root["name"].get<std::string>();
    }

    if (root.contains("mouse")) {
        const auto& m = root["mouse"];
        if (!m.is_object()) { result.error = "mouse must be an object"; return result; }
        warnUnknown(m, {"countsPerSecondAtFull", "sensitivityX", "sensitivityY", "sensitivity", "curve", "antiDeadzone",
                        "outerLimit", "minimumSpeed", "windowMs", "invertY"}, "mouse", result);
        auto& s = p.mouse;
        if (m.contains("sensitivity")) {   // one value for both axes; sensitivityX/Y still override it
            double both = 1;
            if (!readNumber(m, "sensitivity", both, {0.01, 100}, "mouse", result)) return result;
            s.sensitivityX = s.sensitivityY = both;
        }
        if (!readNumber(m, "countsPerSecondAtFull", s.countsPerSecondAtFull, {100, 1e6}, "mouse", result) ||
            !readNumber(m, "sensitivityX", s.sensitivityX, {0.01, 100}, "mouse", result) ||
            !readNumber(m, "sensitivityY", s.sensitivityY, {0.01, 100}, "mouse", result) ||
            !readNumber(m, "curve", s.curve, {0.2, 5}, "mouse", result) ||
            !readNumber(m, "antiDeadzone", s.antiDeadzone, {0, 0.9}, "mouse", result) ||
            !readNumber(m, "outerLimit", s.outerLimit, {0.1, 1}, "mouse", result) ||
            !readNumber(m, "minimumSpeed", s.minimumSpeed, {0, 1e6}, "mouse", result) ||
            !readNumber(m, "windowMs", s.windowMs, {1, 100}, "mouse", result) ||
            !readBool(m, "invertY", s.invertY, "mouse", result))
            return result;
    }

    if (root.contains("keyboard")) {
        const auto& k = root["keyboard"];
        if (!k.is_object()) { result.error = "keyboard must be an object"; return result; }
        warnUnknown(k, {"walkScale", "lastPressedWins", "wheelPulseMs"}, "keyboard", result);
        if (!readNumber(k, "walkScale", p.keyboard.walkScale, {0.05, 1}, "keyboard", result) ||
            !readBool(k, "lastPressedWins", p.keyboard.lastPressedWins, "keyboard", result) ||
            !readNumber(k, "wheelPulseMs", p.keyboard.wheelPulseMs, {10, 500}, "keyboard", result))
            return result;
    }

    if (!root.contains("layers") || !root["layers"].is_array() || root["layers"].empty()) {
        result.error = "layers must be a list with at least one layer";
        return result;
    }
    const auto& layers = root["layers"];
    if (layers.size() > kMaxLayers) { result.error = "at most " + std::to_string(kMaxLayers) + " layers"; return result; }

    // Names first, so a binding can point at a later layer.
    std::map<std::string, uint8_t> byName;
    for (size_t i = 0; i < layers.size(); ++i) {
        const auto& layer = layers[i];
        const std::string where = "layers[" + std::to_string(i) + "]";
        if (!layer.is_object()) { result.error = where + " must be an object"; return result; }
        std::string name = "Layer " + std::to_string(i);
        if (layer.contains("name")) {
            if (!layer["name"].is_string()) { result.error = where + ".name must be text"; return result; }
            name = layer["name"].get<std::string>();
        }
        if (!byName.emplace(lower(name), uint8_t(i)).second) { result.error = "two layers are named \"" + name + "\""; return result; }
        p.layerNames.push_back(name);
    }

    std::vector<Input> inputs;
    for (size_t i = 0; i < layers.size(); ++i) {
        const auto& layer = layers[i];
        const std::string where = "layer \"" + p.layerNames[i] + "\"";
        warnUnknown(layer, {"name", "bindings", "labels"}, "layers[" + std::to_string(i) + "]", result);
        // What each controller input does in the game: { "A": "Jump / climb" }. Unknown names only warn.
        p.labels.resize(layers.size());
        if (layer.contains("labels")) {
            const auto& labels = layer["labels"];
            if (!labels.is_object()) { result.error = where + ": labels must be an object"; return result; }
            for (auto it = labels.begin(); it != labels.end(); ++it) {
                if (isComment(it.key())) continue;
                Output o;
                if (!outputFromName(it.key(), o)) { result.warnings.push_back(where + ": label for unknown controller input \"" + it.key() + "\" ignored"); continue; }
                if (!it.value().is_string()) { result.error = where + ": the label for \"" + it.key() + "\" must be text"; return result; }
                p.labels[i][o] = it.value().get<std::string>();
            }
        }
        if (!layer.contains("bindings")) continue;
        const auto& bindings = layer["bindings"];
        if (!bindings.is_object()) { result.error = where + ": bindings must be an object"; return result; }
        for (auto it = bindings.begin(); it != bindings.end(); ++it) {
            if (isComment(it.key())) continue;
            if (!inputsFromName(it.key(), inputs)) { result.error = where + ": unknown key or button \"" + it.key() + "\""; return result; }
            std::vector<std::string> targets;
            if (it.value().is_string()) targets.push_back(it.value().get<std::string>());
            else if (it.value().is_array()) {
                for (const auto& t : it.value()) {
                    if (!t.is_string()) { result.error = where + ": \"" + it.key() + "\" lists something that is not text"; return result; }
                    targets.push_back(t.get<std::string>());
                }
            } else if (it.value().is_null()) {
                targets.push_back("None");   // explicitly unbound in this layer (hides the base binding)
            } else { result.error = where + ": \"" + it.key() + "\" must be a controller input name or a list of them"; return result; }

            for (const auto& target : targets) {
                Binding b;
                b.layer = uint8_t(i);
                const auto colon = target.find(':');
                const std::string head = lower(target.substr(0, colon));
                if (head == "togglelayer" || head == "holdlayer" || head == "setlayer") {
                    if (colon == std::string::npos) { result.error = where + ": \"" + target + "\" needs a layer, like ToggleLayer:Vehicle"; return result; }
                    const std::string ref = target.substr(colon + 1);
                    uint8_t arg = 0;
                    if (const auto found = byName.find(lower(ref)); found != byName.end()) arg = found->second;
                    else {
                        char* end = nullptr;
                        const long n = std::strtol(ref.c_str(), &end, 10);
                        if (ref.empty() || *end || n < 0 || n >= long(layers.size())) { result.error = where + ": no layer \"" + ref + "\""; return result; }
                        arg = uint8_t(n);
                    }
                    if (arg == 0 && head != "setlayer") { result.error = where + ": the base layer is always active; \"" + target + "\" has no effect"; return result; }
                    b.output = head == "togglelayer" ? Output::LayerToggle : head == "holdlayer" ? Output::LayerHold : Output::LayerSet;
                    b.arg = arg;
                } else if (lower(target) == "none") {
                    b.output = Output::Unbound;
                } else if (!outputFromName(target, b.output)) {
                    result.error = where + ": unknown controller input \"" + target + "\" for \"" + it.key() + "\"";
                    return result;
                }
                for (const auto& input : inputs) {
                    b.input = input;
                    p.bindings.push_back(b);
                }
            }
        }
    }

    result.profile = std::move(p);
    result.ok = true;
    return result;
}

std::string profileToJson(const Profile& p) {
    json root;
    root["format"] = "veyra-xbox-kbm";
    root["version"] = 1;
    root["name"] = p.name;
    root["mouse"] = {
        {"countsPerSecondAtFull", p.mouse.countsPerSecondAtFull}, {"sensitivityX", p.mouse.sensitivityX},
        {"sensitivityY", p.mouse.sensitivityY}, {"curve", p.mouse.curve}, {"antiDeadzone", p.mouse.antiDeadzone},
        {"outerLimit", p.mouse.outerLimit}, {"minimumSpeed", p.mouse.minimumSpeed}, {"windowMs", p.mouse.windowMs},
        {"invertY", p.mouse.invertY}};
    root["keyboard"] = {{"walkScale", p.keyboard.walkScale}, {"lastPressedWins", p.keyboard.lastPressedWins},
                        {"wheelPulseMs", p.keyboard.wheelPulseMs}};
    json layers = json::array();
    for (size_t i = 0; i < p.layerNames.size(); ++i) {
        json bindings = json::object();
        for (const auto& b : p.bindings) {
            if (size_t(b.layer) != i) continue;
            std::string target;
            if (b.output == Output::LayerToggle || b.output == Output::LayerHold || b.output == Output::LayerSet) {
                const char* verb = b.output == Output::LayerToggle ? "ToggleLayer:" : b.output == Output::LayerHold ? "HoldLayer:" : "SetLayer:";
                if (size_t(b.arg) >= p.layerNames.size()) target = "None";
                else target = verb + p.layerNames[b.arg];
            } else if (b.output == Output::Unbound) target = "None";
            else target = outputName(b.output);
            const std::string key = inputName(b.input);
            auto& slot = bindings[key];
            if (slot.is_null()) slot = target;
            else if (slot.is_string()) slot = json::array({slot.get<std::string>(), target});
            else slot.push_back(target);
        }
        json layer = {{"name", p.layerNames[i]}, {"bindings", bindings}};
        if (i < p.labels.size() && !p.labels[i].empty()) {
            json labels = json::object();
            for (const auto& [o, text] : p.labels[i]) labels[outputName(o)] = text;
            layer["labels"] = labels;
        }
        layers.push_back(layer);
    }
    root["layers"] = layers;
    return root.dump(2);
}

} // namespace veyra::xbox::kbm
