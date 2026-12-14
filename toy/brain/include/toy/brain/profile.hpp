// What the toy remembers about the child after the introduction.
#pragma once

#include <string>

#include "toy/brain/text.hpp"

namespace toy::brain {

struct ChildProfile {
    Lang lang = Lang::Ru;
    std::string childName;   // "Маша"
    std::string toyName;     // the nickname the child gave the toy: "Пушок"
    int age = 0;             // 0: unknown
    std::string colourId;    // nlu.hpp colour id: "blue"
    std::string animal;      // free answer, as said: "котики"
    bool introduced = false; // the whole introduction was finished once

    // Line-based "key=value" UTF-8 text, stable across versions (unknown keys ignored).
    std::string serialize() const;
    static ChildProfile parse(const std::string& text);
};

// Where the profile lives. The simulator and the boards keep it in HAL Storage;
// the house keeps it in its database.
class ProfileStore {
public:
    virtual ~ProfileStore() = default;
    virtual bool load(std::string& text) = 0;
    virtual bool save(const std::string& text) = 0;
    virtual bool clear() = 0;
};

class MemoryProfileStore : public ProfileStore {
public:
    bool load(std::string& text) override {
        if (text_.empty()) return false;
        text = text_;
        return true;
    }
    bool save(const std::string& text) override {
        text_ = text;
        return true;
    }
    bool clear() override {
        text_.clear();
        return true;
    }

private:
    std::string text_;
};

}  // namespace toy::brain
