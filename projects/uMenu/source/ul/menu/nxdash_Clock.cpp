#include <ul/menu/nxdash_Clock.hpp>
#include <ul/ul_Result.hpp>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <strings.h>

extern "C" void __libnx_init_time();

namespace ul::menu::nxdash::clock {

    namespace {

        constexpr Result ResultClockFailed = MAKERESULT(Module_Libnx, LibnxError_IoError);
        constexpr Result ResultNoInternet = MAKERESULT(Module_Libnx, LibnxError_NotFound);

        // Anything earlier than 2025 or later than 2100 is a broken answer, not a time.
        constexpr u64 MinSaneTime = 1735689600ull;   // 2025-01-01
        constexpr u64 MaxSaneTime = 4102444800ull;   // 2100-01-01

        constexpr const char *NtpServers[] = {
            "time.cloudflare.com",
            "time.google.com",
            "pool.ntp.org"
        };

        constexpr const char *HttpServers[] = {
            "www.google.com",
            "www.cloudflare.com",
            "www.microsoft.com"
        };

        bool Resolve(const char *host, const char *port, const int sock_type, sockaddr_in &out_addr) {
            addrinfo hints = {};
            hints.ai_family = AF_INET;
            hints.ai_socktype = sock_type;
            addrinfo *res = nullptr;
            if((getaddrinfo(host, port, &hints, &res) != 0) || (res == nullptr)) {
                return false;
            }
            memcpy(&out_addr, res->ai_addr, sizeof(out_addr));
            freeaddrinfo(res);
            // dns.mitm answers blocked names with 127.0.0.1 / 0.0.0.0: never a time server
            const auto ip = ntohl(out_addr.sin_addr.s_addr);
            if((ip == 0) || ((ip >> 24) == 127)) {
                return false;
            }
            return true;
        }

