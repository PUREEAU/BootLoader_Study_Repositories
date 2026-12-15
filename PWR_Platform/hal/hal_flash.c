/*
*********************************************************************************************************
*                                                  HAL
*                                       Internal Flash Storage Service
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
*                                       Internal Flash Storage Service
* Filename      : hal_flash.c
* Version       : V1.00.00
* Programmer(s) : PUREEAU
*********************************************************************************************************
* Note(s)       : L4 硬件抽象层 - STM32F429 片内 App 分区擦除、按字写入与 CRC32 校验实现
*
*********************************************************************************************************
*/
/*
*********************************************************************************************************
*                                              INCLUDE FILES
*********************************************************************************************************
*/
#define DEF_HAL_FLASH_MODULE
#include "hal_flash.h"
#include "lib_security.h"
#include "lib_trace.h"
#include "main.h"
#include <stddef.h>
/*
*********************************************************************************************************
*                                        LOCAL FUNCTION PROTOTYPES
*********************************************************************************************************
*/
static uint32_t Hal_FlashGetSector(uint32_t addr);

/*
*********************************************************************************************************
*                                            LOCAL FUNCTIONS
*********************************************************************************************************
*/
/**
 * @brief  根据 STM32F429 片内 Flash 物理地址映射对应扇区编号
 * @param  addr  Address（片内 Flash 物理地址）
 * @retval uint32_t HAL 库扇区宏（FLASH_SECTOR_0 ~ FLASH_SECTOR_11）
 */
static uint32_t Hal_FlashGetSector(uint32_t addr)
{
    if (addr < 0x08004000UL) { return FLASH_SECTOR_0;  } /* 16KB */
    if (addr < 0x08008000UL) { return FLASH_SECTOR_1;  } /* 16KB */
    if (addr < 0x0800C000UL) { return FLASH_SECTOR_2;  } /* 16KB */
    if (addr < 0x08010000UL) { return FLASH_SECTOR_3;  } /* 16KB */
    if (addr < 0x08020000UL) { return FLASH_SECTOR_4;  } /* 64KB */
    if (addr < 0x08040000UL) { return FLASH_SECTOR_5;  } /* 128KB */
    if (addr < 0x08060000UL) { return FLASH_SECTOR_6;  } /* 128KB */
    if (addr < 0x08080000UL) { return FLASH_SECTOR_7;  } /* 128KB */
    if (addr < 0x080A0000UL) { return FLASH_SECTOR_8;  } /* 128KB */
    if (addr < 0x080C0000UL) { return FLASH_SECTOR_9;  } /* 128KB */
    if (addr < 0x080E0000UL) { return FLASH_SECTOR_10; } /* 128KB */
    return FLASH_SECTOR_11;                              /* 128KB */
}
/*
*********************************************************************************************************
*                                            GLOBAL FUNCTIONS
*********************************************************************************************************
*/
/**
 * @brief  按 App 分区内偏移与长度擦除片内 Flash 对应扇区
 * @param  offset  App 分区内起始偏移（单位：字节）
 * @param  len     Length（待擦除字节长度）
 * @retval int HAL_FLASH_OK 成功；其余负值见 HAL_FLASH_ERR_E
 */
int Hal_FlashEraseApp(uint32_t offset, uint32_t len)
{
    FLASH_EraseInitTypeDef erase_init = {0};
    uint32_t               start_addr;
    uint32_t               first_sector;
    uint32_t               end_sector;
    uint32_t               sector_error = 0U;

    if (len == 0UL) {
        return HAL_FLASH_ERR_PARAM;
    }
    if ((offset >= DEF_HAL_FLASH_APP_MAX_SIZE) ||
        (len > (DEF_HAL_FLASH_APP_MAX_SIZE - offset))) {
        LIB_TRACE_ERR("Internal Flash erase out of range: offset=0x%08lX len=%lu\r\n",
                      (unsigned long)offset, (unsigned long)len);
        return HAL_FLASH_ERR_RANGE;
    }
    start_addr   = DEF_HAL_FLASH_APP_START_ADDR + offset;
    first_sector = Hal_FlashGetSector(start_addr);
    end_sector   = Hal_FlashGetSector(start_addr + len - 1UL);

    HAL_FLASH_Unlock();
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP | FLASH_FLAG_OPERR | FLASH_FLAG_WRPERR |
                           FLASH_FLAG_PGAERR | FLASH_FLAG_PGPERR | FLASH_FLAG_PGSERR);

    erase_init.TypeErase    = FLASH_TYPEERASE_SECTORS;
    erase_init.VoltageRange = FLASH_VOLTAGE_RANGE_3;
    erase_init.Sector       = first_sector;
    erase_init.NbSectors    = (end_sector - first_sector) + 1UL;

    if (HAL_FLASHEx_Erase(&erase_init, &sector_error) != HAL_OK) {
        LIB_TRACE_ERR("Internal Flash erase failed at sector %lu\r\n", (unsigned long)sector_error);
        HAL_FLASH_Lock();
        return HAL_FLASH_ERR_ERASE;
    }

    HAL_FLASH_Lock();
    return HAL_FLASH_OK;
}
/**
 * @brief  向片内 App 分区指定偏移写入数据（按 32 位字编程）
 * @param  offset  App 分区内写入起始偏移（单位：字节，须 4 字节对齐）
 * @param  buf     Buffer（待写入源数据缓冲区）
 * @param  len     Length（待写入字节长度；末尾不足 4 字节部分自动按 0xFF 补齐）
 * @retval int HAL_FLASH_OK 成功；其余负值见 HAL_FLASH_ERR_E
 */
