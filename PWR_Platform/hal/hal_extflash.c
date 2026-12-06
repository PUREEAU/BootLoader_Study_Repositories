/*
*********************************************************************************************************
*                                                  HAL
*                                               External Flash Storage Service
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
*                                               External Flash Storage Service
* Filename      : hal_extflash.c
* Version       : V1.00.00
* Programmer(s) : PUREEAU
*********************************************************************************************************
* Note(s)       : L4 硬件抽象与存储服务层 - 外置 Flash 逻辑分区实现
*
*********************************************************************************************************
*/

/*
*********************************************************************************************************
*                                              INCLUDE FILES
*********************************************************************************************************
*/
#define DEF_HAL_EXTFLASH_MODULE
#include "hal_extflash.h"
#include "lib_security.h"
#include "lib_trace.h"
#include <string.h>

/*
*********************************************************************************************************
*                                              LOCAL DEFINES
*********************************************************************************************************
*/
#define DEF_HAL_EXTFLASH_CHUNK_SIZE         (64U)

/*
*********************************************************************************************************
*                                              LOCAL TABLES
*********************************************************************************************************
*/
static const HAL_EXTFLASH_PART_DESC_T s_extflash_part_table[HAL_EXTFLASH_PART_MAX] = {
    [HAL_EXTFLASH_PART_OTA_DL]  = { "ota_dl",  DEF_HAL_EXTFLASH_OTA_DL_ADDR,  DEF_HAL_EXTFLASH_OTA_DL_SIZE  },
    [HAL_EXTFLASH_PART_OTA_BAK] = { "ota_bak", DEF_HAL_EXTFLASH_OTA_BAK_ADDR, DEF_HAL_EXTFLASH_OTA_BAK_SIZE },
    [HAL_EXTFLASH_PART_PARAM]   = { "param",   DEF_HAL_EXTFLASH_PARAM_ADDR,   DEF_HAL_EXTFLASH_PARAM_SIZE   },
    [HAL_EXTFLASH_PART_LOG]     = { "log",     DEF_HAL_EXTFLASH_LOG_ADDR,     DEF_HAL_EXTFLASH_LOG_SIZE     },
};
/*
*********************************************************************************************************
*                                         LOCAL GLOBAL VARIABLES
*********************************************************************************************************
*/
static DRV_EXTFLASH_OPS_HANDLE_T *s_ops_ptr   = NULL;
static DRV_EXTFLASH_INFO_T        s_chip_info = {0};
static uint8_t                    s_inited    = 0U;

/*
*********************************************************************************************************
*                                        LOCAL FUNCTION PROTOTYPES
*********************************************************************************************************
*/
static int Hal_ExtFlashResolveAddr(HAL_EXTFLASH_PART_E part, uint32_t offset, uint32_t len, uint32_t *phys_addr);

/*
*********************************************************************************************************
*                                            LOCAL FUNCTIONS
*********************************************************************************************************
*/
static int Hal_ExtFlashResolveAddr(HAL_EXTFLASH_PART_E part, uint32_t offset, uint32_t len, uint32_t *phys_addr)
{
    const HAL_EXTFLASH_PART_DESC_T *desc;

    if (!s_inited || s_ops_ptr == NULL) {
        return HAL_EXTFLASH_ERR_NOT_INIT;
    }
    if ((uint32_t)part >= (uint32_t)HAL_EXTFLASH_PART_MAX || phys_addr == NULL) {
        return HAL_EXTFLASH_ERR_PARAM;
    }

    desc = &s_extflash_part_table[part];
    if (offset > desc->Size || len > (desc->Size - offset)) {
        return HAL_EXTFLASH_ERR_RANGE;
    }

    *phys_addr = desc->BaseAddr + offset;
    return HAL_EXTFLASH_OK;
}
/*
*********************************************************************************************************
*                                            GLOBAL FUNCTIONS
*********************************************************************************************************
*/

