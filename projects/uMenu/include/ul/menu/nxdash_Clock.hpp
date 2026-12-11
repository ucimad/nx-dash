
#pragma once
#include <switch.h>
#include <string>

// NX Dash: console date and time, without the stock System Settings applet (which can't run under uLaunch).
//  - Sync over the internet: SNTP (UDP 123) against several public servers, falling back to the
//    "Date:" header of a plain HTTP request when the network blocks NTP.
//  - Sets the user clock (the one the console shows), turning the automatic network correction off,
//    since an offline emuMMC never gets Nintendo's network time anyway.
//  - Manual date and time, and the time zone.

namespace ul::menu::nxdash::clock {

    // Current local time as "10/12/2026 23:35".
    std::string FormatNow();

    // Automatic correction of the user clock from the network clock (System Settings > "Synchronize clock via internet").
    Result GetAutoCorrection(bool &out_enabled);
    Result SetAutoCorrection(const bool enabled);

    // Fetches the time from the internet. out_source names the server that answered.
    Result FetchInternetTime(u64 &out_unix, std::string &out_source);

    // Sets the console clock (UTC posix time) and refreshes this process' notion of time.
    Result SetConsoleTime(const u64 unix_time);

    // Local calendar values -> UTC posix time, using the console time zone.
    Result LocalToPosix(const int year, const int month, const int day, const int hour, const int minute, u64 &out_unix);

    // Time zone (e.g. "America/Argentina/Buenos_Aires"). Fails if the name doesn't exist.
    Result SetTimeZone(const std::string &name);

}
