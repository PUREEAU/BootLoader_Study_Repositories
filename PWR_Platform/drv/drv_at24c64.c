/*
*********************************************************************************************************
*                                                  DRV
*                                             AT24C64 Driver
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
*                                             AT24C64 Driver
* Filename      : drv_at24c64.c
* Version       : V2.00.00
* Programmer(s) : PUREEAU
*********************************************************************************************************
* Note(s)       : L2 驱动与器件适配层 - AT24C64 8KB I2C EEPROM 协议驱动
*                 1. 通过 L2 drv_iic 设备句柄收发数据，与具体引脚/软硬 IIC 解耦
*                 2. 通过 L3 lib_tick 进行写周期 ACK 轮询超时判断，替代裸死循环
*                 3. 驱动层严禁直接调用 printf，统一通过错误码向上层回报
*
*********************************************************************************************************
*/
/*
*********************************************************************************************************
*                                              INCLUDE FILES
*********************************************************************************************************
*/
#define DEF_DRV_AT24C64_MODULE
#include "drv_at24c64.h"
#include "drv_iic.h"
#include "lib_tick.h"
#include <stddef.h>
/*
*********************************************************************************************************
*                                              LOCAL DEFINES
*********************************************************************************************************
*/
/* AT24C64 I2C 器件地址（A2=A1=A0=0） */
#define AT24C64_DEV_ADDR_WR             (0xA0U)
#define AT24C64_DEV_ADDR_RD             (0xA1U)

/* 内部写周期超时时间（ms，Datasheet tWR 最大 5ms，留 4 倍余量） */
#define AT24C64_TIMEOUT_WR_MS           (20UL)
/*
*********************************************************************************************************
*                                         LOCAL GLOBAL VARIABLES
*********************************************************************************************************
*/
static const DRV_IIC_DEV_T *s_at24c64_iic_dev = NULL;
static uint8_t              s_at24c64_inited  = 0U;
/*
*********************************************************************************************************
*                                        LOCAL FUNCTION PROTOTYPES
*********************************************************************************************************
*/
static int Drv_At24c64WriteByteAck(uint8_t byte);
static int Drv_At24c64WaitWriteDone(uint32_t timeout_ms);
static int Drv_At24c64PageWrite(uint16_t addr, const uint8_t *buf, uint32_t len);

/*
*********************************************************************************************************
*                                            LOCAL FUNCTIONS
*********************************************************************************************************
*/

/*
    功能：发送单字节并校验从机 ACK（0=ACK，非 0=NACK）
*/
static int Drv_At24c64WriteByteAck(uint8_t byte)
{
    Drv_IicWriteByte(s_at24c64_iic_dev, byte);
    if (Drv_IicReadAck(s_at24c64_iic_dev) != 0U) {
        return DRV_AT24C64_ERR_NACK;
    }

    return DRV_AT24C64_OK;
}
/*
    功能：ACK 轮询等待 EEPROM 内部烧录完成，带防溢出毫秒超时
*/
static int Drv_At24c64WaitWriteDone(uint32_t timeout_ms)
{
    uint32_t start_ms = Lib_TickGetMs();
    uint8_t  ack;

    while (1) {
        Drv_IicStart(s_at24c64_iic_dev);
        Drv_IicWriteByte(s_at24c64_iic_dev, AT24C64_DEV_ADDR_WR);
        ack = Drv_IicReadAck(s_at24c64_iic_dev);
        Drv_IicStop(s_at24c64_iic_dev);

        if (ack == 0U) {
            return DRV_AT24C64_OK;
        }

        if (Lib_TickIsTimeout(start_ms, timeout_ms)) {
            return DRV_AT24C64_ERR_TIMEOUT;
        }
    }
}
/*
    功能：单页写入（调用方保证不跨 32B 页边界）
*/
static int Drv_At24c64PageWrite(uint16_t addr, const uint8_t *buf, uint32_t len)
{
    uint32_t i;
    int      ret;

    if (buf == NULL || len == 0U || len > DEF_DRV_AT24C64_PAGE_SIZE) {
        return DRV_AT24C64_ERR_PARAM;
    }

    Drv_IicStart(s_at24c64_iic_dev);

    ret = Drv_At24c64WriteByteAck(AT24C64_DEV_ADDR_WR);
    if (ret != DRV_AT24C64_OK) {
        Drv_IicStop(s_at24c64_iic_dev);
        return ret;
    }

    ret = Drv_At24c64WriteByteAck((uint8_t)((addr >> 8) & 0xFFU));
    if (ret != DRV_AT24C64_OK) {
        Drv_IicStop(s_at24c64_iic_dev);
        return ret;
    }

    ret = Drv_At24c64WriteByteAck((uint8_t)(addr & 0xFFU));
    if (ret != DRV_AT24C64_OK) {
        Drv_IicStop(s_at24c64_iic_dev);
        return ret;
    }

    for (i = 0U; i < len; i++) {
        ret = Drv_At24c64WriteByteAck(buf[i]);
        if (ret != DRV_AT24C64_OK) {
            Drv_IicStop(s_at24c64_iic_dev);
            return ret;
        }
    }

    Drv_IicStop(s_at24c64_iic_dev);

    return Drv_At24c64WaitWriteDone(AT24C64_TIMEOUT_WR_MS);
}
/*
*********************************************************************************************************
*                                            GLOBAL FUNCTIONS
*********************************************************************************************************
*/