int Hal_ExtFlashInit(void)
{
    uint32_t i;
    int      ret;

    s_inited  = 0U;
    memset(&s_chip_info, 0, sizeof(s_chip_info));
    s_ops_ptr = Drv_ExtFlashOpsHandlePtr();
    if (s_ops_ptr == NULL || s_ops_ptr->InitFn == NULL || s_ops_ptr->GetInfoFn == NULL ||
        s_ops_ptr->ReadFn == NULL || s_ops_ptr->WriteFn == NULL || s_ops_ptr->EraseRangeFn == NULL) {
        LIB_TRACE_ERR("ExtFlash ops handle invalid\r\n");
        return HAL_EXTFLASH_ERR_DRV;
    }

    ret = s_ops_ptr->InitFn();
    if (ret != DRV_EXTFLASH_OK) {
        LIB_TRACE_ERR("ExtFlash drv init failed: %d\r\n", ret);
        return HAL_EXTFLASH_ERR_DRV;
    }

    ret = s_ops_ptr->GetInfoFn(&s_chip_info);
    if (ret != DRV_EXTFLASH_OK) {
        return HAL_EXTFLASH_ERR_DRV;
    }

    if (s_chip_info.TotalSize == 0U || s_chip_info.PageSize == 0U ||
        s_chip_info.SectorSize == 0U || s_chip_info.SectorSize > s_chip_info.TotalSize ||
        (s_chip_info.TotalSize % s_chip_info.SectorSize) != 0U) {
        return HAL_EXTFLASH_ERR_PARAM;
    }

    /* 校验逻辑分区表是否越过实际芯片容量或未按扇区对齐 */
    for (i = 0U; i < (uint32_t)HAL_EXTFLASH_PART_MAX; i++) {
        uint32_t base = s_extflash_part_table[i].BaseAddr;
        uint32_t size = s_extflash_part_table[i].Size;
        if (size == 0U || base >= s_chip_info.TotalSize || size > (s_chip_info.TotalSize - base)) {
            LIB_TRACE_ERR("ExtFlash part[%lu] out of chip size\r\n", (unsigned long)i);
            return HAL_EXTFLASH_ERR_RANGE;
        }
        if ((base % s_chip_info.SectorSize) != 0UL || (size % s_chip_info.SectorSize) != 0UL) {
            LIB_TRACE_ERR("ExtFlash part[%lu] not sector aligned\r\n", (unsigned long)i);
            return HAL_EXTFLASH_ERR_PARAM;
        }
        /* The table is ordered by physical address; reject overlapping entries. */
        if (i > 0U && base < (s_extflash_part_table[i - 1U].BaseAddr +
                              s_extflash_part_table[i - 1U].Size)) {
            return HAL_EXTFLASH_ERR_RANGE;
        }
    }

    s_inited = 1U;
    LIB_TRACE_INFO("ExtFlash ready, JEDEC=0x%06lX, Size=%luKB\r\n",
                   (unsigned long)s_chip_info.JedecId,
                   (unsigned long)(s_chip_info.TotalSize / 1024UL));
    return HAL_EXTFLASH_OK;
}
int Hal_ExtFlashGetChipInfo(DRV_EXTFLASH_INFO_T *info)
{
    if (!s_inited) {
        return HAL_EXTFLASH_ERR_NOT_INIT;
    }
    if (info == NULL) {
        return HAL_EXTFLASH_ERR_PARAM;
    }

    *info = s_chip_info;
    return HAL_EXTFLASH_OK;
}

