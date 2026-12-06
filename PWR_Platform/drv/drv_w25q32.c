/*
*********************************************************************************************************
*                                                  DRV
*                                               W25Q32 Driver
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
*                                               W25Q32 Driver
* Filename      : drv_w25q32.c
* Version       : V2.00.00
* Programmer(s) : PUREEAU
*********************************************************************************************************
* Note(s)       : L2 驱动与器件适配层 - W25Q32 4MB SPI NOR Flash 协议驱动
*
*********************************************************************************************************
*/

/*
*********************************************************************************************************
*                                              INCLUDE FILES
*********************************************************************************************************
*/
#define DEF_DRV_W25Q32_MODULE
#include "drv_w25q32.h"
#include "drv_spi.h"
#include "lib_tick.h"
#include <stddef.h>

/*
*********************************************************************************************************
*                                              LOCAL DEFINES
*********************************************************************************************************
*/
/* ========== W25Q32 指令集（驱动内部私有） ========== */
#define W25X_CMD_WRITE_ENABLE           (0x06U)     /* 写使能             */
#define W25X_CMD_WRITE_DISABLE          (0x04U)     /* 写禁止             */
#define W25X_CMD_READ_STATUS_REG1       (0x05U)     /* 读状态寄存器 1     */
#define W25X_CMD_READ_STATUS_REG2       (0x35U)     /* 读状态寄存器 2     */
#define W25X_CMD_WRITE_STATUS_REG       (0x01U)     /* 写状态寄存器       */
#define W25X_CMD_PAGE_PROGRAM           (0x02U)     /* 页编程（<=256B）   */
#define W25X_CMD_SECTOR_ERASE_4K        (0x20U)     /* 4KB 扇区擦除       */
#define W25X_CMD_BLOCK_ERASE_32K        (0x52U)     /* 32KB 块擦除        */
#define W25X_CMD_BLOCK_ERASE_64K        (0xD8U)     /* 64KB 块擦除        */
#define W25X_CMD_CHIP_ERASE             (0xC7U)     /* 整片擦除           */
#define W25X_CMD_POWER_DOWN             (0xB9U)     /* 掉电模式           */
#define W25X_CMD_RELEASE_POWER_DOWN     (0xABU)     /* 唤醒/读 Device ID  */
#define W25X_CMD_MANUF_DEVICE_ID        (0x90U)     /* 读厂商/设备 ID     */
#define W25X_CMD_JEDEC_ID               (0x9FU)     /* 读 JEDEC ID        */
#define W25X_CMD_READ_DATA              (0x03U)     /* 普通读数据         */

/* 状态寄存器 1 标志位 */
#define W25X_STATUS1_BUSY               (1U << 0)
#define W25X_STATUS1_WEL                (1U << 1)

/* 操作超时时间（ms，按 W25Q32JV Datasheet 最大值留余量） */
#define W25Q32_TIMEOUT_IDLE_MS          (50UL)
#define W25Q32_TIMEOUT_PAGE_PROG_MS     (20UL)      /* max 3ms   */
#define W25Q32_TIMEOUT_SECTOR_4K_MS     (500UL)     /* max 400ms */
#define W25Q32_TIMEOUT_BLOCK_32K_MS     (2000UL)    /* max 1.6s  */
#define W25Q32_TIMEOUT_BLOCK_64K_MS     (2500UL)    /* max 2.0s  */
#define W25Q32_TIMEOUT_CHIP_ERASE_MS    (60000UL)   /* max 50s   */

/*
*********************************************************************************************************
*                                         LOCAL GLOBAL VARIABLES
*********************************************************************************************************
*/
static const DRV_SPI_DEV_T *s_w25q32_spi_dev = NULL;
static uint32_t             s_w25q32_jedec   = 0UL;
static uint8_t              s_w25q32_inited  = 0U;

/*
*********************************************************************************************************
*                                        LOCAL FUNCTION PROTOTYPES
*********************************************************************************************************
*/
static int Drv_W25q32WaitBusy(uint32_t timeout_ms);
static int Drv_W25q32WriteEnable(void);
static int Drv_W25q32PageProgram(uint32_t addr, const uint8_t *buf, uint16_t len);

/*
*********************************************************************************************************
*                                            LOCAL FUNCTIONS
*********************************************************************************************************
*/

