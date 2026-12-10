/*
*********************************************************************************************************
*                                                  HAL
*                                    AT24C64 EEPROM Storage Service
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
*                                    AT24C64 EEPROM Storage Service
* Filename      : hal_at24c64.c
* Version       : V1.00.00
* Programmer(s) : PUREEAU
*********************************************************************************************************
* Note(s)       : L4 硬件抽象与存储服务层 - AT24C64 EEPROM 逻辑分区与参数项服务实现
*                 1. 直接调用 L2 drv_at24c64（固定器件型号，不做虚表过度设计）
*                 2. 统一维护逻辑分区、参数项偏移链、越界保护与写后回读校验
*
*********************************************************************************************************
*/
/*
*********************************************************************************************************
*                                              INCLUDE FILES
*********************************************************************************************************
*/
#define DEF_HAL_AT24C64_MODULE
#include "hal_at24c64.h"
#include "drv_at24c64.h"
#include "lib_trace.h"
#include <string.h>

/*
*********************************************************************************************************
*                                              LOCAL DEFINES
*********************************************************************************************************
*/
#define DEF_HAL_AT24C64_CHUNK_SIZE          (32U)   /* 写后回读校验分块缓冲大小（字节） */

/* 参数项基础宽度常量（字节） */
#define DEF_EE_SIZE_U8                      (1UL)
#define DEF_EE_SIZE_U16                     (2UL)
#define DEF_EE_SIZE_U32                     (4UL)

/* UPG_INFO 分区内偏移链（新增字段只需按上一项偏移 + 宽度往后接） */
#define DEF_EE_OFF_UPG_BASE                 (0UL)
#define DEF_EE_OFF_UPG_FW_LEN               (DEF_EE_OFF_UPG_BASE)
#define DEF_EE_OFF_UPG_CRC_VALUE            (DEF_EE_OFF_UPG_FW_LEN    + DEF_EE_SIZE_U32)
#define DEF_EE_OFF_UPG_MAGIC                (DEF_EE_OFF_UPG_CRC_VALUE + DEF_EE_SIZE_U32)
/*
*********************************************************************************************************
*                                            LOCAL DATA TYPES
*********************************************************************************************************
*/
typedef struct hal_at24c64_item_desc_t {
    HAL_AT24C64_PART_E Part;                /* 所属逻辑分区             */
    uint32_t           Offset;              /* 分区内相对偏移（字节）   */
    uint32_t           Size;                /* 字段宽度（字节）         */
} HAL_AT24C64_ITEM_DESC_T;
/*
*********************************************************************************************************
*                                              LOCAL TABLES
*********************************************************************************************************
*/
/* 逻辑分区表（顺序与 HAL_AT24C64_PART_E 一一对应） */
static const HAL_AT24C64_PART_DESC_T s_at24c64_part_table[HAL_AT24C64_PART_MAX] = {
    [HAL_AT24C64_PART_UPG_INFO] = { "upg_info", DEF_HAL_AT24C64_UPG_INFO_ADDR, DEF_HAL_AT24C64_UPG_INFO_SIZE },
    [HAL_AT24C64_PART_PARAM]    = { "param",    DEF_HAL_AT24C64_PARAM_ADDR,    DEF_HAL_AT24C64_PARAM_SIZE    },
    [HAL_AT24C64_PART_CALIB]    = { "calib",    DEF_HAL_AT24C64_CALIB_ADDR,    DEF_HAL_AT24C64_CALIB_SIZE    },
    [HAL_AT24C64_PART_USER]     = { "user",     DEF_HAL_AT24C64_USER_ADDR,     DEF_HAL_AT24C64_USER_SIZE     },
};


/* 参数项映射表（顺序与 HAL_AT24C64_ITEM_E 一一对应） */
static const HAL_AT24C64_ITEM_DESC_T s_at24c64_item_table[HAL_AT24C64_ITEM_MAX] = {
    [HAL_AT24C64_ITEM_UPG_FW_LEN]    = { HAL_AT24C64_PART_UPG_INFO, DEF_EE_OFF_UPG_FW_LEN,    DEF_EE_SIZE_U32 },
    [HAL_AT24C64_ITEM_UPG_CRC_VALUE] = { HAL_AT24C64_PART_UPG_INFO, DEF_EE_OFF_UPG_CRC_VALUE, DEF_EE_SIZE_U32 },
    [HAL_AT24C64_ITEM_UPG_MAGIC]     = { HAL_AT24C64_PART_UPG_INFO, DEF_EE_OFF_UPG_MAGIC,     DEF_EE_SIZE_U32 },
};
/*
*********************************************************************************************************
*                                         LOCAL GLOBAL VARIABLES
*********************************************************************************************************
*/
static uint8_t s_inited = 0U;