        bool QueryNtp(const char *host, u64 &out_unix) {
            sockaddr_in addr = {};
            if(!Resolve(host, "123", SOCK_DGRAM, addr)) {
                return false;
            }
            const auto fd = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
            if(fd < 0) {
                return false;
            }

            u8 pkt[48] = {};
            pkt[0] = 0x23;   // LI 0, version 4, mode 3 (client)
            bool ok = false;
            for(u32 attempt = 0; (attempt < 1) && !ok; attempt++) {
                if(::sendto(fd, pkt, sizeof(pkt), 0, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != (ssize_t)sizeof(pkt)) {
                    break;
                }
                pollfd pfd = { .fd = fd, .events = POLLIN, .revents = 0 };
                if(poll(&pfd, 1, 2000) <= 0) {
                    continue;
                }
                u8 resp[48] = {};
                const auto n = ::recv(fd, resp, sizeof(resp), 0);
                if(n < 48) {
                    continue;
                }
                const auto mode = resp[0] & 0x7;
                const auto stratum = resp[1];
                if((mode != 4) || (stratum == 0) || (stratum > 15)) {
                    continue;
                }
                // Transmit timestamp, seconds since 1900 (era 0 until 2036, then it wraps)
                const u64 secs = ((u64)resp[40] << 24) | ((u64)resp[41] << 16) | ((u64)resp[42] << 8) | (u64)resp[43];
                const u64 frac = ((u64)resp[44] << 24) | ((u64)resp[45] << 16) | ((u64)resp[46] << 8) | (u64)resp[47];
                u64 unix_time = (secs >= 2208988800ull) ? (secs - 2208988800ull) : (secs + 4294967296ull - 2208988800ull);
                if(frac >= 0x80000000ull) {
                    unix_time++;
                }
                if((unix_time > MinSaneTime) && (unix_time < MaxSaneTime)) {
                    out_unix = unix_time;
                    ok = true;
                }
            }
            ::close(fd);
            return ok;
        }

        // Days since 1970-01-01 for a civil date (proleptic Gregorian)
        s64 DaysFromCivil(s64 y, const u32 m, const u32 d) {
            y -= (m <= 2) ? 1 : 0;
            const s64 era = ((y >= 0) ? y : (y - 399)) / 400;
            const u32 yoe = (u32)(y - era * 400);
            const u32 doy = (153 * (m + ((m > 2) ? -3 : 9)) + 2) / 5 + d - 1;
            const u32 doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
            return era * 146097 + (s64)doe - 719468;
        }

        // "Date: Thu, 10 Dec 2026 23:35:00 GMT"
        bool ParseHttpDate(const char *text, u64 &out_unix) {
            const char *p = nullptr;
            for(const char *q = text; *q != '\0'; q++) {
                if((q[0] == '\n') && (strncasecmp(q + 1, "date:", 5) == 0)) {
                    p = q + 6;
                    break;
                }
            }
            if(p == nullptr) {
                return false;
            }
            char wday[8] = {};
            char mon[8] = {};
            int day = 0, year = 0, hh = 0, mm = 0, ss = 0;
            if(sscanf(p, " %3s, %d %3s %d %d:%d:%d", wday, &day, mon, &year, &hh, &mm, &ss) != 7) {
                return false;
            }
            constexpr const char *Months[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
            u32 month = 0;
            for(u32 i = 0; i < 12; i++) {
                if(strncasecmp(mon, Months[i], 3) == 0) {
                    month = i + 1;
                    break;
                }
            }
            if((month == 0) || (day < 1) || (day > 31)) {
                return false;
            }
            const auto days = DaysFromCivil(year, month, (u32)day);
            const auto t = days * 86400 + hh * 3600 + mm * 60 + ss;
            if((t <= (s64)MinSaneTime) || (t >= (s64)MaxSaneTime)) {
                return false;
            }
            out_unix = (u64)t;
            return true;
        }

        bool QueryHttp(const char *host, u64 &out_unix) {
            sockaddr_in addr = {};
            if(!Resolve(host, "80", SOCK_STREAM, addr)) {
                return false;
            }
            const auto fd = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
            if(fd < 0) {
                return false;
            }
            bool ok = false;
            do {
                const auto flags = fcntl(fd, F_GETFL, 0);
                fcntl(fd, F_SETFL, flags | O_NONBLOCK);
                if(::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
                    pollfd pfd = { .fd = fd, .events = POLLOUT, .revents = 0 };
                    if(poll(&pfd, 1, 4000) <= 0) {
                        break;
                    }
                    int err = 0;
                    socklen_t len = sizeof(err);
                    if((getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &len) != 0) || (err != 0)) {
                        break;
                    }
                }
                fcntl(fd, F_SETFL, flags);

                char req[192];
                const auto req_len = snprintf(req, sizeof(req), "HEAD / HTTP/1.1\r\nHost: %s\r\nUser-Agent: NXDash\r\nConnection: close\r\n\r\n", host);
                if(::send(fd, req, req_len, 0) != req_len) {
                    break;
                }

                char buf[2048] = {};
                size_t total = 0;
                while(total < sizeof(buf) - 1) {
                    pollfd pfd = { .fd = fd, .events = POLLIN, .revents = 0 };
                    if(poll(&pfd, 1, 4000) <= 0) {
                        break;
                    }
                    const auto n = ::recv(fd, buf + total, sizeof(buf) - 1 - total, 0);
                    if(n <= 0) {
                        break;
                    }
                    total += n;
                    if(strstr(buf, "\r\n\r\n") != nullptr) {
                        break;
                    }
                }
                ok = ParseHttpDate(buf, out_unix);
            } while(false);
            ::close(fd);
            return ok;
        }

        // Writes the user clock through a system port, for when time:a refuses it.
        Result SetUserClockViaPort(const char *port_name, const u64 unix_time) {
            Service time_srv;
            UL_RC_TRY(smGetService(&time_srv, port_name));
            Service clock_srv;
            auto rc = serviceDispatch(&time_srv, 0,
                .out_num_objects = 1,
                .out_objects = &clock_srv
            );
            if(R_SUCCEEDED(rc)) {
                rc = serviceDispatchIn(&clock_srv, 1, unix_time);
                serviceClose(&clock_srv);
            }
            serviceClose(&time_srv);
            return rc;
        }

        // The intro plays once per boot, keyed by "clock minus uptime": after a clock jump, store the new key.
        void RefreshIntroBootMarker() {
            const auto up = (long long)(armTicksToNs(armGetSystemTick()) / 1000000000ull);
            const auto boot = (long long)::time(nullptr) - up;
            if(auto f = fopen("sdmc:/ulaunch/nxdash_intro/.played", "r")) {
                fclose(f);
                if(auto w = fopen("sdmc:/ulaunch/nxdash_intro/.played", "w")) {
                    fprintf(w, "%lld\n", boot);
                    fclose(w);
                }
            }
        }

    }

