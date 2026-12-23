// The toy's state as JSON, sent with a grown-up's mark or comment so the daily
// analysis (docs/feedback-reports/PROCEDURE.md) sees what the toy knew and how
// its parts were doing. Shared by the web page and the desktop simulator.
#pragma once

#include <string>

#include "toy/brain/profile.hpp"
#include "toy/core/toy_core.hpp"
#include "toy/hal/hal.hpp"

namespace toy::bridge {

// The child's profile and memories. What the toy keeps for a grown-up only
// (topic "concern": hurt, scared) is counted, never quoted.
std::string profileJson(const brain::ChildProfile& p, const std::string& band);

// Mode, buttons, hearing level, display and power, as the core sees them.
std::string coreJson(const core::CoreStatus& s, const hal::PowerStatus& power, const hal::DisplayInfo& display);

}  // namespace toy::bridge
