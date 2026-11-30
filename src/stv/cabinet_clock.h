#pragma once
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>

// Seven SMPC clock registers followed by the host timestamp at SETTIME.
// Keeping the original weekday also supports a date entered with a different weekday.
class CabinetClock {
    static unsigned decimal(uint8_t value) { return 10 * (value >> 4) + (value & 15); }
    static uint8_t bcd(unsigned value) { return uint8_t((value / 10) * 16 + value % 10); }
public:
    std::array<uint8_t, 15> bytes{};

    void set(const uint8_t* registers, uint64_t now) {
        std::copy_n(registers, 7, bytes.begin());
        for (unsigned i = 0; i < 8; ++i) bytes[7 + i] = uint8_t(now >> (8 * i));
    }

    void read(uint8_t* registers, uint64_t now) const {
        using namespace std::chrono;
        const auto date = year(int(decimal(bytes[0]) * 100 + decimal(bytes[1]))) /
                          month(bytes[2] & 15) / day(decimal(bytes[3]));
        if (!date.ok()) return;
        uint64_t anchor = 0;
        for (unsigned i = 0; i < 8; ++i) anchor |= uint64_t(bytes[7 + i]) << (8 * i);
        if (anchor > 253402300799ULL || now > 253402300799ULL) return;
        const auto time = sys_days(date) + hours(decimal(bytes[4])) + minutes(decimal(bytes[5])) +
                          seconds(decimal(bytes[6])) + seconds(int64_t(now) - int64_t(anchor));
        const auto today = floor<days>(time);
        const year_month_day updated(today);
        const hh_mm_ss tod(time - today);
        const int y = int(updated.year());
        if (y < 0 || y > 9999) return;
        const auto weekday = ((bytes[2] >> 4) + (today - sys_days(date)).count() % 7 + 7) % 7;
        registers[0] = bcd(unsigned(y) / 100);
        registers[1] = bcd(unsigned(y) % 100);
        registers[2] = uint8_t(weekday * 16 + unsigned(updated.month()));
        registers[3] = bcd(unsigned(updated.day()));
        registers[4] = bcd(tod.hours().count());
        registers[5] = bcd(tod.minutes().count());
        registers[6] = bcd(tod.seconds().count());
    }
};
