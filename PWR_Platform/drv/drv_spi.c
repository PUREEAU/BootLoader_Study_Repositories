/*
*********************************************************************************************************
*                                                  DRV
*                                               SPI Driver
*                  ****************************************************************
*                  ****************************************************************
*
* LICENSING TERMS:
* ---------------
*               TBD
*               You can contact us at PUREEAU@qq.com.
*
*********************************************************************************************************
*/
/*
*********************************************************************************************************
*                                               SPI Driver
* Filename      : drv_spi.c
* Version       : V2.00.00
* Programmer(s) : PUREEAU
*********************************************************************************************************
* Note(s)       : L2 驱动与器件适配层 - 软件模拟 SPI Mode 0（CPOL=0, CPHA=0, MSB 在前）
*
*********************************************************************************************************
*/

/*
*********************************************************************************************************
*                                              INCLUDE FILES
*********************************************************************************************************
*/
#define DEF_DRV_SPI_MODULE
#include "drv_spi.h"
#include <stddef.h>

/*
*********************************************************************************************************
*                                             LOCAL CONSTANTS
*********************************************************************************************************
*/
/* 板级外置 Flash SPI 设备描述（复用 CubeMX main.h 引脚定义：SPI_DO 为主机输出 MOSI，SPI_DI 为主机输入 MISO） */
static const DRV_SPI_DEV_T s_extflash_spi_dev = {
    .CsPort   = SPI_CS_GPIO_Port,
    .CsPin    = SPI_CS_Pin,
    .ClkPort  = SPI_CLK_GPIO_Port,
    .ClkPin   = SPI_CLK_Pin,
    .MosiPort = SPI_DO_GPIO_Port,
    .MosiPin  = SPI_DO_Pin,
    .MisoPort = SPI_DI_GPIO_Port,
    .MisoPin  = SPI_DI_Pin,
};

/*
*********************************************************************************************************
*                                            GLOBAL FUNCTIONS
*********************************************************************************************************
*/

const DRV_SPI_DEV_T *Drv_SpiGetExtFlashDev(void)
{
    return &s_extflash_spi_dev;
}

void Drv_SpiInit(const DRV_SPI_DEV_T *dev)
{
    if (dev == NULL) {
        return;
    }

    HAL_GPIO_WritePin(dev->CsPort,  dev->CsPin,  GPIO_PIN_SET);
    HAL_GPIO_WritePin(dev->ClkPort, dev->ClkPin, GPIO_PIN_RESET);
}

/*
    功能：控制片选信号
    参数：active = 1 拉低选中从机；active = 0 拉高释放从机
*/
void Drv_SpiCsCtrl(const DRV_SPI_DEV_T *dev, uint8_t active)
{
    if (dev == NULL) {
        return;
    }

    HAL_GPIO_WritePin(dev->CsPort, dev->CsPin, active ? GPIO_PIN_RESET : GPIO_PIN_SET);
}

uint8_t Drv_SpiTxRxByte(const DRV_SPI_DEV_T *dev, uint8_t tx_byte)
{
    uint8_t i;
    uint8_t rx_byte = 0U;

    if (dev == NULL) {
        return 0xFFU;
    }

    HAL_GPIO_WritePin(dev->ClkPort, dev->ClkPin, GPIO_PIN_RESET);

    for (i = 0U; i < 8U; i++) {
        HAL_GPIO_WritePin(dev->MosiPort, dev->MosiPin,
                          (tx_byte & 0x80U) ? GPIO_PIN_SET : GPIO_PIN_RESET);
        tx_byte <<= 1;

        HAL_GPIO_WritePin(dev->ClkPort, dev->ClkPin, GPIO_PIN_SET);

        rx_byte <<= 1;
        if (HAL_GPIO_ReadPin(dev->MisoPort, dev->MisoPin) == GPIO_PIN_SET) {
            rx_byte |= 0x01U;
        }

        HAL_GPIO_WritePin(dev->ClkPort, dev->ClkPin, GPIO_PIN_RESET);
    }

    return rx_byte;
}

void Drv_SpiWriteBuf(const DRV_SPI_DEV_T *dev, const uint8_t *tx_buf, uint32_t len)
{
    uint32_t i;

    if (dev == NULL || tx_buf == NULL) {
        return;
    }

    for (i = 0U; i < len; i++) {
        (void)Drv_SpiTxRxByte(dev, tx_buf[i]);
    }
}

void Drv_SpiReadBuf(const DRV_SPI_DEV_T *dev, uint8_t *rx_buf, uint32_t len)
{
    uint32_t i;

    if (dev == NULL || rx_buf == NULL) {
        return;
    }

    for (i = 0U; i < len; i++) {
        rx_buf[i] = Drv_SpiTxRxByte(dev, 0xFFU);
    }
}
/*
*********************************************************************************************************
*                                               MODULE END
*********************************************************************************************************
*/