/*
*********************************************************************************************************
*                                        LOCAL FUNCTION PROTOTYPES
*********************************************************************************************************
*/
static int Hal_At24c64ResolveAddr(HAL_AT24C64_PART_E part, uint32_t offset, uint32_t len, uint16_t *phys_addr);
static int Hal_At24c64ResolveItem(HAL_AT24C64_ITEM_E item, uint32_t len, const HAL_AT24C64_ITEM_DESC_T **desc_out);
/*
*********************************************************************************************************
*                                            LOCAL FUNCTIONS
*********************************************************************************************************
*/

/*
    功能：校验分区与偏移范围，将逻辑偏移转换为芯片物理地址
*/
static int Hal_At24c64ResolveAddr(HAL_AT24C64_PART_E part, uint32_t offset, uint32_t len, uint16_t *phys_addr)
{
    const HAL_AT24C64_PART_DESC_T *desc;

    if (!s_inited) {
        return HAL_AT24C64_ERR_NOT_INIT;
    }
    if (part >= HAL_AT24C64_PART_MAX || phys_addr == NULL) {
        return HAL_AT24C64_ERR_PARAM;
    }

    desc = &s_at24c64_part_table[part];
    if (offset >= desc->Size || len > (desc->Size - offset)) {
        return HAL_AT24C64_ERR_RANGE;
    }

    *phys_addr = (uint16_t)(desc->BaseAddr + offset);
    return HAL_AT24C64_OK;
}
/*
    功能：查表校验参数项 ID 与访问长度，返回参数项描述符
*/
static int Hal_At24c64ResolveItem(HAL_AT24C64_ITEM_E item, uint32_t len, const HAL_AT24C64_ITEM_DESC_T **desc_out)
{
    const HAL_AT24C64_ITEM_DESC_T *desc;

    if (item >= HAL_AT24C64_ITEM_MAX || desc_out == NULL) {
        return HAL_AT24C64_ERR_PARAM;
    }

    desc = &s_at24c64_item_table[item];
    if (len != desc->Size) {
        return HAL_AT24C64_ERR_PARAM;
    }

    *desc_out = desc;
    return HAL_AT24C64_OK;
}

/*
*********************************************************************************************************
*                                            GLOBAL FUNCTIONS
*********************************************************************************************************
*/