int Hal_FlashWriteApp(uint32_t offset, const uint8_t *buf, uint32_t len)
{
    uint32_t i;

    if ((buf == NULL) || (len == 0UL) || ((offset & 0x03UL) != 0UL)) {
        return HAL_FLASH_ERR_PARAM;
    }
    if ((offset >= DEF_HAL_FLASH_APP_MAX_SIZE) ||
        (len > (DEF_HAL_FLASH_APP_MAX_SIZE - offset))) {
        LIB_TRACE_ERR("Internal Flash write out of range: offset=0x%08lX len=%lu\r\n",
                      (unsigned long)offset, (unsigned long)len);
        return HAL_FLASH_ERR_RANGE;
    }
    HAL_FLASH_Unlock();
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP | FLASH_FLAG_OPERR | FLASH_FLAG_WRPERR |
                           FLASH_FLAG_PGAERR | FLASH_FLAG_PGPERR | FLASH_FLAG_PGSERR);

    for (i = 0UL; i < len; i += 4UL) {
        uint8_t  word_bytes[4] = {0xFFU, 0xFFU, 0xFFU, 0xFFU};
        uint32_t valid_bytes   = ((len - i) >= 4UL) ? 4UL : (len - i);
        uint32_t byte_idx;
        uint32_t word_data;
        uint32_t prog_addr     = DEF_HAL_FLASH_APP_START_ADDR + offset + i;

        for (byte_idx = 0UL; byte_idx < valid_bytes; byte_idx++) {
            word_bytes[byte_idx] = buf[i + byte_idx];
        }

        word_data = (uint32_t)word_bytes[0] |
                    ((uint32_t)word_bytes[1] << 8U) |
                    ((uint32_t)word_bytes[2] << 16U) |
                    ((uint32_t)word_bytes[3] << 24U);
        if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, prog_addr, word_data) != HAL_OK) {
            LIB_TRACE_ERR("Internal Flash program failed at 0x%08lX\r\n", (unsigned long)prog_addr);
            HAL_FLASH_Lock();
            return HAL_FLASH_ERR_PROG;
        }
    }

    HAL_FLASH_Lock();
    return HAL_FLASH_OK;
}

/**
 * @brief  计算片内 App 分区指定范围固件的 IEEE 802.3 CRC32 校验值
 * @param  offset   App 分区内起始偏移（单位：字节）
 * @param  len      Length（参与校验的固件字节长度）
 * @param  crc_out  CRC32 Output（输出计算得到的 CRC32 结果指针）
 * @retval int HAL_FLASH_OK 成功；其余负值见 HAL_FLASH_ERR_E
 */
int Hal_FlashCalcAppCrc32(uint32_t offset, uint32_t len, uint32_t *crc_out)
{
    const uint8_t *app_ptr;

    if ((crc_out == NULL) || (len == 0UL)) {
        return HAL_FLASH_ERR_PARAM;
    }
    if ((offset >= DEF_HAL_FLASH_APP_MAX_SIZE) ||
        (len > (DEF_HAL_FLASH_APP_MAX_SIZE - offset))) {
        LIB_TRACE_ERR("Internal Flash CRC32 out of range: offset=0x%08lX len=%lu\r\n",
                      (unsigned long)offset, (unsigned long)len);
        return HAL_FLASH_ERR_RANGE;
    }

    app_ptr  = (const uint8_t *)(DEF_HAL_FLASH_APP_START_ADDR + offset);
    *crc_out = Lib_SecurityCrc32(app_ptr, len);
    return HAL_FLASH_OK;
}
/*
*********************************************************************************************************
*                                               MODULE END
*********************************************************************************************************
*/
