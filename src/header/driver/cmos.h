#ifndef _CMOS_H
#define _CMOS_H

#include <stdint.h>

/* CMOS/RTC registers for time */
struct CMOSDateTime {
    uint8_t seconds;
    uint8_t minutes;
    uint8_t hours;
    uint8_t day;
    uint8_t month;
    uint8_t year; /* two-digit year */
};

/* Read current RTC time into provided struct (kernel driver) */
void cmos_read_datetime(struct CMOSDateTime *out);

#endif