/*
    功能：轮询状态寄存器 1 的 BUSY 位，直到芯片空闲或超时
*/
static int Drv_W25q32WaitBusy(uint32_t timeout_ms)
{
    uint32_t start_ms = Lib_TickGetMs();
    uint8_t  status;

    while (1) {
        Drv_SpiCsCtrl(s_w25q32_spi_dev, 1U);
        (void)Drv_SpiTxRxByte(s_w25q32_spi_dev, W25X_CMD_READ_STATUS_REG1);
        status = Drv_SpiTxRxByte(s_w25q32_spi_dev, 0xFFU);
        Drv_SpiCsCtrl(s_w25q32_spi_dev, 0U);

        if ((status & W25X_STATUS1_BUSY) == 0U) {
            return DRV_EXTFLASH_OK;
        }

        if (Lib_TickIsTimeout(start_ms, timeout_ms)) {
            return DRV_EXTFLASH_ERR_TIMEOUT;
        }
    }
}
/*
    功能：等待空闲 + 发送写使能指令（0x06）
    说明：任何 Page Program / Erase 之前必须调用
*/
static int Drv_W25q32WriteEnable(void)
{
    int ret = Drv_W25q32WaitBusy(W25Q32_TIMEOUT_IDLE_MS);
    if (ret != DRV_EXTFLASH_OK) {
        return ret;
    }

    Drv_SpiCsCtrl(s_w25q32_spi_dev, 1U);
    (void)Drv_SpiTxRxByte(s_w25q32_spi_dev, W25X_CMD_WRITE_ENABLE);
    Drv_SpiCsCtrl(s_w25q32_spi_dev, 0U);

    Drv_SpiCsCtrl(s_w25q32_spi_dev, 1U);
    (void)Drv_SpiTxRxByte(s_w25q32_spi_dev, W25X_CMD_READ_STATUS_REG1);
    uint8_t status = Drv_SpiTxRxByte(s_w25q32_spi_dev, 0xFFU);
    Drv_SpiCsCtrl(s_w25q32_spi_dev, 0U);
    if ((status & W25X_STATUS1_WEL) == 0U) {
        return DRV_EXTFLASH_ERR_VERIFY;
    }

    return DRV_EXTFLASH_OK;
}
/*
    功能：单页编程（最多 256 字节，调用方保证不跨页）
*/
static int Drv_W25q32PageProgram(uint32_t addr, const uint8_t *buf, uint16_t len)
{
    uint8_t hdr[4];
    int     ret;

    if (buf == NULL || len == 0U || len > DEF_DRV_W25Q32_PAGE_SIZE) {
        return DRV_EXTFLASH_ERR_PARAM;
    }
    if (addr >= DEF_DRV_W25Q32_SIZE || len > (DEF_DRV_W25Q32_SIZE - addr)) {
        return DRV_EXTFLASH_ERR_PARAM;
    }
    if (len > (DEF_DRV_W25Q32_PAGE_SIZE - (addr % DEF_DRV_W25Q32_PAGE_SIZE))) {
        return DRV_EXTFLASH_ERR_PARAM;
    }

    ret = Drv_W25q32WriteEnable();
    if (ret != DRV_EXTFLASH_OK) {
        return ret;
    }

    hdr[0] = W25X_CMD_PAGE_PROGRAM;
    hdr[1] = (uint8_t)((addr >> 16) & 0xFFU);
    hdr[2] = (uint8_t)((addr >> 8)  & 0xFFU);
    hdr[3] = (uint8_t)(addr         & 0xFFU);

    Drv_SpiCsCtrl(s_w25q32_spi_dev, 1U);
    Drv_SpiWriteBuf(s_w25q32_spi_dev, hdr, 4U);
    Drv_SpiWriteBuf(s_w25q32_spi_dev, buf, len);
    Drv_SpiCsCtrl(s_w25q32_spi_dev, 0U);

    return Drv_W25q32WaitBusy(W25Q32_TIMEOUT_PAGE_PROG_MS);
}
/*
*********************************************************************************************************
*                                            GLOBAL FUNCTIONS
*********************************************************************************************************
*/

