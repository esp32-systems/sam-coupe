// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      common_module_local.h
//      Purpose :   Common include files (library internals)
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#define MAX_UPDATE_FUNCS    (8)                                                     // Max # of updating functions.

//
//      The board's I2C bus, which the LT8912B (HDMI) and the ES8311 (audio) are on.
//
#define I2C_PORT            (1)
#define I2C_SDA_GPIO        (7)
#define I2C_SCL_GPIO        (8)
