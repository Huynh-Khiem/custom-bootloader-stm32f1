#include "flash.h"

void erase(uint32_t addr){
	
	FLASH_EraseInitTypeDef pErase;
	pErase.NbPages=1;
	pErase.PageAddress=addr;
	pErase.TypeErase=FLASH_TYPEERASE_PAGES;
	uint32_t pError;
	HAL_FLASHEx_Erase(&pErase, &pError);


}

void flash_write(uint32_t addr,uint8_t *mData, uint16_t len){
	for(uint32_t i=0; i<len; i+=2){
		
		HAL_FLASH_Program(FLASH_TYPEPROGRAM_HALFWORD,addr +i, *(mData +i) | (uint16_t)*(mData + i +1)<<8);
	}
}

typedef void (*pFunction)(void);

void enter_to_application(uint32_t addr)
{
    HAL_RCC_DeInit();
    HAL_DeInit();

    SCB->SHCSR &= ~(SCB_SHCSR_USGFAULTENA_Msk |
                    SCB_SHCSR_BUSFAULTENA_Msk |
                    SCB_SHCSR_MEMFAULTENA_Msk);

    __set_MSP(*(__IO uint32_t *)addr);

    pFunction app_entry = (pFunction)(*(__IO uint32_t *)(addr + 4));
    app_entry();
}