int Drv_W25q32Init(void)
{
    uint32_t jedec = 0UL;
    uint8_t  manuf_id;
    uint8_t  cap_id;
    int      ret;

    s_w25q32_inited  = 0U;
    s_w25q32_jedec   = 0UL;
    s_w25q32_spi_dev = Drv_SpiGetExtFlashDev();
    if (s_w25q32_spi_dev == NULL) {
        return DRV_EXTFLASH_ERR_PARAM;
    }

    Drv_SpiInit(s_w25q32_spi_dev);

    /* 唤醒芯片，防止 MCU 复位前 Flash 处于掉电模式 */
    Drv_SpiCsCtrl(s_w25q32_spi_dev, 1U);
    (void)Drv_SpiTxRxByte(s_w25q32_spi_dev, W25X_CMD_RELEASE_POWER_DOWN);
    Drv_SpiCsCtrl(s_w25q32_spi_dev, 0U);
    Lib_TickDelayMs(1U);

    /* A reset may have interrupted a previous erase/program operation. */
    ret = Drv_W25q32WaitBusy(W25Q32_TIMEOUT_CHIP_ERASE_MS);
    if (ret != DRV_EXTFLASH_OK) {
        return ret;
    }

    s_w25q32_inited = 1U;
    ret = Drv_W25q32ReadJedec(&jedec);
    if (ret != DRV_EXTFLASH_OK) {
        s_w25q32_inited = 0U;
        return ret;
    }


    manuf_id = (uint8_t)((jedec >> 16) & 0xFFU);
    cap_id   = (uint8_t)(jedec & 0xFFU);
    if (manuf_id != DEF_DRV_W25Q32_MANUF_ID || cap_id != DEF_DRV_W25Q32_CAPACITY_ID) {
        s_w25q32_inited = 0U;
        return DRV_EXTFLASH_ERR_ID;
    }

    s_w25q32_jedec = jedec;
    return DRV_EXTFLASH_OK;
}
int Drv_W25q32ReadMid(uint16_t *mid)
{
    uint8_t hdr[4] = { W25X_CMD_MANUF_DEVICE_ID, 0x00U, 0x00U, 0x00U };
    uint8_t rx[2];

    if (!s_w25q32_inited) {
        return DRV_EXTFLASH_ERR_NOT_INIT;
    }
    if (mid == NULL) {
        return DRV_EXTFLASH_ERR_PARAM;
    }

    Drv_SpiCsCtrl(s_w25q32_spi_dev, 1U);
    Drv_SpiWriteBuf(s_w25q32_spi_dev, hdr, 4U);
    Drv_SpiReadBuf(s_w25q32_spi_dev, rx, 2U);
    Drv_SpiCsCtrl(s_w25q32_spi_dev, 0U);

    *mid = (uint16_t)(((uint16_t)rx[0] << 8) | rx[1]);
    return DRV_EXTFLASH_OK;
}
int Drv_W25q32ReadJedec(uint32_t *jedec_id)
{
    uint8_t rx[3];

    if (!s_w25q32_inited) {
        return DRV_EXTFLASH_ERR_NOT_INIT;
    }
    if (jedec_id == NULL) {
        return DRV_EXTFLASH_ERR_PARAM;
    }

    Drv_SpiCsCtrl(s_w25q32_spi_dev, 1U);
    (void)Drv_SpiTxRxByte(s_w25q32_spi_dev, W25X_CMD_JEDEC_ID);
    Drv_SpiReadBuf(s_w25q32_spi_dev, rx, 3U);
    Drv_SpiCsCtrl(s_w25q32_spi_dev, 0U);

    *jedec_id = ((uint32_t)rx[0] << 16) | ((uint32_t)rx[1] << 8) | (uint32_t)rx[2];
    return DRV_EXTFLASH_OK;
}
/*
    W25Q32 4MB NOR Flash 地址空间：0x000000 ~ 0x3FFFFF
    - 读操作无页/扇区边界限制，可连续跨页读取
    - 写操作单次最多 256B 且不可跨页，由 Drv_W25q32Write 自动拆分
    - 擦除最小粒度 4KB 扇区，支持 32KB / 64KB 块擦除加速
*/
int Drv_W25q32Read(uint32_t addr, uint8_t *buf, uint32_t len)
{
    uint8_t hdr[4];
    int     ret;

    if (!s_w25q32_inited) {
        return DRV_EXTFLASH_ERR_NOT_INIT;
    }
    if (buf == NULL) {
        return DRV_EXTFLASH_ERR_PARAM;
    }
    if (len == 0U) {
        return DRV_EXTFLASH_OK;
    }
    if (addr >= DEF_DRV_W25Q32_SIZE || len > (DEF_DRV_W25Q32_SIZE - addr)) {
        return DRV_EXTFLASH_ERR_PARAM;
    }

    ret = Drv_W25q32WaitBusy(W25Q32_TIMEOUT_IDLE_MS);
    if (ret != DRV_EXTFLASH_OK) {
        return ret;
    }

    hdr[0] = W25X_CMD_READ_DATA;
    hdr[1] = (uint8_t)((addr >> 16) & 0xFFU);
    hdr[2] = (uint8_t)((addr >> 8)  & 0xFFU);
    hdr[3] = (uint8_t)(addr         & 0xFFU);

    Drv_SpiCsCtrl(s_w25q32_spi_dev, 1U);
    Drv_SpiWriteBuf(s_w25q32_spi_dev, hdr, 4U);
    Drv_SpiReadBuf(s_w25q32_spi_dev, buf, len);
    Drv_SpiCsCtrl(s_w25q32_spi_dev, 0U);

    return DRV_EXTFLASH_OK;
}
int Drv_W25q32Write(uint32_t addr, const uint8_t *buf, uint32_t len)
{
    uint32_t page_remain;
    uint16_t chunk;
    int      ret;

    if (!s_w25q32_inited) {
        return DRV_EXTFLASH_ERR_NOT_INIT;
    }
    if (buf == NULL) {
        return DRV_EXTFLASH_ERR_PARAM;
    }
    if (len == 0U) {
        return DRV_EXTFLASH_OK;
    }
    if (addr >= DEF_DRV_W25Q32_SIZE || len > (DEF_DRV_W25Q32_SIZE - addr)) {
        return DRV_EXTFLASH_ERR_PARAM;
    }

    while (len > 0U) {
        page_remain = DEF_DRV_W25Q32_PAGE_SIZE - (addr % DEF_DRV_W25Q32_PAGE_SIZE);
        chunk       = (len > page_remain) ? (uint16_t)page_remain : (uint16_t)len;

        ret = Drv_W25q32PageProgram(addr, buf, chunk);
        if (ret != DRV_EXTFLASH_OK) {
            return ret;
        }

        addr += chunk;
        buf  += chunk;
        len  -= chunk;
    }

    return DRV_EXTFLASH_OK;
}
int Drv_W25q32Erase(DRV_W25Q32_ERASE_TYPE_E type, uint32_t addr)
{
    uint8_t  hdr[4];
    uint32_t mask;
    uint32_t timeout_ms;
    int      ret;

    if (!s_w25q32_inited) {
        return DRV_EXTFLASH_ERR_NOT_INIT;
    }

    switch (type) {
        case DRV_W25Q32_ERASE_SECTOR_4K:
            hdr[0]     = W25X_CMD_SECTOR_ERASE_4K;
            mask       = DEF_DRV_W25Q32_SECTOR_SIZE - 1UL;
            timeout_ms = W25Q32_TIMEOUT_SECTOR_4K_MS;
            break;
        case DRV_W25Q32_ERASE_BLOCK_32K:
            hdr[0]     = W25X_CMD_BLOCK_ERASE_32K;
            mask       = DEF_DRV_W25Q32_BLOCK32_SIZE - 1UL;
            timeout_ms = W25Q32_TIMEOUT_BLOCK_32K_MS;
            break;
        case DRV_W25Q32_ERASE_BLOCK_64K:
            hdr[0]     = W25X_CMD_BLOCK_ERASE_64K;
            mask       = DEF_DRV_W25Q32_BLOCK64_SIZE - 1UL;
            timeout_ms = W25Q32_TIMEOUT_BLOCK_64K_MS;
            break;
        case DRV_W25Q32_ERASE_CHIP:
            hdr[0]     = W25X_CMD_CHIP_ERASE;
            mask       = 0UL;
            timeout_ms = W25Q32_TIMEOUT_CHIP_ERASE_MS;
            break;
        default:
            return DRV_EXTFLASH_ERR_PARAM;
    }

    if (type != DRV_W25Q32_ERASE_CHIP) {
        if (addr >= DEF_DRV_W25Q32_SIZE || (addr & mask) != 0UL) {
            return DRV_EXTFLASH_ERR_PARAM;
        }
    }
    ret = Drv_W25q32WriteEnable();
    if (ret != DRV_EXTFLASH_OK) {
        return ret;
    }

    Drv_SpiCsCtrl(s_w25q32_spi_dev, 1U);
    if (type != DRV_W25Q32_ERASE_CHIP) {
        hdr[1] = (uint8_t)((addr >> 16) & 0xFFU);
        hdr[2] = (uint8_t)((addr >> 8)  & 0xFFU);
        hdr[3] = (uint8_t)(addr         & 0xFFU);
        Drv_SpiWriteBuf(s_w25q32_spi_dev, hdr, 4U);
    } else {
        (void)Drv_SpiTxRxByte(s_w25q32_spi_dev, hdr[0]);
    }
    Drv_SpiCsCtrl(s_w25q32_spi_dev, 0U);

    return Drv_W25q32WaitBusy(timeout_ms);
}
int Drv_W25q32EraseRange(uint32_t addr, uint32_t len)
{
    uint32_t start;
    uint32_t end;
    uint32_t remain;
    int      ret;

    if (!s_w25q32_inited) {
        return DRV_EXTFLASH_ERR_NOT_INIT;
    }
    if (len == 0U) {
        return DRV_EXTFLASH_OK;
    }
    if (addr >= DEF_DRV_W25Q32_SIZE || len > (DEF_DRV_W25Q32_SIZE - addr)) {
        return DRV_EXTFLASH_ERR_PARAM;
    }

    /* 按 4KB 扇区边界向下/向上对齐 */
    start = addr & ~(DEF_DRV_W25Q32_SECTOR_SIZE - 1UL);
    end   = addr + len;
    if ((end & (DEF_DRV_W25Q32_SECTOR_SIZE - 1UL)) != 0UL) {
        end = (end & ~(DEF_DRV_W25Q32_SECTOR_SIZE - 1UL)) + DEF_DRV_W25Q32_SECTOR_SIZE;
    }
    if (end > DEF_DRV_W25Q32_SIZE) {
        end = DEF_DRV_W25Q32_SIZE;
    }

    /* 贪心优先使用 64KB / 32KB 大块擦除提速 */
    while (start < end) {
        remain = end - start;

        if (((start & (DEF_DRV_W25Q32_BLOCK64_SIZE - 1UL)) == 0UL) &&
            (remain >= DEF_DRV_W25Q32_BLOCK64_SIZE)) {
            ret = Drv_W25q32Erase(DRV_W25Q32_ERASE_BLOCK_64K, start);
            if (ret != DRV_EXTFLASH_OK) {
                return ret;
            }
            start += DEF_DRV_W25Q32_BLOCK64_SIZE;
        } else if (((start & (DEF_DRV_W25Q32_BLOCK32_SIZE - 1UL)) == 0UL) &&
                   (remain >= DEF_DRV_W25Q32_BLOCK32_SIZE)) {
            ret = Drv_W25q32Erase(DRV_W25Q32_ERASE_BLOCK_32K, start);
            if (ret != DRV_EXTFLASH_OK) {
                return ret;
            }
            start += DEF_DRV_W25Q32_BLOCK32_SIZE;
        } else {
            ret = Drv_W25q32Erase(DRV_W25Q32_ERASE_SECTOR_4K, start);
            if (ret != DRV_EXTFLASH_OK) {
                return ret;
            }
            start += DEF_DRV_W25Q32_SECTOR_SIZE;
        }
    }

    return DRV_EXTFLASH_OK;
}
int Drv_W25q32GetInfo(DRV_EXTFLASH_INFO_T *info)
{
    if (!s_w25q32_inited) {
        return DRV_EXTFLASH_ERR_NOT_INIT;
    }
    if (info == NULL) {
        return DRV_EXTFLASH_ERR_PARAM;
    }

    info->TotalSize   = DEF_DRV_W25Q32_SIZE;
    info->PageSize    = DEF_DRV_W25Q32_PAGE_SIZE;
    info->SectorSize  = DEF_DRV_W25Q32_SECTOR_SIZE;
    info->Block32Size = DEF_DRV_W25Q32_BLOCK32_SIZE;
    info->Block64Size = DEF_DRV_W25Q32_BLOCK64_SIZE;
    info->JedecId     = s_w25q32_jedec;

    return DRV_EXTFLASH_OK;
}

/*
*********************************************************************************************************
*                                               MODULE END
*********************************************************************************************************
*/