int Hal_ExtFlashGetPartInfo(HAL_EXTFLASH_PART_E part, HAL_EXTFLASH_PART_DESC_T *desc)
{
    if ((uint32_t)part >= (uint32_t)HAL_EXTFLASH_PART_MAX || desc == NULL) {
        return HAL_EXTFLASH_ERR_PARAM;
    }

    *desc = s_extflash_part_table[part];
    return HAL_EXTFLASH_OK;
}
int Hal_ExtFlashRead(HAL_EXTFLASH_PART_E part, uint32_t offset, uint8_t *buf, uint32_t len)
{
    uint32_t phys_addr = 0UL;
    int      ret;

    if (buf == NULL) {
        return HAL_EXTFLASH_ERR_PARAM;
    }
    ret = Hal_ExtFlashResolveAddr(part, offset, len, &phys_addr);
    if (ret != HAL_EXTFLASH_OK) {
        return ret;
    }
    if (len == 0U) {
        return HAL_EXTFLASH_OK;
    }

    ret = s_ops_ptr->ReadFn(phys_addr, buf, len);
    return (ret == DRV_EXTFLASH_OK) ? HAL_EXTFLASH_OK : HAL_EXTFLASH_ERR_DRV;
}
int Hal_ExtFlashWrite(HAL_EXTFLASH_PART_E part, uint32_t offset, const uint8_t *buf, uint32_t len)
{
    uint32_t phys_addr = 0UL;
    int      ret;

    if (buf == NULL) {
        return HAL_EXTFLASH_ERR_PARAM;
    }
    ret = Hal_ExtFlashResolveAddr(part, offset, len, &phys_addr);
    if (ret != HAL_EXTFLASH_OK) {
        return ret;
    }
    if (len == 0U) {
        return HAL_EXTFLASH_OK;
    }

    ret = s_ops_ptr->WriteFn(phys_addr, buf, len);
    return (ret == DRV_EXTFLASH_OK) ? HAL_EXTFLASH_OK : HAL_EXTFLASH_ERR_DRV;
}
int Hal_ExtFlashWriteVerify(HAL_EXTFLASH_PART_E part, uint32_t offset, const uint8_t *buf, uint32_t len)
{
    uint8_t  verify_buf[DEF_HAL_EXTFLASH_CHUNK_SIZE];
    uint32_t pos = 0UL;
    uint32_t chunk;
    int      ret;

    ret = Hal_ExtFlashWrite(part, offset, buf, len);
    if (ret != HAL_EXTFLASH_OK) {
        return ret;
    }

    while (pos < len) {
        chunk = ((len - pos) > DEF_HAL_EXTFLASH_CHUNK_SIZE) ? DEF_HAL_EXTFLASH_CHUNK_SIZE : (len - pos);
        ret   = Hal_ExtFlashRead(part, offset + pos, verify_buf, chunk);
        if (ret != HAL_EXTFLASH_OK) {
            return ret;
        }
        if (memcmp(&buf[pos], verify_buf, chunk) != 0) {
            return HAL_EXTFLASH_ERR_VERIFY;
        }
        pos += chunk;
    }

    return HAL_EXTFLASH_OK;
}
int Hal_ExtFlashErase(HAL_EXTFLASH_PART_E part, uint32_t offset, uint32_t len)
{
    uint32_t phys_addr = 0UL;
    int      ret;

    ret = Hal_ExtFlashResolveAddr(part, offset, len, &phys_addr);
    if (ret != HAL_EXTFLASH_OK) {
        return ret;
    }
    if (len == 0U) {
        return HAL_EXTFLASH_OK;
    }

    ret = s_ops_ptr->EraseRangeFn(phys_addr, len);
    return (ret == DRV_EXTFLASH_OK) ? HAL_EXTFLASH_OK : HAL_EXTFLASH_ERR_DRV;
}
int Hal_ExtFlashErasePart(HAL_EXTFLASH_PART_E part)
{
    if ((uint32_t)part >= (uint32_t)HAL_EXTFLASH_PART_MAX) {
        return HAL_EXTFLASH_ERR_PARAM;
    }

    return Hal_ExtFlashErase(part, 0UL, s_extflash_part_table[part].Size);
}
int Hal_ExtFlashCalcCrc32(HAL_EXTFLASH_PART_E part, uint32_t offset, uint32_t len, uint32_t *crc_out)
{
    uint8_t  buf[DEF_HAL_EXTFLASH_CHUNK_SIZE];
    uint32_t crc = DEF_LIB_CRC32_INIT_VAL;
    uint32_t pos = 0UL;
    uint32_t chunk;
    uint32_t phys_addr;
    int      ret;

    if (crc_out == NULL || len == 0U) {
        return HAL_EXTFLASH_ERR_PARAM;
    }
    ret = Hal_ExtFlashResolveAddr(part, offset, len, &phys_addr);
    if (ret != HAL_EXTFLASH_OK) {
        return ret;
    }

    while (pos < len) {
        chunk = ((len - pos) > DEF_HAL_EXTFLASH_CHUNK_SIZE) ? DEF_HAL_EXTFLASH_CHUNK_SIZE : (len - pos);
        ret   = Hal_ExtFlashRead(part, offset + pos, buf, chunk);
        if (ret != HAL_EXTFLASH_OK) {
            return ret;
        }
        crc  = Lib_SecurityCrc32Update(crc, buf, chunk);
        pos += chunk;
    }

    *crc_out = Lib_SecurityCrc32Final(crc);
    return HAL_EXTFLASH_OK;
}
/*
*********************************************************************************************************
*                                               MODULE END
*********************************************************************************************************
*/
