#pragma once

namespace h1::cold {

// Returns the Russian text for an English UI string, or the string itself when there is
// none: numbers, units, names and text that is the same in both languages.
const char* translateRussian(const char* english);

}  // namespace h1::cold
