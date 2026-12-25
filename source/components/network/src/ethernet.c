// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ethernet.c
//      Purpose :   The board's Ethernet : an IP101, and an address from DHCP.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Starting it takes a while, so a task of its own does that, on core 1. The driver's task and
//      its interrupt stay on the core they are started from, and lwIP's is on core 1 too
//      (sdkconfig.defaults), so the Z80's core has none of it.
//

#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_eth.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "network_module_local.h"

#define PHY_ADDRESS     (1)                                                         // The rest of the pins are ESP-IDF's
#define PHY_RESET_GPIO  (51)                                                        // defaults for this chip.
#define PHY_MDC_GPIO    (31)
#define PHY_MDIO_GPIO   (52)
#define PHY_CLOCK_GPIO  (50)
#define PHY_CONTROL     (0)                                                         // Its registers
#define PHY_AGREE_AGAIN (0x1200)
#define PHY_ADVERTISE   (4)
#define PHY_ALL_SPEEDS  (0x01E1)
#define PHY_NO_SPEEDS   (0x0001)
#define SWITCH_MS       (100)                                                       // How often it sees if it should be on
#define START_CORE      (1)
#define START_PRIORITY  (2)

static volatile NETSTATE state = NET_NOCABLE;
static volatile bool isOn = true;                                                   // What is wanted
static volatile bool isCableIn = true;                                              // (Pretending)
static esp_eth_handle_t handle = NULL;
static char address[16] = "";

/**
 * @brief      The cable has been put in or taken out, or DHCP has answered.
 */
static void _Event(void *unused,esp_event_base_t base,int32_t id,void *data) {
    if (base == ETH_EVENT) {
        if (id == ETHERNET_EVENT_CONNECTED) state = NET_NOADDRESS;
        if (id == ETHERNET_EVENT_DISCONNECTED || id == ETHERNET_EVENT_STOP) { state = NET_NOCABLE;address[0] = '\0'; }
    } else if (id == IP_EVENT_ETH_GOT_IP) {
        snprintf(address,sizeof(address),IPSTR,IP2STR(&((ip_event_got_ip_t *)data)->ip_info.ip));
        state = NET_READY;
        LOG("Network : %s",address);
        NETStartClock();
    } else if (id == IP_EVENT_ETH_LOST_IP) {
        address[0] = '\0';
        if (state == NET_READY) state = NET_NOADDRESS;
    }
}

/**
 * @brief      Start the Ethernet.
 *
 * @return     What went wrong, or ESP_OK
 */
static esp_err_t _StartEthernet(void) {
    esp_err_t error = esp_netif_init();
    if (error == ESP_OK) error = esp_event_loop_create_default();
    if (error != ESP_OK) return error;
    NETSetZone(NETGetZone());
    esp_netif_config_t netifConfig = ESP_NETIF_DEFAULT_ETH();
    esp_netif_t *netif = esp_netif_new(&netifConfig);

    eth_mac_config_t macConfig = ETH_MAC_DEFAULT_CONFIG();
    eth_phy_config_t phyConfig = ETH_PHY_DEFAULT_CONFIG();
    eth_esp32_emac_config_t emacConfig = ETH_ESP32_EMAC_DEFAULT_CONFIG();
    macConfig.flags |= ETH_MAC_FLAG_PIN_TO_CORE;
    phyConfig.phy_addr = PHY_ADDRESS;phyConfig.reset_gpio_num = PHY_RESET_GPIO;
    emacConfig.smi_gpio.mdc_num = PHY_MDC_GPIO;emacConfig.smi_gpio.mdio_num = PHY_MDIO_GPIO;
    emacConfig.clock_config.rmii.clock_mode = EMAC_CLK_EXT_IN;
    emacConfig.clock_config.rmii.clock_gpio = PHY_CLOCK_GPIO;
    esp_eth_mac_t *mac = esp_eth_mac_new_esp32(&emacConfig,&macConfig);
    esp_eth_phy_t *phy = esp_eth_phy_new_ip101(&phyConfig);
    if (netif == NULL || mac == NULL || phy == NULL) return ESP_ERR_NO_MEM;

    esp_eth_config_t config = ETH_DEFAULT_CONFIG(mac,phy);
    error = esp_eth_driver_install(&config,&handle);
    if (error == ESP_OK) error = esp_netif_attach(netif,esp_eth_new_netif_glue(handle));
    if (error == ESP_OK) error = esp_event_handler_register(ETH_EVENT,ESP_EVENT_ANY_ID,_Event,NULL);
    if (error == ESP_OK) error = esp_event_handler_register(IP_EVENT,ESP_EVENT_ANY_ID,_Event,NULL);
    return error;
}

/**
 * @brief      Set whether the PHY offers the other end any speeds, and have them agree again. With
 *             none the link goes down, just as if the cable had come out.
 */
static esp_err_t _OfferSpeeds(bool any) {
    uint32_t speeds = any ? PHY_ALL_SPEEDS : PHY_NO_SPEEDS,control = PHY_AGREE_AGAIN;
    esp_eth_phy_reg_rw_data_t write = { .reg_addr = PHY_ADVERTISE,.reg_value_p = &speeds };
    esp_err_t error = esp_eth_ioctl(handle,ETH_CMD_WRITE_PHY_REG,&write);
    write.reg_addr = PHY_CONTROL;write.reg_value_p = &control;
    return (error == ESP_OK) ? esp_eth_ioctl(handle,ETH_CMD_WRITE_PHY_REG,&write) : error;
}

/**
 * @brief      The task that starts it, and then turns it on and off when that is wanted.
 */
static void _EthernetTask(void *unused) {
    bool isRunning = false,wasCableIn = true;
    esp_err_t error = _StartEthernet();
    while (error == ESP_OK) {
        if (isOn != isRunning) {
            isRunning = !isRunning;
            error = isRunning ? esp_eth_start(handle) : esp_eth_stop(handle);
        }
        if (error == ESP_OK && isCableIn != wasCableIn) { wasCableIn = !wasCableIn;error = _OfferSpeeds(wasCableIn); }
        vTaskDelay(pdMS_TO_TICKS(SWITCH_MS));
    }
    state = NET_BROKEN;
    LOG("The Ethernet doesn't work (%s)",esp_err_to_name(error));
    vTaskDelete(NULL);
}

void NETInitialise(void) {
    static bool isStarted = false;
    if (isStarted) return;
    isStarted = true;
    xTaskCreatePinnedToCore(_EthernetTask,"ethernet",4096,NULL,START_PRIORITY,NULL,START_CORE);
}

void NETSetOn(bool on) { isOn = on; }
bool NETIsOn(void) { return isOn; }
void NETPretendCable(bool in) { isCableIn = in; }
NETSTATE NETGetState(void) { return isOn ? state : NET_OFF; }
const char *NETGetAddress(void) { return (NETGetState() == NET_READY) ? address : ""; }

/**
 * @brief      If it is starting, or is waiting for an address, give it time to. Only the
 *             network's thread can wait.
 *
 * @return     false if there is no network.
 */
bool NETWaitReady(void) {
    uint32_t start = COMClock();
    while (isOn && state != NET_READY && state != NET_BROKEN && COMClock() - start < NET_TIMEOUT) vTaskDelay(pdMS_TO_TICKS(20));
    return NETGetState() == NET_READY;
}
