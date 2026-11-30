#pragma once
#include "core.hpp"
#include <limits>
#include <locale>
#include <optional>

namespace eye::insights {
using Day = std::int64_t;
struct Date { int year, month, day; };

// Inverse of daysFromCivil (Howard Hinnant's civil_from_days). Arithmetic is on
// Gregorian dates, independently of the duration of a day in the current zone.
inline Date dateFromDay(Day day) {
    const Day shifted = day + 719468;
    const Day era = (shifted >= 0 ? shifted : shifted - 146096) / 146097;
    const auto doe = static_cast<unsigned>(shifted - era * 146097);
    const auto yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const auto doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const int marchMonth = static_cast<int>((5 * doy + 2) / 153);
    const int month = marchMonth + (marchMonth < 10 ? 3 : -9);
    return {static_cast<int>(era * 400 + yoe) + (month <= 2),
            month, static_cast<int>(doy) - (153 * marchMonth + 2) / 5 + 1};
}

inline std::optional<Day> dateDay(Date date) {
    if (date.year < 1 || date.year > 9999 || date.month < 1 || date.month > 12 ||
        date.day < 1 || date.day > 31) return std::nullopt;
    const Day day = daysFromCivil(date.year, date.month, date.day);
    if (dateFromDay(day).month != date.month) return std::nullopt;
    return day;
}

inline Day monthStart(Day day) {
    const auto date = dateFromDay(day);
    return day - date.day + 1;
}

// The result is the first day of the destination month.
inline Day moveMonth(Day day, int offset) {
    const auto date = dateFromDay(day);
    const int month = date.year * 12 + date.month - 1 + offset;
    const int year = (month >= 0 ? month : month - 11) / 12;
    return daysFromCivil(year, month - year * 12 + 1, 1);
}

inline std::array<Day, 42> monthCells(Day day) {
    const Day start = monthStart(day);
    const Day monday = start - LocalTime{start}.weekday();
    std::array<Day, 42> cells{};
    for (std::size_t i = 0; i < cells.size(); ++i) cells[i] = monday + Day(i);
    return cells;
}

struct Range {
    // Both local calendar dates are included. A default range is empty.
    Day first = 0, last = -1;
    bool contains(Day day) const { return first <= day && day <= last; }
};

inline bool validRange(Range dates, Day today) {
    return dates.first >= daysFromCivil(1, 1, 1) &&
           dates.first <= dates.last && dates.last <= std::min(today, daysFromCivil(9999, 12, 31));
}

struct Event { Record record; LocalTime local; };

inline std::vector<Event> project(const std::vector<Record>& records, const LocalClock& local) {
    std::vector<Event> events;
    events.reserve(records.size());
    for (const auto& record : records) events.push_back({record, local(record.at)});
    return events;
}

enum class Period { Today, ThisWeek, ThisMonth, AllTime, Custom };
inline Range periodRange(const std::vector<Event>& events, Period period, Day today) {
    switch (period) {
    case Period::Today: return {today, today};
    case Period::ThisWeek: return {today - LocalTime{today}.weekday(), today};
    case Period::ThisMonth: return {monthStart(today), today};
    case Period::AllTime: {
        Day first = today;
        for (const auto& event : events) first = std::min(first, event.local.day);
        return {first, today};
    }
    case Period::Custom: return {today, today}; // The caller supplies the chosen inclusive dates.
    }
    return {today, today};
}

struct Counts {
    std::uint64_t completed = 0, skipped = 0;
    double completedSeconds = 0;

    void add(const Record& record) {
        if (record.completed) {
            ++completed;
            completedSeconds += record.seconds;
        } else {
            ++skipped;
        }
    }

