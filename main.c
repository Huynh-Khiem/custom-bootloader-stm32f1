
#include "FLASH.h"


#define START_BYTE 0xAA
#define ACK 0x79
#define NACK 0x1F
#define BLOCK_SIZE 256
#define Data_A 41
#define START_PAGE_A 43
#define END_PAGE_A 85
#define Data_B 42
#define START_PAGE_B 86
#define END_PAGE_B 127
#define DEBOUNCE 150
#define REQUEST_APP_A  0xA1
#define REQUEST_APP_B  0xB1
#define FLASH_READY 0xA2

void flash_erase_range_by_page(uint16_t start, uint16_t end)
{
    for (uint32_t page = start; page <= end; page++)
    {
        uint32_t addr = 0x08000000 + page * 1024;
        erase(addr);
    }
}

typedef struct
{

    uint16_t version;

} AppMetadata;
AppMetadata *app_A=(AppMetadata *)(0x08000000 + Data_A * 1024);
AppMetadata *app_B=(AppMetadata *)(0x08000000 + Data_B * 1024);

uint32_t boot_prim(){

    if(app_A->version!=2 && app_A->version!=1 && app_B->version!=1 && app_B->version!=2){

        return 0x08000000 + START_PAGE_A * 1024;
    }
    if(app_A->version ==2){

        return 0x08000000 + START_PAGE_B * 1024;
    }
    if(app_B->version ==2){

        return 0x08000000 + START_PAGE_A * 1024;
    }
    return 0;
}

uint16_t simpleCRC(uint8_t *data, uint16_t len)
{
    uint16_t crc = 0;
    for (uint16_t i = 0; i < len; i++)
    {
        crc += data[i];
    }
    return crc;
}

void send_byte(uint8_t byte)
{
    HAL_UART_Transmit(&huart1, &byte, 1, HAL_MAX_DELAY);
}

uint8_t receive_byte(uint8_t *byte, uint32_t timeout)
{
    return HAL_UART_Receive(&huart1, byte, 1, timeout);
}

uint8_t slot_app;
uint8_t header[3];
uint8_t data[BLOCK_SIZE];
uint8_t crc_buf[2];
uint16_t crc_calc;
uint16_t crc_recv;

void bootloader_loop(uint32_t addr)
{
    HAL_FLASH_Unlock();
    uint16_t check_app;
    while(1){
        if(addr==0x08000000 + START_PAGE_A * 1024)
        {
            send_byte(REQUEST_APP_A);
            if (receive_byte(&slot_app, 5000) != HAL_OK || slot_app != REQUEST_APP_A)
            {
                continue;
            }
            flash_erase_range_by_page(START_PAGE_A , END_PAGE_A );
            check_app=1;
            send_byte(FLASH_READY);
            break;
        }

        if(addr==0x08000000 + START_PAGE_B * 1024)
        {
            send_byte(REQUEST_APP_B);
            if (receive_byte(&slot_app, 5000) != HAL_OK || slot_app != REQUEST_APP_B)
            {
                continue;
            }
            flash_erase_range_by_page(START_PAGE_B , END_PAGE_B );
            check_app=0;
            send_byte(FLASH_READY);
            break;
        }
    }

    uint16_t len;
    for (int b = 0; b < 3; b++)
    {
        header[b] = 0;
    }

    while (1)
    {

        if (receive_byte(&header[0], 5000) != HAL_OK || header[0] != START_BYTE)
        {
            continue;
        }

        if (HAL_UART_Receive(&huart1, &header[1], 2, 1000) != HAL_OK)
        {
            send_byte(NACK);
            continue;
        }

        len = (header[1] << 8) | header[2];
        if (len > BLOCK_SIZE)
        {
            send_byte(NACK);
            continue;
        }

        if (len == 0)
        {
            send_byte(ACK);
            if(check_app){
                erase(0x08000000 + Data_A * 1024);
                erase(0x08000000 + Data_B * 1024);
                HAL_FLASH_Program(FLASH_TYPEPROGRAM_HALFWORD,(uint32_t)app_A, 2);
                HAL_FLASH_Program(FLASH_TYPEPROGRAM_HALFWORD,(uint32_t)app_B, 1);

            }
            else{
                erase(0x08000000 + Data_A * 1024);
                erase(0x08000000 + Data_B * 1024);
                HAL_FLASH_Program(FLASH_TYPEPROGRAM_HALFWORD,(uint32_t)app_B, 2);
                HAL_FLASH_Program(FLASH_TYPEPROGRAM_HALFWORD,(uint32_t)app_A, 1);
            }

            break;
        }

        if (HAL_UART_Receive(&huart1, data, len, 1000) != HAL_OK)
        {
            send_byte(NACK);
            continue;
        }

        if (HAL_UART_Receive(&huart1, crc_buf, 2, 500) != HAL_OK)
        {
            send_byte(NACK);
            continue;
        }

        crc_recv = (crc_buf[0] << 8) | crc_buf[1];
        crc_calc = simpleCRC(data, len);

        if (crc_recv != crc_calc)
        {
            send_byte(NACK);
            continue;
        }

        flash_write(addr, data, len);
        addr += len;

        send_byte(ACK);
    }

    HAL_FLASH_Lock();
}

int main(void)
{
    uint32_t start_time = HAL_GetTick();

    while (1)
    {
        if((HAL_GetTick() - start_time) > 5000){
            if(app_A->version==2){
                enter_to_application(0x08000000 + START_PAGE_A * 1024);
            }
            if(app_B->version==2){
                enter_to_application(0x08000000 + START_PAGE_B * 1024);
            }
        }
        if(HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_0) == 1){
            HAL_Delay(100);
            if(app_A->version==2){
                HAL_FLASH_Unlock();
                erase(0x08000000 + Data_A * 1024);
                erase(0x08000000 + Data_B * 1024);
                HAL_FLASH_Program(FLASH_TYPEPROGRAM_HALFWORD,(uint32_t)app_A, 1);
                HAL_FLASH_Program(FLASH_TYPEPROGRAM_HALFWORD,(uint32_t)app_B, 2);
                HAL_FLASH_Lock();
                enter_to_application(0x08000000 + START_PAGE_B * 1024);

            }
            if(app_B->version==2){
                HAL_FLASH_Unlock();
                erase(0x08000000 + Data_A * 1024);
                erase(0x08000000 + Data_B * 1024);
                HAL_FLASH_Program(FLASH_TYPEPROGRAM_HALFWORD,(uint32_t)app_B, 1);
                HAL_FLASH_Program(FLASH_TYPEPROGRAM_HALFWORD,(uint32_t)app_A, 2);
                HAL_FLASH_Lock();
                enter_to_application(0x08000000 + START_PAGE_A * 1024);
            }

        }

        if(HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_1) == 1){
            HAL_Delay(100);
            uint32_t addr_boot=boot_prim();
            if(addr_boot != 0){
                bootloader_loop(addr_boot);
                enter_to_application(addr_boot);
            }
        }

    }
}
