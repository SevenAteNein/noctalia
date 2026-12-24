#pragma once

// A second, non-Gregorian
// calendar, shown in the clock's tooltip.

#include <cstdint>
#include <string>
#include <string_view>

enum class AuxCalendar : std::uint8_t {
  None,
  Hebrew,
  Islamic,
  Buddhist,
  Julian,
  Japanese,
  FrenchRevolutionary,
};

// The day `isoDate` ("2026-12-05", a Gregorian date) in `calendar`, with its year,
// written the way dates in that calendar usually are in `language` (Noctalia's UI
// language, e.g. "de" or "en-GB"). Empty for AuxCalendar::None or on failure.
std::string formatAuxCalendarDate(AuxCalendar calendar, std::string_view isoDate, std::string_view language);
