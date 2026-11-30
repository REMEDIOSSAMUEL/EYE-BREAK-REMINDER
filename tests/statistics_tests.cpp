#ifdef _WIN32
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include "../src/windows_services.hpp"
#endif
#include "../src/statistics.hpp"
#include <chrono>
#include <cstdlib>
#include <iostream>

namespace insights = eye::insights;
using eye::Record;
using eye::daysFromCivil;
using insights::Range;
using insights::Period;
using insights::Interval;

namespace {
int checks = 0;
void expect(bool condition, const char* description) {
    if (!condition) {
        std::cerr << "FAIL: " << description << '\n';
        std::exit(1);
    }
    ++checks;
}

std::int64_t stamp(int year, int month, int day, int hour = 0, int minute = 0, int second = 0) {
    return daysFromCivil(year, month, day) * 86400 + hour * 3600 + minute * 60 + second;
}

void statistics() {
    const auto monday = daysFromCivil(2026, 11, 23);
    const auto today = daysFromCivil(2026, 11, 25);
    const auto dataset = eye::insights::project({
        {stamp(2026, 11, 26), true, 20},                // future calendar date
        {stamp(2026, 11, 25, 23, 59, 59), true, 4.75}, // included end of day
        {stamp(2026, 11, 23), true, 15.5},            // included start of week
        {stamp(2026, 11, 22, 23, 59, 59), false, 1},  // previous week
        {stamp(2026, 11, 25, 10), false, 9},
        {stamp(2026, 11, 25, 10, 5), true, 1.25},
        {stamp(2026, 11, 25, 20), false, 0},
        {stamp(2026, 11, 25, 10, 5), true, 1.25},     // another recorded outcome in the same second
        {stamp(2026, 10, 31, 23, 59, 59), false, 3}
    }, eye::utcCalendar);

    const auto empty = insights::summarize({}, {today, today}, 7);
    expect(empty.counts.completed == 0 && empty.counts.skipped == 0 &&
           !empty.counts.completionPercent(), "empty range has zero outcomes and unavailable completion rate");
    expect(empty.buckets.size() == 8, "today stops at current hour with an empty history");
    expect(!insights::Range{}.contains(today) && !insights::validRange({}, today),
           "default range is empty before the first dashboard update");

    const auto hours = insights::summarize(dataset, {today, today}, 22, Period::Today);
    expect(hours.counts.completed == 3 && hours.counts.skipped == 2, "today includes full range of recorded events");
    expect(hours.counts.completionPercent() == 60, "today has three of five recorded outcomes completed");
    expect(hours.counts.completedSeconds == 7.25, "only completed countdown durations are added");
    expect(hours.buckets.size() == 24 && hours.buckets[23].counts.completed == 1 &&
           hours.buckets[10].counts.completed == 2 && hours.buckets[10].counts.skipped == 1 &&
           hours.buckets[20].counts.skipped == 1, "hourly bins include recorded events after a clock change");

    const auto week = insights::periodRange(dataset, Period::ThisWeek, today);
    expect(week.first == monday && week.last == today, "Monday week is clipped to today");
    const auto daily = insights::summarize(dataset, week, 23, Period::ThisWeek);
    expect(daily.interval == Interval::Day && daily.buckets.size() == 3 &&
           daily.buckets[0].counts.completed == 1 && daily.buckets[1].counts.completed == 0 &&
           daily.buckets[2].counts.completed == 3 && daily.buckets[2].counts.skipped == 2,
           "daily chart includes only elapsed dates and reconciles with manual counts");
    expect(daily.counts.completed == 4 && daily.counts.skipped == 2 &&
           daily.counts.completedSeconds == 22.75 && daily.counts.completionPercent() == 67,
           "week uses independently calculated totals and rounds two thirds to 67 percent");
    const auto firstWeekDay = insights::summarize(dataset, {monday, monday}, 3, Period::ThisWeek);
    expect(firstWeekDay.interval == Interval::Day && firstWeekDay.buckets.size() == 1 &&
           firstWeekDay.counts.completionPercent() == 100, "single Monday stays daily and shows 100 percent");

    const auto month = insights::periodRange(dataset, Period::ThisMonth, today);
    expect(month.first == daysFromCivil(2026, 11, 1) && month.last == today, "month is clipped to today");
    const auto monthly = insights::summarize(dataset, month, 23, Period::ThisMonth);
    expect(monthly.buckets.size() == 25 && monthly.counts.completed == 4 &&
           monthly.counts.skipped == 3 && monthly.counts.completionPercent() == 57,
           "month adds prior-week skipped outcome and excludes adjacent months");

    const auto retained = insights::periodRange(dataset, Period::AllTime, today);
    const auto allTime = insights::summarize(dataset, retained, 23, Period::AllTime);
    expect(retained.first == daysFromCivil(2026, 10, 31) && retained.last == today &&
           allTime.interval == Interval::Month && allTime.buckets.size() == 2 &&
           allTime.buckets[0].counts.skipped == 1 && allTime.counts.completed == 4 &&
           allTime.counts.skipped == 4 && allTime.counts.completionPercent() == 50,
           "all-time spans elapsed retained months and excludes a future record");
    const auto skipped = insights::summarize(dataset, {retained.first, retained.first});
    expect(skipped.counts.skipped == 1 && skipped.counts.completed == 0 &&
           skipped.counts.completionPercent() == 0, "all skipped shows zero rather than unavailable");
    expect(!insights::validRange({today + 1, today + 1}, today) &&
           !insights::validRange({today, monday}, today) &&
           insights::validRange({today, today}, today), "inclusive custom range rejects reverse and future dates");
}

void calendar() {
    for (const auto& lengths : {std::pair{2023, 28}, std::pair{2024, 29}}) {
        const int year = lengths.first;
        const auto february = daysFromCivil(year, 2, 1);
        expect(insights::moveMonth(february, 1) - february == lengths.second,
               "common and leap February lengths");
    }
    expect(!insights::dateDay({1900, 2, 29}) && insights::dateDay({2000, 2, 29}) &&
           !insights::dateDay({2026, 4, 31}) && !insights::dateDay({2026, 13, 1}),
           "Gregorian validation rejects invalid leap days and overflow dates");
    const auto december = daysFromCivil(2024, 12, 1);
    const auto january = daysFromCivil(2025, 1, 1);
    expect(insights::moveMonth(december + 30, 1) == january &&
           insights::moveMonth(january + 20, -1) == december && january - december == 31,
           "month navigation and year rollover account for 31-day months");
    expect(insights::moveMonth(daysFromCivil(2026, 4, 21), 1) - daysFromCivil(2026, 4, 1) == 30,
           "month navigation accounts for 30-day months");

    const std::array<insights::Date, 7> firsts{{
        {2026, 6, 1}, {2026, 9, 1}, {2026, 4, 1}, {2026, 1, 1},
        {2026, 5, 1}, {2026, 8, 1}, {2026, 11, 1}
    }};
    for (std::size_t weekday = 0; weekday < firsts.size(); ++weekday) {
        const auto start = *insights::dateDay(firsts[weekday]);
        const auto cells = insights::monthCells(start + 15);
        expect(cells[weekday] == start && cells.back() == cells.front() + 41,
               "Monday-first month grid covers each possible starting weekday");
    }
    const auto august = insights::monthCells(daysFromCivil(2026, 8, 1));
    expect(august[35] == daysFromCivil(2026, 8, 31) && august[36] == daysFromCivil(2026, 9, 1),
           "sixth row includes both in-month and outside-month dates");
    const auto first = daysFromCivil(1, 1, 1);
    const auto last = daysFromCivil(9999, 12, 31);
    for (auto day = first; day <= last; ++day) {
        if (insights::dateDay(insights::dateFromDay(day)) != day) {
            expect(false, "all supported civil dates round-trip");
        }
    }
    expect(true, "all supported civil dates round-trip");
}

void daylightSavingAndCsv() {
    // UK 2026: at 01:00 UTC in March 01:00 local is skipped; at 01:00 UTC
    // in October 01:00 local repeats. All expected local fields below are fixed.
    const auto summerStart = stamp(2026, 3, 29, 1);
    const auto summerEnd = stamp(2026, 10, 25, 1);
    const eye::LocalClock uk = [&](std::int64_t utc) {
        return eye::utcCalendar(utc + (utc >= summerStart && utc < summerEnd ? 3600 : 0));
    };
    const auto events = insights::project({
        {summerStart - 1, true, 18.25}, {summerStart, false, 0},
        {summerEnd - 1800, true, 19.875}, {summerEnd + 1800, false, 7.5},
        {stamp(2026, 6, 30, 22, 59, 59), false, 3},
        {stamp(2026, 6, 30, 23, 0, 5), true, 20}, // event after local midnight, break started before midnight
        {stamp(2026, 7, 1, 22, 59, 59), true, 4.5},
        {stamp(2026, 7, 1, 23), false, 6}
    }, uk);
    const auto march = daysFromCivil(2026, 3, 29);
    const auto october = daysFromCivil(2026, 10, 25);
    const auto july = daysFromCivil(2026, 7, 1);
    const auto shortDay = insights::summarize(events, {march, march});
    expect(shortDay.buckets[0].counts.completed == 1 && shortDay.buckets[1].counts.completed == 0 &&
           shortDay.buckets[1].counts.skipped == 0 && shortDay.buckets[2].counts.skipped == 1,
           "spring-forward records appear in local midnight and 02:00 hours");
    const auto longDay = insights::summarize(events, {october, october});
    expect(longDay.buckets[1].counts.completed == 1 && longDay.buckets[1].counts.skipped == 1,
           "fall overlap retains both UTC outcomes under the shared 01:00 local label");
    const auto selected = insights::summarize(events, {july, july});
    expect(selected.counts.completed == 2 && selected.counts.skipped == 0 && selected.counts.completedSeconds == 24.5,
           "local midnight boundaries attribute completed cross-midnight breaks by terminal event");
    const auto rezoned = insights::project({events[5].record}, eye::utcCalendar);
    expect(rezoned[0].local.day == july - 1, "rebucketing in the current zone preserves the original UTC instant");

    const std::string header = "\xef\xbb\xbf"
        "Timestamp (UTC),Timestamp (local),Outcome,Elapsed break countdown (seconds)\r\n";
    const std::string julyRows =
        "2026-06-30T23:00:05Z,2026-07-01T00:00:05,Completed,20\r\n"
        "2026-07-01T22:59:59Z,2026-07-01T23:59:59,Completed,4.5\r\n";
    const auto octoberCsv = insights::exportCsv(events, {october, october});
    expect(octoberCsv == header +
           "2026-10-25T00:30:00Z,2026-10-25T01:30:00,Completed,19.875\r\n"
           "2026-10-25T01:30:00Z,2026-10-25T01:30:00,Skipped / interrupted,7.5\r\n",
           "export preserves both UTC timestamps, canonical outcomes and exact duration fields");
    expect(insights::exportCsv(events, {july, july}) == header + julyRows,
           "selected date export has exact inclusive contents and UTF-8 BOM");
    expect(insights::exportCsv(events, {july + 2, july + 2}) == header,
           "empty range exports only headers");
    const auto all = insights::exportCsv(events, {march, october});
    expect(std::count(all.begin(), all.end(), '\n') == 9 && all.find(julyRows) != std::string::npos,
           "all retained export includes each row exactly once");
}

void historyCompatibility() {
    const std::string legacy = "1792888200 1 19.875\n1792891800 0 0\n";
    std::vector<Record> records;
    expect(eye::decodeHistory(legacy, records, 1793000000) &&
           records.size() == 2 && records[0].completed && records[0].seconds == 19.875 &&
           !records[1].completed && records[1].seconds == 0 && eye::encodeHistory(records) == legacy,
           "legacy rows round-trip with their original fractional or zero seconds");
    for (const char* invalid : {
        "1792888200 1\n", "1792888200   19.875\n", "1792888200 2 10\n",
        "1792888200 1 -1\n", "1792888200 1 10801\n", "1792888200 1 nan\n",
        "1792888200 1 4 extras\n", "1793090000 1 4\n", "unknown\n"
    }) {
        expect(!eye::decodeHistory(legacy + invalid, records, 1793000000) &&
               eye::encodeHistory(records) == legacy,
               "malformed or unsupported rows cannot silently alter valid in-memory data");
    }
    const auto events = insights::project(records, eye::utcCalendar);
    const auto csv = insights::exportCsv(events, {events.front().local.day, events.back().local.day});
    expect(csv.find("Skipped / interrupted,0\r\n") != std::string::npos &&
           eye::encodeHistory(records) == legacy, "recorded zero survives export and the source format is unchanged");
    const auto signedZero = insights::project({{records.front().at, true, -0.0}}, eye::utcCalendar);
    expect(insights::exportCsv(signedZero, {events.front().local.day, events.front().local.day})
           .find("Completed,0\r\n") != std::string::npos, "signed zero is exported in canonical numeric form");
}

void terminalOutcomes() {
    double monotonic = 0;
    auto wall = stamp(2026, 6, 30, 23, 59, 55);
    const auto before = daysFromCivil(2026, 6, 30);
    eye::Settings settings;
    eye::Engine engine(settings, [&] { return monotonic; }, [&] { return wall; });
    std::vector<Record> records;
    engine.ended = [&](Record record) { records.push_back(record); };
    engine.takeBreak();
    monotonic += 6;
    wall += 6;
    engine.finish(true);
    engine.finish(true);
    engine.finish(false);
    engine.tick();
    expect(records.size() == 1 && records.front().completed && records.front().seconds == 6 &&
           eye::utcCalendar(records.front().at).day == before + 1,
           "repeated terminal callbacks generate one record at its actual outcome date");
    engine.takeBreak();
    engine.snooze(1);
    engine.finish(false);
    expect(records.size() == 1, "snoozed reminder is excluded from outcome counts");
    engine.takeBreak();
    const auto interrupted = engine.save();
    eye::Engine reopened(settings, [&] { return monotonic; }, [&] { return wall; });
    reopened.ended = [&](Record record) { records.push_back(record); };
    expect(reopened.restore(interrupted), "active break checkpoint is readable on relaunch");
    reopened.finish(false);
    reopened.tick();
    expect(records.size() == 1, "relaunch does not turn the interrupted break into a skipped outcome");
    engine.finish(false);
    expect(records.size() == 2 && !records.back().completed, "true skip is counted once");
}

#ifdef _WIN32
void windowsDaylightSaving() {
    DYNAMIC_TIME_ZONE_INFORMATION zone{};
    bool found = false;
    for (DWORD index = 0; EnumDynamicTimeZoneInformation(index, &zone) == ERROR_SUCCESS; ++index) {
        if (std::wcscmp(zone.TimeZoneKeyName, L"GMT Standard Time") == 0) {
            found = true;
            break;
        }
    }
    expect(found && !zone.DynamicDaylightTimeDisabled, "Windows provides its UK daylight-saving zone");
    const auto check = [&](std::int64_t utc, eye::LocalTime expected) {
        const auto local = eye::win::localTimeInZone(utc, &zone);
        expect(local.day == expected.day && local.minute == expected.minute && local.second == expected.second,
               "Windows zone conversion matches independent UK local timestamp");
    };
    const auto spring = daysFromCivil(2026, 3, 29);
    check(stamp(2026, 3, 29, 0, 59, 59), {spring, 59, 59});
    check(stamp(2026, 3, 29, 1), {spring, 120, 0});
    const auto autumn = daysFromCivil(2026, 10, 25);
    check(stamp(2026, 10, 25, 0, 30), {autumn, 90, 0});
    check(stamp(2026, 10, 25, 1, 30), {autumn, 90, 0});
    const auto summer = daysFromCivil(2026, 7, 1);
    check(stamp(2026, 7, 1, 22, 59, 59), {summer, 1439, 59});
    check(stamp(2026, 7, 1, 23), {summer + 1, 0, 0});
}
#endif

void stress() {
    using clock = std::chrono::steady_clock;
    const auto first = daysFromCivil(2020, 1, 1);
    const auto last = daysFromCivil(2026, 12, 31);
    for (const int size : {0, 1, 500, 5000, 10000, 50000}) {
        std::vector<Record> records;
        records.reserve(size);
        for (int i = 0; i < size; ++i) {
            const auto day = first + (i % 2500);
            records.push_back({day * 86400 + i % 86400, i % 2 == 0, 2.25});
        }
        const auto start = clock::now();
        const auto events = insights::project(records, eye::utcCalendar);
        const auto projected = clock::now();
        const auto aggregate = insights::summarize(events, {first, last}, 23, Period::AllTime);
        const auto aggregated = clock::now();
        const auto csv = insights::exportCsv(events, {first, last});
        const auto exported = clock::now();
        const auto completed = static_cast<std::uint64_t>((size + 1) / 2);
        const auto skipped = static_cast<std::uint64_t>(size / 2);
        std::uint64_t chartCompleted = 0, chartSkipped = 0;
        double chartSeconds = 0;
        for (const auto& bin : aggregate.buckets) {
            chartCompleted += bin.counts.completed;
            chartSkipped += bin.counts.skipped;
            chartSeconds += bin.counts.completedSeconds;
        }
        expect(aggregate.buckets.size() == 7 && aggregate.counts.completed == completed &&
               aggregate.counts.skipped == skipped && aggregate.counts.completedSeconds == completed * 2.25 &&
               chartCompleted == completed && chartSkipped == skipped && chartSeconds == completed * 2.25,
               "bounded chart and summary agree with independent counts and duration under stress");
        expect(std::count(csv.begin(), csv.end(), '\n') == size + 1, "large CSV contains all requested rows");
        const auto wholeCalendar = insights::summarize(events, {daysFromCivil(1, 1, 1), daysFromCivil(9999, 12, 31)});
        expect(wholeCalendar.buckets.size() <= 24 && wholeCalendar.counts.completed == completed &&
               wholeCalendar.counts.skipped == skipped, "extreme valid date range bounds chart without dropping records");
        if (size == 50000) {
            const auto history = eye::encodeHistory(records);
            std::vector<Record> retained;
            expect(eye::decodeHistory(history, retained, last * 86400) &&
                   retained.size() == 10000 && retained.front().at == records[40000].at &&
                   retained.back().at == records.back().at, "existing persistence retention remains the latest 10000 rows");
        }
        using ms = std::chrono::duration<double, std::milli>;
        std::cout << size << " records; projection " << ms(projected - start).count()
                  << " ms, aggregation " << ms(aggregated - projected).count()
                  << " ms, export " << ms(exported - aggregated).count()
                  << " ms, CSV " << csv.size() << " bytes\n";
    }
}
} // namespace

int main() {
    statistics();
    calendar();
    daylightSavingAndCsv();
    historyCompatibility();
    terminalOutcomes();
    stress();
#ifdef _WIN32
    windowsDaylightSaving();
#endif
    std::cout << checks << " statistics, calendar, history and CSV checks passed\n";
}
