#include "time/aux_calendar.h"

#include "i18n/i18n.h"

#include <unicode/dtptngen.h>
#include <unicode/gregocal.h>
#include <unicode/locid.h>
#include <unicode/smpdtfmt.h>
#include <unicode/stringpiece.h>
#include <unicode/timezone.h>
#include <unicode/unistr.h>
#include <unicode/utypes.h>

#include <array>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <utility>

namespace {

  constexpr double kMillisPerDay = 86400000.0;

  std::optional<std::chrono::sys_days> parseIsoDate(std::string_view text) {
    int year = 0;
    unsigned month = 0;
    unsigned day = 0;
    const char* const end = text.data() + text.size();
    auto result = std::from_chars(text.data(), end, year);
    if (result.ec != std::errc{} || result.ptr == end || *result.ptr != '-') {
      return std::nullopt;
    }
    result = std::from_chars(result.ptr + 1, end, month);
    if (result.ec != std::errc{} || result.ptr == end || *result.ptr != '-') {
      return std::nullopt;
    }
    result = std::from_chars(result.ptr + 1, end, day);
    if (result.ec != std::errc{} || result.ptr != end) {
      return std::nullopt;
    }
    const std::chrono::year_month_day date{std::chrono::year{year}, std::chrono::month{month}, std::chrono::day{day}};
    if (!date.ok()) {
      return std::nullopt;
    }
    return std::chrono::sys_days{date};
  }

  // Hebrew, Islamic, Buddhist, Japanese and Julian dates come from ICU. Day, month
  // name and year (and the era, where one is customary) are put in the order the
  // language writes them for that calendar, as CLDR records it: "25. Kislew 5787 AM"
  // in German, "25 Kislev 5787" in English. `calendarKeyword` is ICU's name for the
  // calendar; nullptr means Julian, which ICU keeps as a Gregorian calendar whose
  // switch from the Julian rules never comes.
  std::string icuDate(const char* calendarKeyword, std::chrono::sys_days day, std::string_view language) {
    UErrorCode status = U_ZERO_ERROR;
    icu::Locale locale =
        icu::Locale::forLanguageTag(icu::StringPiece(language.data(), static_cast<int32_t>(language.size())), status);
    if (U_FAILURE(status) || locale.isBogus() || language.empty()) {
      status = U_ZERO_ERROR;
      locale = icu::Locale::getEnglish();
    }
    if (calendarKeyword != nullptr) {
      locale.setKeywordValue("calendar", calendarKeyword, status);
    }
    const std::unique_ptr<icu::DateTimePatternGenerator> generator(
        icu::DateTimePatternGenerator::createInstance(locale, status)
    );
    if (U_FAILURE(status)) {
      return {};
    }
    const icu::UnicodeString pattern = generator->getBestPattern(icu::UnicodeString(u"yMMMMd"), status);
    icu::SimpleDateFormat format(pattern, locale, status);
    if (U_FAILURE(status)) {
      return {};
    }
    if (calendarKeyword == nullptr) {
      auto julian = std::make_unique<icu::GregorianCalendar>(*icu::TimeZone::getGMT(), locale, status);
      julian->setGregorianChange(U_DATE_MAX, status);
      if (U_FAILURE(status)) {
        return {};
      }
      format.adoptCalendar(julian.release());
    } else {
      format.adoptTimeZone(icu::TimeZone::getGMT()->clone());
    }
    // Noon UTC of that day, formatted in UTC: no time zone can move it to the day
    // before or after. (Hebrew and Islamic days begin at sunset; like printed
    // calendars, this gives the date of the daytime.)
    const auto daysSince1970 = static_cast<double>(day.time_since_epoch().count());
    icu::UnicodeString text;
    format.format(daysSince1970 * kMillisPerDay + kMillisPerDay / 2.0, text);
    std::string out;
    text.toUTF8String(out);
    return out;
  }

  // The French Republican ("revolutionary") calendar, which ICU lacks. Year I began
  // on 22 September 1792; each year has twelve months of 30 days, then five
  // complementary days, six in a leap year. Leap years follow Romme's rule, as in
  // Reingold and Dershowitz, "Calendrical Calculations" (the "arithmetic French"
  // calendar): years divisible by 4, except those divisible by 100 but not by 400,
  // and except those divisible by 4000. The calendar as actually used (years I to
  // XIV, until 1805) had its leap years in III, VII and XI instead, so dates before
  // 1806 can be a day off; the clock only ever shows today.
  constexpr std::array<const char*, 12> kFrenchMonths{
      "vendemiaire", "brumaire", "frimaire", "nivose",    "pluviose",  "ventose",
      "germinal",    "floreal",  "prairial", "messidor",  "thermidor", "fructidor",
  };
  constexpr std::array<const char*, 6> kFrenchComplementaryDays{
      "virtue", "talent", "labour", "convictions", "honours", "revolution",
  };

