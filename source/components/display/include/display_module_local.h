// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      display_module_local.h
//      Purpose :   Display : library internals.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

//
//      The ESP32-P4's MIPI DSI (2 lanes) drives the Lontium LT8912B, which turns it into
//      HDMI. The bridge is set up over the board's I2C bus. The DSI PHY is powered from the
//      chip's LDO channel 3, at 2.5V. These are the settings of Olimex's board demo.
//
#define DSI_LANES               (2)
#define DSI_LANE_MBPS           (1500)
#define DSI_PHY_LDO_CHANNEL     (3)
#define DSI_PHY_LDO_MV          (2500)
#define LT8912B_I2C_HZ          (400000)
