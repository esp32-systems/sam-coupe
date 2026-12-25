// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      clock.c
//      Purpose :   The board's clock, set from the network, and the time zone.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The board has no clock that runs while it is off. This is what the real ESP32 does too. (On the
//      PC the time is the PC's own.)
//

#include <stdlib.h>
#include <time.h>
#include "esp_netif_sntp.h"
#include "network_module_local.h"

static const struct { const char *name,*rule; } zones[NET_ZONES] = {                // The rules are POSIX's, for TZ. (settings
    { "UTC","UTC0" },                                                               // keep the number : add any at the end.)
    { "UK","GMT0BST,M3.5.0/1,M10.5.0" },
    { "Central Europe","CET-1CEST,M3.5.0,M10.5.0/3" },
    { "Eastern Europe","EET-2EEST,M3.5.0/3,M10.5.0/4" },
    { "Moscow","MSK-3" },
    { "India","IST-5:30" },
    { "China","CST-8" },
    { "Japan","JST-9" },
    { "Sydney","AEST-10AEDT,M10.1.0,M4.1.0/3" },
    { "New Zealand","NZST-12NZDT,M9.5.0,M4.1.0/3" },
    { "Brazil","<-03>3" },
    { "US Eastern","EST5EDT,M3.2.0,M11.1.0" },
    { "US Central","CST6CDT,M3.2.0,M11.1.0" },
    { "US Mountain","MST7MDT,M3.2.0,M11.1.0" },
    { "US Pacific","PST8PDT,M3.2.0,M11.1.0" }
};
static int zone = NET_ZONE_START;

void NETSetZone(int n) {
    if (n < 0 || n >= NET_ZONES) return;
    zone = n;
    setenv("TZ",zones[n].rule,1);
    tzset();
}

int NETGetZone(void) { return zone; }
const char *NETGetZoneName(void) { return zones[zone].name; }

/**
 * @brief      Set the clock, now and every hour. lwIP's task does it. Call this each time there is
 *             an address : asked for before that it fails, and is a long time trying again.
 */
void NETStartClock(void) {
    static bool isStarted = false;
    if (isStarted) { esp_netif_sntp_start();return; }                               // (It asks again at once)
    isStarted = true;
    esp_sntp_config_t config = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    if (esp_netif_sntp_init(&config) != ESP_OK) LOG("The clock can't be set");
}