int Hal_At24c64Init(void)
{
    uint32_t i;
    int      ret;

    s_inited = 0U;
    ret      = Drv_At24c64Init();
    if (ret != DRV_AT24C64_OK) {
        LIB_TRACE_ERR("AT24C64 drv init failed: %d\r\n", ret);
        return HAL_AT24C64_ERR_DRV;
    }

    /* 1. 校验逻辑分区表是否越过芯片总容量或未按页边界对齐 */
    for (i = 0U; i < (uint32_t)HAL_AT24C64_PART_MAX; i++) {
        uint32_t base = s_at24c64_part_table[i].BaseAddr;
        uint32_t size = s_at24c64_part_table[i].Size;
        if (base >= DEF_DRV_AT24C64_SIZE || size > (DEF_DRV_AT24C64_SIZE - base)) {
            LIB_TRACE_ERR("AT24C64 part[%lu] out of chip size\r\n", (unsigned long)i);
            return HAL_AT24C64_ERR_RANGE;
        }
        if ((base % DEF_DRV_AT24C64_PAGE_SIZE) != 0UL || (size % DEF_DRV_AT24C64_PAGE_SIZE) != 0UL) {
            LIB_TRACE_ERR("AT24C64 part[%lu] not page aligned\r\n", (unsigned long)i);
            return HAL_AT24C64_ERR_PARAM;
        }
    }
    /* 2. 校验参数项映射表是否全部落在所属分区边界内 */
    for (i = 0U; i < (uint32_t)HAL_AT24C64_ITEM_MAX; i++) {
        HAL_AT24C64_PART_E part = s_at24c64_item_table[i].Part;
        uint32_t           off  = s_at24c64_item_table[i].Offset;
        uint32_t           len  = s_at24c64_item_table[i].Size;
        if (part >= HAL_AT24C64_PART_MAX || len == 0UL) {
            LIB_TRACE_ERR("AT24C64 item[%lu] invalid desc\r\n", (unsigned long)i);
            return HAL_AT24C64_ERR_PARAM;
        }
        if (off >= s_at24c64_part_table[part].Size || len > (s_at24c64_part_table[part].Size - off)) {
            LIB_TRACE_ERR("AT24C64 item[%lu] out of part range\r\n", (unsigned long)i);
            return HAL_AT24C64_ERR_RANGE;
        }
    }

    s_inited = 1U;
    LIB_TRACE_INFO("AT24C64 ready, Size=%luB\r\n", (unsigned long)DEF_DRV_AT24C64_SIZE);
    return HAL_AT24C64_OK;
}
int Hal_At24c64GetPartInfo(HAL_AT24C64_PART_E part, HAL_AT24C64_PART_DESC_T *desc)
{
    if (part >= HAL_AT24C64_PART_MAX || desc == NULL) {
        return HAL_AT24C64_ERR_PARAM;
    }

    *desc = s_at24c64_part_table[part];
    return HAL_AT24C64_OK;
}
int Hal_At24c64Read(HAL_AT24C64_PART_E part, uint32_t offset, uint8_t *buf, uint32_t len)
{
    uint16_t phys_addr = 0U;
    int      ret;

    if (buf == NULL) {
        return HAL_AT24C64_ERR_PARAM;
    }
    if (len == 0U) {
        return HAL_AT24C64_OK;
    }

    ret = Hal_At24c64ResolveAddr(part, offset, len, &phys_addr);
    if (ret != HAL_AT24C64_OK) {
        return ret;
    }

    ret = Drv_At24c64Read(phys_addr, buf, len);
    return (ret == DRV_AT24C64_OK) ? HAL_AT24C64_OK : HAL_AT24C64_ERR_DRV;
}
int Hal_At24c64Write(HAL_AT24C64_PART_E part, uint32_t offset, const uint8_t *buf, uint32_t len)
{
    uint16_t phys_addr = 0U;
    int      ret;

    if (buf == NULL) {
        return HAL_AT24C64_ERR_PARAM;
    }
    if (len == 0U) {
        return HAL_AT24C64_OK;
    }

    ret = Hal_At24c64ResolveAddr(part, offset, len, &phys_addr);
    if (ret != HAL_AT24C64_OK) {
        return ret;
    }

    ret = Drv_At24c64Write(phys_addr, buf, len);
    return (ret == DRV_AT24C64_OK) ? HAL_AT24C64_OK : HAL_AT24C64_ERR_DRV;
}
int Hal_At24c64WriteVerify(HAL_AT24C64_PART_E part, uint32_t offset, const uint8_t *buf, uint32_t len)
{
    uint8_t  verify_buf[DEF_HAL_AT24C64_CHUNK_SIZE];
    uint32_t pos = 0UL;
    uint32_t chunk;
    int      ret;

    ret = Hal_At24c64Write(part, offset, buf, len);
    if (ret != HAL_AT24C64_OK) {
        return ret;
    }

    while (pos < len) {
        chunk = ((len - pos) > DEF_HAL_AT24C64_CHUNK_SIZE) ? DEF_HAL_AT24C64_CHUNK_SIZE : (len - pos);
        ret   = Hal_At24c64Read(part, offset + pos, verify_buf, chunk);
        if (ret != HAL_AT24C64_OK) {
            return ret;
        }
        if (memcmp(&buf[pos], verify_buf, chunk) != 0) {
            return HAL_AT24C64_ERR_VERIFY;
        }
        pos += chunk;
    }

    return HAL_AT24C64_OK;
}
int Hal_At24c64WriteItem(HAL_AT24C64_ITEM_E item, const void *data, uint32_t len)
{
    const HAL_AT24C64_ITEM_DESC_T *desc = NULL;
    int                            ret;

    if (data == NULL) {
        return HAL_AT24C64_ERR_PARAM;
    }

    ret = Hal_At24c64ResolveItem(item, len, &desc);
    if (ret != HAL_AT24C64_OK) {
        return ret;
    }

    return Hal_At24c64WriteVerify(desc->Part, desc->Offset, (const uint8_t *)data, len);
}
int Hal_At24c64ReadItem(HAL_AT24C64_ITEM_E item, void *data, uint32_t len)
{
    const HAL_AT24C64_ITEM_DESC_T *desc = NULL;
    int                            ret;

    if (data == NULL) {
        return HAL_AT24C64_ERR_PARAM;
    }

    ret = Hal_At24c64ResolveItem(item, len, &desc);
    if (ret != HAL_AT24C64_OK) {
        return ret;
    }

    return Hal_At24c64Read(desc->Part, desc->Offset, (uint8_t *)data, len);
}

/*
*********************************************************************************************************
*                                               MODULE END
*********************************************************************************************************
*/