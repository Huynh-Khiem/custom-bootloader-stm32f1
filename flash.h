#ifndef __FLASH_H
#define __FLASH_H
#include "stm32f1xx_hal.h"
void erase(uint32_t addr);
void flash_write(uint32_t addr,uint8_t *mData, uint16_t len);
void enter_to_application(uint32_t addr);
#endif