int Drv_At24c64Init(void)
{
    uint8_t ack;

    s_at24c64_inited  = 0U;
    s_at24c64_iic_dev = Drv_IicGetEepromDev();
    if (s_at24c64_iic_dev == NULL) {
        return DRV_AT24C64_ERR_PARAM;
    }

    Drv_IicInit(s_at24c64_iic_dev);

    /* 在位探测：发送器件写地址确认从机应答 */
    Drv_IicStart(s_at24c64_iic_dev);
    Drv_IicWriteByte(s_at24c64_iic_dev, AT24C64_DEV_ADDR_WR);
    ack = Drv_IicReadAck(s_at24c64_iic_dev);
    Drv_IicStop(s_at24c64_iic_dev);

    if (ack != 0U) {
        return DRV_AT24C64_ERR_NACK;
    }

    s_at24c64_inited = 1U;
    return DRV_AT24C64_OK;
}
int Drv_At24c64Read(uint16_t addr, uint8_t *buf, uint32_t len)
{
    uint32_t i;
    int      ret;

    if (!s_at24c64_inited) {
        return DRV_AT24C64_ERR_NOT_INIT;
    }
    if (buf == NULL) {
        return DRV_AT24C64_ERR_PARAM;
    }
    if (len == 0U) {
        return DRV_AT24C64_OK;
    }
    if ((uint32_t)addr >= DEF_DRV_AT24C64_SIZE ||
        len > (DEF_DRV_AT24C64_SIZE - (uint32_t)addr)) {
        return DRV_AT24C64_ERR_PARAM;
    }

    Drv_IicStart(s_at24c64_iic_dev);

    ret = Drv_At24c64WriteByteAck(AT24C64_DEV_ADDR_WR);
    if (ret != DRV_AT24C64_OK) {
        Drv_IicStop(s_at24c64_iic_dev);
        return ret;
    }

    ret = Drv_At24c64WriteByteAck((uint8_t)((addr >> 8) & 0xFFU));
    if (ret != DRV_AT24C64_OK) {
        Drv_IicStop(s_at24c64_iic_dev);
        return ret;
    }

    ret = Drv_At24c64WriteByteAck((uint8_t)(addr & 0xFFU));
    if (ret != DRV_AT24C64_OK) {
        Drv_IicStop(s_at24c64_iic_dev);
        return ret;
    }

    /* Repeated Start 切换为读方向 */
    Drv_IicStart(s_at24c64_iic_dev);
    ret = Drv_At24c64WriteByteAck(AT24C64_DEV_ADDR_RD);
    if (ret != DRV_AT24C64_OK) {
        Drv_IicStop(s_at24c64_iic_dev);
        return ret;
    }

    for (i = 0U; i < len; i++) {
        buf[i] = Drv_IicReadByte(s_at24c64_iic_dev);
        if (i == (len - 1U)) {
            Drv_IicSendNoAck(s_at24c64_iic_dev);
        } else {
            Drv_IicSendAck(s_at24c64_iic_dev);
        }
    }

    Drv_IicStop(s_at24c64_iic_dev);
    return DRV_AT24C64_OK;
}
int Drv_At24c64Write(uint16_t addr, const uint8_t *buf, uint32_t len)
{
    uint32_t page_remain;
    uint32_t write_len;
    int      ret;

    if (!s_at24c64_inited) {
        return DRV_AT24C64_ERR_NOT_INIT;
    }
    if (buf == NULL) {
        return DRV_AT24C64_ERR_PARAM;
    }
    if (len == 0U) {
        return DRV_AT24C64_OK;
    }
    if ((uint32_t)addr >= DEF_DRV_AT24C64_SIZE ||
        len > (DEF_DRV_AT24C64_SIZE - (uint32_t)addr)) {
        return DRV_AT24C64_ERR_PARAM;
    }

    while (len > 0U) {
        page_remain = DEF_DRV_AT24C64_PAGE_SIZE - ((uint32_t)addr % DEF_DRV_AT24C64_PAGE_SIZE);
        write_len   = (len > page_remain) ? page_remain : len;

        ret = Drv_At24c64PageWrite(addr, buf, write_len);
        if (ret != DRV_AT24C64_OK) {
            return ret;
        }

        addr = (uint16_t)((uint32_t)addr + write_len);
        buf += write_len;
        len -= write_len;
    }

    return DRV_AT24C64_OK;
}
/*
*********************************************************************************************************
*                                               MODULE END
*********************************************************************************************************
*/