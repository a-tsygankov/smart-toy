#include "toy/brain/profile.hpp"

#include <sstream>

namespace toy::brain {
namespace {
std::string clean(const std::string& v) {
    std::string out;
    for (char c : v) out += (c == '\n' || c == '\r') ? ' ' : c;
    return out;
}
}  // namespace

std::string ChildProfile::serialize() const {
    std::ostringstream o;
    o << "version=1\n"
      << "lang=" << toString(lang) << "\n"
      << "child_name=" << clean(childName) << "\n"
      << "toy_name=" << clean(toyName) << "\n"
      << "age=" << age << "\n"
      << "colour=" << clean(colourId) << "\n"
      << "animal=" << clean(animal) << "\n"
      << "introduced=" << (introduced ? 1 : 0) << "\n";
    return o.str();
}

ChildProfile ChildProfile::parse(const std::string& text) {
    ChildProfile p;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        if (k == "lang") parseLang(v, p.lang);
        else if (k == "child_name") p.childName = v;
        else if (k == "toy_name") p.toyName = v;
        else if (k == "age") p.age = std::atoi(v.c_str());
        else if (k == "colour") p.colourId = v;
        else if (k == "animal") p.animal = v;
        else if (k == "introduced") p.introduced = v == "1";
    }
    return p;
}

}  // namespace toy::brain
