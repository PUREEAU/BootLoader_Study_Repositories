/*
*********************************************************************************************************
*                                                 MODULE
*********************************************************************************************************
*/
#ifndef __DRV_IIC_H__
#define __DRV_IIC_H__
/*
*********************************************************************************************************
*                                          INCLUDE HEADER FILES
*********************************************************************************************************
*/
#include "stdint.h"
#include "main.h"
/*
*********************************************************************************************************
*                                                 EXTERNS
*********************************************************************************************************
*/
#ifdef DEF_DRV_IIC_MODULE
#define DEF_DRV_IIC_EXT
#else
#define DEF_DRV_IIC_EXT extern
#endif
/*
*********************************************************************************************************
*                                               DATA TYPES
*********************************************************************************************************
*/
typedef struct drv_iic_dev_t {
    GPIO_TypeDef *SclPort;
    uint16_t      SclPin;
    GPIO_TypeDef *SdaPort;
    uint16_t      SdaPin;
} DRV_IIC_DEV_T;
/*
*********************************************************************************************************
*                                           FUNCTION PROTOTYPES
*********************************************************************************************************
*/
DEF_DRV_IIC_EXT const DRV_IIC_DEV_T *Drv_IicGetEepromDev(void);
DEF_DRV_IIC_EXT void Drv_IicInit(const DRV_IIC_DEV_T *dev);
DEF_DRV_IIC_EXT void Drv_IicStart(const DRV_IIC_DEV_T *dev);
DEF_DRV_IIC_EXT void Drv_IicWriteByte(const DRV_IIC_DEV_T *dev,uint8_t byte);
DEF_DRV_IIC_EXT void Drv_IicStop(const DRV_IIC_DEV_T *dev);
DEF_DRV_IIC_EXT uint8_t Drv_IicReadByte(const DRV_IIC_DEV_T *dev);
DEF_DRV_IIC_EXT uint8_t Drv_IicReadAck(const DRV_IIC_DEV_T *dev);
DEF_DRV_IIC_EXT void Drv_IicSendAck(const DRV_IIC_DEV_T *dev);
DEF_DRV_IIC_EXT void Drv_IicSendNoAck(const DRV_IIC_DEV_T *dev);
/*
*********************************************************************************************************
*                                               MODULE END
*********************************************************************************************************
*/
#endif /* __DRV_IIC_H__ */