    std::string FormatNow() {
        u64 now = 0;
        if(R_FAILED(timeGetCurrentTime(TimeType_UserSystemClock, &now))) {
            return "?";
        }
        TimeCalendarTime cal = {};
        TimeCalendarAdditionalInfo info = {};
        if(R_FAILED(timeToCalendarTimeWithMyRule(now, &cal, &info))) {
            return "?";
        }
        char out[48];
        snprintf(out, sizeof(out), "%02d/%02d/%04d  %02d:%02d", cal.day, cal.month, cal.year, cal.hour, cal.minute);
        return out;
    }

    Result GetAutoCorrection(bool &out_enabled) {
        u8 enabled = 0;
        UL_RC_TRY(serviceDispatchOut(timeGetServiceSession(), 100, enabled));
        out_enabled = enabled != 0;
        return ResultSuccess;
    }

    Result SetAutoCorrection(const bool enabled) {
        const u8 in = enabled ? 1 : 0;
        return serviceDispatchIn(timeGetServiceSession(), 101, in);
    }

    Result FetchInternetTime(u64 &out_unix, std::string &out_source) {
        auto status = NifmInternetConnectionStatus_ConnectingUnknown1;
        if(R_FAILED(nifmGetInternetConnectionStatus(nullptr, nullptr, &status)) || (status != NifmInternetConnectionStatus_Connected)) {
            return ResultNoInternet;
        }

        auto rc = socketInitializeDefault();
        if(R_FAILED(rc)) {
            UL_LOG_WARN("[nxdash] clock: socket init failed: 0x%X", rc);
            return rc;
        }

        bool ok = false;
        for(const auto host: NtpServers) {
            if(QueryNtp(host, out_unix)) {
                out_source = host;
                ok = true;
                break;
            }
            UL_LOG_WARN("[nxdash] clock: no NTP answer from %s", host);
        }
        if(!ok) {
            for(const auto host: HttpServers) {
                if(QueryHttp(host, out_unix)) {
                    out_source = std::string(host) + " (HTTP)";
                    ok = true;
                    break;
                }
                UL_LOG_WARN("[nxdash] clock: no HTTP date from %s", host);
            }
        }

        socketExit();
        if(ok) {
            UL_LOG_INFO("[nxdash] clock: %s says %llu", out_source.c_str(), (unsigned long long)out_unix);
        }
        return ok ? ResultSuccess : ResultClockFailed;
    }

    Result SetConsoleTime(const u64 unix_time) {
        // A manual clock: the network correction would otherwise pull it back to the (never synced) network time
        bool auto_on = false;
        if(R_SUCCEEDED(GetAutoCorrection(auto_on)) && auto_on) {
            const auto rc = SetAutoCorrection(false);
            UL_LOG_INFO("[nxdash] clock: auto correction off: 0x%X", rc);
        }

        auto rc = timeSetCurrentTime(TimeType_UserSystemClock, unix_time);
        if(R_FAILED(rc)) {
            UL_LOG_WARN("[nxdash] clock: time:a user clock write failed: 0x%X", rc);
            rc = SetUserClockViaPort("time:s", unix_time);
            if(R_FAILED(rc)) {
                UL_LOG_WARN("[nxdash] clock: time:s user clock write failed: 0x%X", rc);
                rc = SetUserClockViaPort("time:su", unix_time);
            }
        }
        if(R_SUCCEEDED(rc)) {
            __libnx_init_time();
            RefreshIntroBootMarker();
            UL_LOG_INFO("[nxdash] clock: set to %llu", (unsigned long long)unix_time);
        }
        return rc;
    }

    Result LocalToPosix(const int year, const int month, const int day, const int hour, const int minute, u64 &out_unix) {
        TimeCalendarTime cal = {};
        cal.year = (u16)year;
        cal.month = (u8)month;
        cal.day = (u8)day;
        cal.hour = (u8)hour;
        cal.minute = (u8)minute;
        cal.second = 0;
        u64 list[2] = {};
        s32 count = 0;
        UL_RC_TRY(timeToPosixTimeWithMyRule(&cal, list, 2, &count));
        if(count < 1) {
            return ResultClockFailed;
        }
        out_unix = list[0];
        return ResultSuccess;
    }

    Result SetTimeZone(const std::string &name) {
        TimeLocationName loc = {};
        strncpy(loc.name, name.c_str(), sizeof(loc.name) - 1);
        TimeZoneRule *rule = new TimeZoneRule();
        const auto check = timeLoadTimeZoneRule(&loc, rule);
        delete rule;
        UL_RC_TRY(check);
        UL_RC_TRY(timeSetDeviceLocationName(&loc));
        __libnx_init_time();
        RefreshIntroBootMarker();
        return ResultSuccess;
    }

}
