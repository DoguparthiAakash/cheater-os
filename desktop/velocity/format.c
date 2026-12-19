/* Date and time helpers for the Velocity desktop (no libc). */
#include "velocity.h"

void
vel_civil_from_days(long days, int *year, int *month, int *day)
{
    /* Howard Hinnant's civil_from_days, with 1970-01-01 as day zero. */
    long z = days + 719468;
    long era = (z >= 0 ? z : z - 146096) / 146097;
    unsigned long doe = (unsigned long)(z - era * 146097);
    unsigned long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    long y = (long)yoe + era * 400;
    unsigned long doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    unsigned long mp = (5 * doy + 2) / 153;
    unsigned long d = doy - (153 * mp + 2) / 5 + 1;
    unsigned long m = mp < 10 ? mp + 3 : mp - 9;

    *year = (int)(y + (m <= 2));
    *month = (int)m;
    *day = (int)d;
}

long
vel_minute_of(long epoch)
{
    return epoch / 60;
}

void
vel_format_time(long epoch, int clock24, char *out, int cap)
{
    long sod = epoch % 86400;
    int hour, minute;
    char tmp[16];
    int n = 0;

    if (sod < 0) {
        sod += 86400;
    }
    hour = (int)(sod / 3600);
    minute = (int)((sod % 3600) / 60);

    if (clock24) {
        tmp[n++] = (char)('0' + (hour / 10) % 10);
        tmp[n++] = (char)('0' + hour % 10);
    } else {
        int h12 = hour % 12;
        if (h12 == 0) {
            h12 = 12;
        }
        if (h12 >= 10) {
            tmp[n++] = '1';
            tmp[n++] = (char)('0' + h12 - 10);
        } else {
            tmp[n++] = (char)('0' + h12);
        }
    }
    tmp[n++] = ':';
    tmp[n++] = (char)('0' + minute / 10);
    tmp[n++] = (char)('0' + minute % 10);
    if (!clock24) {
        tmp[n++] = ' ';
        tmp[n++] = hour < 12 ? 'A' : 'P';
        tmp[n++] = 'M';
    }
    tmp[n] = '\0';
    cheater_strncpy(out, tmp, (cheater_size_t)cap);
}

static const char *const day_names[7] = {
    "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"
};
static const char *const month_names[12] = {
    "Jan", "Feb", "Mar", "Apr", "May", "Jun",
    "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
};

void
vel_format_date(long epoch, char *out, int cap)
{
    long days = epoch / 86400;
    int year, month, day;
    long wd;
    char tmp[32];
    char num[8];
    int n = 0;

    if (epoch < 0 && epoch % 86400 != 0) {
        days--;
    }
    wd = (days + 4) % 7;
    if (wd < 0) {
        wd += 7;
    }
    vel_civil_from_days(days, &year, &month, &day);
    (void)year;

    const char *dn = day_names[wd];
    while (*dn) {
        tmp[n++] = *dn++;
    }
    tmp[n++] = ' ';
    const char *mn = month_names[(month - 1) % 12];
    while (*mn) {
        tmp[n++] = *mn++;
    }
    tmp[n++] = ' ';
    cheater_itoa(day, num, 10);
    for (const char *p = num; *p; p++) {
        tmp[n++] = *p;
    }
    tmp[n] = '\0';
    cheater_strncpy(out, tmp, (cheater_size_t)cap);
}

void
vel_format_datetime(long epoch, char *out, int cap)
{
    char date[32];
    char time[32];
    char tmp[80];
    int n = 0;

    vel_format_date(epoch, date, sizeof(date));
    vel_format_time(epoch, 1, time, sizeof(time));
    for (const char *p = date; *p && n < 70; p++) {
        tmp[n++] = *p;
    }
    tmp[n++] = ' ';
    for (const char *p = time; *p && n < 78; p++) {
        tmp[n++] = *p;
    }
    tmp[n] = '\0';
    cheater_strncpy(out, tmp, (cheater_size_t)cap);
}