    std::optional<unsigned> completionPercent() const {
        if (!completed && !skipped) return std::nullopt;
        const double total = static_cast<double>(completed) + static_cast<double>(skipped);
        return static_cast<unsigned>(std::lround(100.0 * static_cast<double>(completed) / total));
    }
};

enum class Interval { Hour, Day, Month, Year };
struct Bucket { Range dates; int hour = -1; Counts counts{}; };
struct Summary { Range dates; Interval interval = Interval::Day; Counts counts{}; std::vector<Bucket> buckets; };

inline Summary summarize(const std::vector<Event>& events, Range dates, int lastHour = 23,
                         Period period = Period::Custom) {
    Summary summary{dates, Interval::Day, {}, {}};
    if (!validRange(dates, daysFromCivil(9999, 12, 31))) return summary;

    const auto first = dateFromDay(dates.first);
    const auto last = dateFromDay(dates.last);
    const int firstMonth = first.year * 12 + first.month;
    const int months = last.year * 12 + last.month - firstMonth + 1;
    constexpr int maxLongBuckets = 24;
    const int yearsPerBucket = (last.year - first.year + maxLongBuckets) / maxLongBuckets;

    if (dates.first == dates.last && (period == Period::Today || period == Period::Custom)) {
        summary.interval = Interval::Hour;
        lastHour = std::clamp(lastHour, 0, 23);
        // A recorded same-day event may appear later on the clock after a time correction.
        for (const auto& event : events) {
            if (event.local.day == dates.first) lastHour = std::max(lastHour, event.local.minute / 60);
        }
        for (int hour = 0; hour <= lastHour; ++hour) summary.buckets.push_back({dates, hour});
    } else if (period != Period::AllTime && dates.last - dates.first < 31) {
        for (Day day = dates.first; day <= dates.last; ++day) summary.buckets.push_back({{day, day}});
    } else if (months <= maxLongBuckets) {
        summary.interval = Interval::Month;
        for (int offset = 0; offset < months; ++offset) {
            const Day start = moveMonth(dates.first, offset);
            const Day end = moveMonth(dates.first, offset + 1) - 1;
            summary.buckets.push_back({{std::max(start, dates.first), std::min(end, dates.last)}});
        }
    } else {
        summary.interval = Interval::Year;
        for (int year = first.year; year <= last.year; year += yearsPerBucket) {
            const Day start = daysFromCivil(year, 1, 1);
            const Day end = daysFromCivil(year + yearsPerBucket, 1, 1) - 1;
            summary.buckets.push_back({{std::max(start, dates.first), std::min(end, dates.last)}});
        }
    }

    for (const auto& event : events) {
        if (!dates.contains(event.local.day)) continue;
        Day index = 0;
        switch (summary.interval) {
        case Interval::Hour: index = event.local.minute / 60; break;
        case Interval::Day: index = event.local.day - dates.first; break;
        case Interval::Month: {
            const auto date = dateFromDay(event.local.day);
            index = date.year * 12 + date.month - firstMonth;
            break;
        }
        case Interval::Year: index = (dateFromDay(event.local.day).year - first.year) / yearsPerBucket; break;
        }
        summary.counts.add(event.record);
        summary.buckets[static_cast<std::size_t>(index)].counts.add(event.record);
    }
    return summary;
}

inline void csvTimestamp(std::ostringstream& out, LocalTime time) {
    const auto date = dateFromDay(time.day);
    out << std::setfill('0') << std::setw(4) << date.year << '-' << std::setw(2) << date.month
        << '-' << std::setw(2) << date.day << 'T' << std::setw(2) << time.minute / 60
        << ':' << std::setw(2) << time.minute % 60 << ':' << std::setw(2) << time.second;
}

inline std::string exportCsv(const std::vector<Event>& events, Range dates) {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << "\xef\xbb\xbf" "Timestamp (UTC),Timestamp (local),Outcome,Elapsed break countdown (seconds)\r\n";
    out << std::setprecision(std::numeric_limits<double>::max_digits10);
    // Every field is a number, an ISO date or a fixed application label.
    // Preserve independently recorded events even when all their fields match.
    for (const auto& event : events) {
        if (!dates.contains(event.local.day)) continue;
        csvTimestamp(out, utcCalendar(event.record.at));
        out << "Z,";
        csvTimestamp(out, event.local);
        out << ',' << (event.record.completed ? "Completed" : "Skipped / interrupted") << ','
            << (event.record.seconds == 0 ? 0.0 : event.record.seconds) << "\r\n";
    }
    return out.str();
}
} // namespace eye::insights
