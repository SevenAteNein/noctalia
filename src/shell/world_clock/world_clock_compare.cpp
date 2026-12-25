#include "shell/world_clock/world_clock_compare.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <format>
#include <numbers>

namespace world_clock {

  namespace {

    bool allDigits(std::string_view text) {
      return !text.empty() && std::ranges::all_of(text, [](char c) { return c >= '0' && c <= '9'; });
    }

    int toInt(std::string_view digits) {
      int value = 0;
      for (const char c : digits) {
        value = value * 10 + (c - '0');
      }
      return value;
    }

    // One half of a coordinate: a sign, `degreeDigits` digits of degrees, two of minutes, maybe two of seconds.
    std::optional<double> parseAngle(std::string_view text, std::size_t degreeDigits) {
      if (text.empty() || (text[0] != '+' && text[0] != '-')) {
        return std::nullopt;
      }
      const std::string_view digits = text.substr(1);
      if (!allDigits(digits) || (digits.size() != degreeDigits + 2 && digits.size() != degreeDigits + 4)) {
        return std::nullopt;
      }
      double value = toInt(digits.substr(0, degreeDigits)) + toInt(digits.substr(degreeDigits, 2)) / 60.0;
      if (digits.size() == degreeDigits + 4) {
        value += toInt(digits.substr(degreeDigits + 2)) / 3600.0;
      }
      return text[0] == '-' ? -value : value;
    }

    double normalized(double value, double range) {
      const double rest = std::fmod(value, range);
      return rest < 0.0 ? rest + range : rest;
    }

    double radians(double degrees) { return degrees * std::numbers::pi / 180.0; }
    double degrees(double radians) { return radians * 180.0 / std::numbers::pi; }

    // UTC hour of the sunrise or sunset, for a zenith of 90.833 degrees (refraction and the sun's radius).
    std::optional<double> sunUtcHour(int dayOfYear, const Coordinate& place, bool sunrise) {
      const double longitudeHour = place.longitude / 15.0;
      const double approximate = dayOfYear + ((sunrise ? 6.0 : 18.0) - longitudeHour) / 24.0;
      const double anomaly = 0.9856 * approximate - 3.289;
      const double trueLongitude = normalized(
          anomaly + 1.916 * std::sin(radians(anomaly)) + 0.020 * std::sin(radians(2.0 * anomaly)) + 282.634, 360.0
      );
      double ascension = normalized(degrees(std::atan(0.91764 * std::tan(radians(trueLongitude)))), 360.0);
      ascension += std::floor(trueLongitude / 90.0) * 90.0 - std::floor(ascension / 90.0) * 90.0;
      ascension /= 15.0;
      const double sinDeclination = 0.39782 * std::sin(radians(trueLongitude));
      const double cosDeclination = std::cos(std::asin(sinDeclination));
      const double cosHour = (std::cos(radians(90.833)) - sinDeclination * std::sin(radians(place.latitude)))
          / (cosDeclination * std::cos(radians(place.latitude)));
      if (cosHour < -1.0 || cosHour > 1.0) {
        return std::nullopt;
      }
      double hourAngle = degrees(std::acos(cosHour));
      if (sunrise) {
        hourAngle = 360.0 - hourAngle;
      }
      const double localMean = hourAngle / 15.0 + ascension - 0.06571 * approximate - 6.622;
      return normalized(localMean - longitudeHour, 24.0);
    }

    char folded(char c) {
      if (c >= 'A' && c <= 'Z') {
        return static_cast<char>(c - 'A' + 'a');
      }
      return c == '_' ? ' ' : c;
    }

    std::string foldedText(std::string_view text) {
      std::string out(text);
      std::ranges::transform(out, out.begin(), folded);
      return out;
    }

  } // namespace

  std::optional<int> parseOffsetMinutes(std::string_view offset) {
    if (offset.size() != 5 || (offset[0] != '+' && offset[0] != '-') || !allDigits(offset.substr(1))) {
      return std::nullopt;
    }
    const int minutes = toInt(offset.substr(1, 2)) * 60 + toInt(offset.substr(3, 2));
    return offset[0] == '-' ? -minutes : minutes;
  }

  std::string differenceAmount(int minutes) {
    const int size = std::abs(minutes);
    if (size < 60) {
      return std::format("{} min", size);
    }
    return size % 60 == 0 ? std::format("{} h", size / 60) : std::format("{}:{:02} h", size / 60, size % 60);
  }

  bool formatIs12Hour(std::string_view format) {
    for (std::size_t i = 0; i < format.size(); ++i) {
      if (format[i] != '%') {
        continue;
      }
      std::size_t j = i + 1;
      while (j < format.size() && std::string_view{"-_0^#EO"}.contains(format[j])) {
        ++j;
      }
      if (j < format.size() && std::string_view{"IlpPr"}.contains(format[j])) {
        return true;
      }
      i = j;
    }
    return false;
  }

  bool isWorkHour(int hour, int start, int end) {
    return start <= end ? hour >= start && hour < end : hour >= start || hour < end;
  }

  std::optional<Coordinate> parseCoordinate(std::string_view text) {
    const auto split = text.find_first_of("+-", 1);
    if (split == std::string_view::npos) {
      return std::nullopt;
    }
    const auto latitude = parseAngle(text.substr(0, split), 2);
    const auto longitude = parseAngle(text.substr(split), 3);
    if (!latitude.has_value() || !longitude.has_value()) {
      return std::nullopt;
    }
    return Coordinate{.latitude = *latitude, .longitude = *longitude};
  }

  void parseZoneTab(std::string_view text, Coordinates& into) {
    while (!text.empty()) {
      const auto end = text.find('\n');
      std::string_view line = text.substr(0, end);
      text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
      if (line.ends_with('\r')) {
        line.remove_suffix(1);
      }
      if (line.empty() || line.starts_with('#')) {
        continue;
      }
      // country codes, coordinates, zone, maybe a comment
      const auto first = line.find('\t');
      const auto second = first == std::string_view::npos ? first : line.find('\t', first + 1);
      if (second == std::string_view::npos) {
        continue;
      }
      const std::string_view zone = line.substr(second + 1, line.find('\t', second + 1) - second - 1);
      const auto place = parseCoordinate(line.substr(first + 1, second - first - 1));
      if (place.has_value() && !zone.empty()) {
        into.try_emplace(std::string(zone), *place);
      }
    }
  }

  std::optional<SunTimes> sunTimes(int dayOfYear, const Coordinate& place, int offsetMinutes) {
    const auto rise = sunUtcHour(dayOfYear, place, true);
    const auto set = sunUtcHour(dayOfYear, place, false);
    if (!rise.has_value() || !set.has_value()) {
      return std::nullopt;
    }
    const auto local = [offsetMinutes](double utcHour) {
      return static_cast<int>(normalized(std::round(utcHour * 60.0) + offsetMinutes, 24.0 * 60.0));
    };
    return SunTimes{.sunrise = local(*rise), .sunset = local(*set)};
  }

  std::vector<std::string>
  filterZones(const std::vector<std::string>& zones, std::string_view query, std::size_t limit) {
    std::string wanted = foldedText(query);
    wanted.erase(0, std::min(wanted.find_first_not_of(' '), wanted.size()));
    wanted.erase(wanted.find_last_not_of(' ') + 1);
    std::vector<std::string> out;
    for (const auto& zone : zones) {
      if (out.size() >= limit) {
        break;
      }
      if (foldedText(zone).contains(wanted)) {
        out.push_back(zone);
      }
    }
    return out;
  }

} // namespace world_clock
