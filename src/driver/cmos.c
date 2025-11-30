#include "header/driver/cmos.h"
#include "header/cpu/portio.h"

// CMOS I/O ports
#define CMOS_ADDRESS_PORT 0x70
#define CMOS_DATA_PORT    0x71

// RTC register numbers
#define RTC_SECONDS 0x00
#define RTC_MINUTES 0x02
#define RTC_HOURS   0x04
#define RTC_DAY     0x07
#define RTC_MONTH   0x08
#define RTC_YEAR    0x09
#define RTC_STATUS_A 0x0A
#define RTC_STATUS_B 0x0B

static uint8_t cmos_read_reg(uint8_t reg) {
    out(CMOS_ADDRESS_PORT, reg);
    return in(CMOS_DATA_PORT);
}

static bool cmos_update_in_progress(void) {
    uint8_t a = cmos_read_reg(RTC_STATUS_A);
    return (a & 0x80) != 0;
}

/* Convert from BCD to binary if necessary (status B bit 2 = 0 => BCD) */
static uint8_t bcd_to_bin(uint8_t v) {
    return (v & 0x0F) + ((v >> 4) * 10);
}

void cmos_read_datetime(struct CMOSDateTime *out) {
    // Wait until update in progress flag is clear
    while (cmos_update_in_progress()) { /* spin */ }

    uint8_t sec = cmos_read_reg(RTC_SECONDS);
    uint8_t min = cmos_read_reg(RTC_MINUTES);
    uint8_t hr  = cmos_read_reg(RTC_HOURS);
    uint8_t day = cmos_read_reg(RTC_DAY);
    uint8_t mon = cmos_read_reg(RTC_MONTH);
    uint8_t yr  = cmos_read_reg(RTC_YEAR);

    uint8_t status_b = cmos_read_reg(RTC_STATUS_B);
    bool is_bcd = !(status_b & 0x04);

    if (is_bcd) {
        sec = bcd_to_bin(sec);
        min = bcd_to_bin(min);
        hr  = bcd_to_bin(hr);
        day = bcd_to_bin(day);
        mon = bcd_to_bin(mon);
        yr  = bcd_to_bin(yr);
    }

    out->seconds = sec;
    out->minutes = min;
    out->hours   = hr;
    out->day     = day;
    out->month   = mon;
    out->year    = yr;
}