  // Days since 1970-01-01 of 1 Vendémiaire of `frenchYear` (1 or later).
  long long frenchNewYear(long long frenchYear) {
    const long long epoch =
        std::chrono::sys_days{std::chrono::year{1792} / std::chrono::September / 22}.time_since_epoch().count();
    const long long before = frenchYear - 1;
    return epoch + 365 * before + before / 4 - before / 100 + before / 400 - before / 4000;
  }

  // Years in Roman numerals, as the calendar writes them (an CCXXXV).
  std::string romanNumeral(long long value) {
    if (value < 1 || value > 3999) {
      return std::to_string(value);
    }
    constexpr std::array<std::pair<int, const char*>, 13> kNumerals{{
        {1000, "M"},
        {900, "CM"},
        {500, "D"},
        {400, "CD"},
        {100, "C"},
        {90, "XC"},
        {50, "L"},
        {40, "XL"},
        {10, "X"},
        {9, "IX"},
        {5, "V"},
        {4, "IV"},
        {1, "I"},
    }};
    std::string out;
    for (const auto& [amount, letters] : kNumerals) {
      while (value >= amount) {
        out += letters;
        value -= amount;
      }
    }
    return out;
  }

  std::string frenchRevolutionaryDate(std::chrono::sys_days day) {
    const long long today = day.time_since_epoch().count();
    if (today < frenchNewYear(1)) {
      return {};
    }
    // A Romme year lasts 1460969 / 4000 days on average; correct the estimate by one
    // either way if needed.
    long long year = 1 + (today - frenchNewYear(1)) * 4000 / 1460969;
    while (year > 1 && today < frenchNewYear(year)) {
      --year;
    }
    while (today >= frenchNewYear(year + 1)) {
      ++year;
    }
    const long long dayOfYear = today - frenchNewYear(year);
    const auto month = static_cast<std::size_t>(dayOfYear / 30);
    const long long dayOfMonth = dayOfYear % 30 + 1;
    const std::string yearText = romanNumeral(year);
    if (month >= kFrenchMonths.size()) {
      const auto complementary = static_cast<std::size_t>(dayOfMonth - 1);
      if (complementary >= kFrenchComplementaryDays.size()) {
        return {};
      }
      return i18n::tr(
          "time.french-republican.complementary-date", "name",
          i18n::tr(std::string("time.french-republican.complementary-days.") + kFrenchComplementaryDays[complementary]),
          "year", yearText
      );
    }
    return i18n::tr(
        "time.french-republican.date", "day", dayOfMonth, "month",
        i18n::tr(std::string("time.french-republican.months.") + kFrenchMonths[month]), "year", yearText
    );
  }

} // namespace

std::string formatAuxCalendarDate(AuxCalendar calendar, std::string_view isoDate, std::string_view language) {
  if (calendar == AuxCalendar::None) {
    return {};
  }
  const auto day = parseIsoDate(isoDate);
  if (!day.has_value()) {
    return {};
  }
  switch (calendar) {
  case AuxCalendar::None:
    return {};
  case AuxCalendar::Hebrew:
    return icuDate("hebrew", *day, language);
  case AuxCalendar::Islamic:
    // Umm al-Qura, Saudi Arabia's official tables, which most software uses. Where
    // months begin with the sighting of the new moon, the date can differ by a day.
    return icuDate("islamic-umalqura", *day, language);
  case AuxCalendar::Buddhist:
    return icuDate("buddhist", *day, language);
  case AuxCalendar::Japanese:
    return icuDate("japanese", *day, language);
  case AuxCalendar::Julian: {
    const std::string date = icuDate(nullptr, *day, language);
    // "O.S." (Old Style), German "a. St.": how a Julian date is told from a Gregorian one.
    return date.empty() ? date : i18n::tr("time.julian.date", "date", date);
  }
  case AuxCalendar::FrenchRevolutionary:
    return frenchRevolutionaryDate(*day);
  }
  return {};
}
