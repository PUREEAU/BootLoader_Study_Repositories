/*
*********************************************************************************************************
*                                                  DRV
*                                              IIC Driver
*                  ****************************************************************
*                  ****************************************************************
*
* LICENSING TERMS:
* ---------------
*               TBD
*
*********************************************************************************************************
*/
/*
*********************************************************************************************************
*                                              IIC Driver
* Filename      : drv_iic.c
* Version       : V2.00.00
* Programmer(s) : PUREEAU
*********************************************************************************************************
* Note(s)       : L2 驱动与器件适配层 - 软件模拟 IIC
*
*********************************************************************************************************
*/
/*
*********************************************************************************************************
*                                              INCLUDE FILES
*********************************************************************************************************
*/
#define DEF_DRV_IIC_MODULE
#include "drv_iic.h"
#include "lib_tick.h"
#include <stddef.h>
/*
*********************************************************************************************************
*                                             LOCAL CONSTANTS
*********************************************************************************************************
*/
/* 板级 EEPROM IIC 设备描述（复用 CubeMX main.h 引脚定义） */
static const DRV_IIC_DEV_T s_eeprom_iic_dev = {
    .SclPort = IIC_SCL_GPIO_Port,
    .SclPin  = IIC_SCL_Pin,
    .SdaPort = IIC_SDA_GPIO_Port,
    .SdaPin  = IIC_SDA_Pin,
};
/*
*********************************************************************************************************
*                                            GLOBAL FUNCTIONS
*********************************************************************************************************
*/

const DRV_IIC_DEV_T *Drv_IicGetEepromDev(void)
{
    return &s_eeprom_iic_dev;
}

void Drv_IicInit(const DRV_IIC_DEV_T *dev)
{
    if (dev == NULL) {
        return;
    }

    HAL_GPIO_WritePin(dev->SclPort,  dev->SclPin, GPIO_PIN_SET);
    HAL_GPIO_WritePin(dev->SdaPort,  dev->SdaPin, GPIO_PIN_SET);
}

void Drv_IicStart(const DRV_IIC_DEV_T *dev){
    HAL_GPIO_WritePin(dev->SdaPort,  dev->SdaPin, GPIO_PIN_SET);
    Lib_TickDelayMs(1);
    HAL_GPIO_WritePin(dev->SclPort,  dev->SclPin, GPIO_PIN_SET);
    Lib_TickDelayMs(1);
    HAL_GPIO_WritePin(dev->SdaPort,  dev->SdaPin, GPIO_PIN_RESET);
    Lib_TickDelayMs(1);
    HAL_GPIO_WritePin(dev->SclPort,  dev->SclPin, GPIO_PIN_RESET);
    Lib_TickDelayMs(1);
}

void Drv_IicWriteByte(const DRV_IIC_DEV_T *dev, uint8_t byte)
{
    for (uint8_t i = 0; i < 8; i++)
    {
        HAL_GPIO_WritePin(dev->SdaPort, dev->SdaPin,
                          (byte & (0x80U >> i)) ? GPIO_PIN_SET : GPIO_PIN_RESET);
        Lib_TickDelayMs(1);
        HAL_GPIO_WritePin(dev->SclPort,  dev->SclPin, GPIO_PIN_SET);
        Lib_TickDelayMs(1);
        HAL_GPIO_WritePin(dev->SclPort,  dev->SclPin, GPIO_PIN_RESET);
        Lib_TickDelayMs(1);
    }
}
void Drv_IicStop(const DRV_IIC_DEV_T *dev)
{
    HAL_GPIO_WritePin(dev->SdaPort,  dev->SdaPin, GPIO_PIN_RESET);
    Lib_TickDelayMs(1);
    HAL_GPIO_WritePin(dev->SclPort,  dev->SclPin, GPIO_PIN_SET);
    Lib_TickDelayMs(1);
    HAL_GPIO_WritePin(dev->SdaPort,  dev->SdaPin, GPIO_PIN_SET);
    Lib_TickDelayMs(1);
}

uint8_t Drv_IicReadByte(const DRV_IIC_DEV_T *dev)
{
    uint8_t byte = 0U;
    HAL_GPIO_WritePin(dev->SdaPort,  dev->SdaPin, GPIO_PIN_SET);
    for (uint8_t i = 0; i < 8; i++)
    {
        HAL_GPIO_WritePin(dev->SclPort,  dev->SclPin, GPIO_PIN_SET);
        if (HAL_GPIO_ReadPin(dev->SdaPort, dev->SdaPin) == GPIO_PIN_SET) {
            byte |= (uint8_t)(0x80U >> i);
        }
        HAL_GPIO_WritePin(dev->SclPort,  dev->SclPin, GPIO_PIN_RESET);
    }
    return byte;
}
uint8_t Drv_IicReadAck(const DRV_IIC_DEV_T *dev)
{
    uint8_t ack;
    HAL_GPIO_WritePin(dev->SdaPort,  dev->SdaPin, GPIO_PIN_SET);
    HAL_GPIO_WritePin(dev->SclPort,  dev->SclPin, GPIO_PIN_SET);
    ack = (HAL_GPIO_ReadPin(dev->SdaPort, dev->SdaPin) == GPIO_PIN_SET) ? 1U : 0U;
    HAL_GPIO_WritePin(dev->SclPort,  dev->SclPin, GPIO_PIN_RESET);
    return ack;
}

void Drv_IicSendAck(const DRV_IIC_DEV_T *dev)
{
    HAL_GPIO_WritePin(dev->SdaPort,  dev->SdaPin, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(dev->SclPort,  dev->SclPin, GPIO_PIN_SET);
    HAL_GPIO_WritePin(dev->SclPort,  dev->SclPin, GPIO_PIN_RESET);
}
void Drv_IicSendNoAck(const DRV_IIC_DEV_T *dev)
{
    HAL_GPIO_WritePin(dev->SdaPort,  dev->SdaPin, GPIO_PIN_SET);
    HAL_GPIO_WritePin(dev->SclPort,  dev->SclPin, GPIO_PIN_SET);
    HAL_GPIO_WritePin(dev->SclPort,  dev->SclPin, GPIO_PIN_RESET);
}

/*
*********************************************************************************************************
*                                               MODULE END
*********************************************************************************************************
*/