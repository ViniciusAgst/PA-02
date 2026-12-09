
#ifndef PINOUT_H
#define PINOUT_H

#include <Arduino.h>

// ======================================
// ENTRADAS - SENSORES MAGNETICOS
// ======================================

const uint8_t SENSOR_MAG_AV_PARAF = 22;
const uint8_t SENSOR_MAG_RT_PARAF = 23;
const uint8_t SENSOR_MAG_AV_PORCA = 24;
const uint8_t SENSOR_MAG_RT_PORCA = 25;
const uint8_t SENSOR_MAG_AV_PARAFSA = 26;
const uint8_t SENSOR_MAG_RT_PARAFSA = 27;
const uint8_t SENSOR_MAG_AV_TERM = 28;
const uint8_t SENSOR_MAG_RT_TERM = 29;
const uint8_t SENSOR_MAG_AV_EXTRATOR = 30;
const uint8_t SENSOR_MAG_RT_EXTRATOR = 31;

// ======================================
// ENTRADAS - SENSORES OPTICOS
// ======================================

const uint8_t SENSOR_OPT_TERM_1 = 30;
const uint8_t SENSOR_OPT_TERM_2 = 31;
const uint8_t SENSOR_OPT_PARAF = 32;
const uint8_t SENSOR_OPT_PORCA = 32;

// ======================================
// ENTRADAS - BOTOES
// ======================================

const uint8_t BTN_START = 40;
const uint8_t BTN_STOP  = 41;
const uint8_t BTN_EMG   = 42;

// ======================================
// SAIDAS - ATUADORES
// ======================================

const uint8_t PISTAO_PARAF = 50;
const uint8_t PISTAO_PORCA = 51;
const uint8_t PISTAO_PARAFSA = 51;
const uint8_t PISTAO_TERM = 51;
const uint8_t PISTAO_EXTRATOR = 51;

const uint8_t VIBRADOR_PARAF = 52;
const uint8_t VIBRADOR_PORCA = 53;
const uint8_t VIBRADOR_TERM_1 = 53;
const uint8_t VIBRADOR_TERM_2 = 53;

// ======================================
// SAIDAS - SINALIZADORES
// ======================================

const uint8_t LED_WORK  = 10;
const uint8_t LED_START = 11;
const uint8_t LED_STOP  = 12;

#endif
