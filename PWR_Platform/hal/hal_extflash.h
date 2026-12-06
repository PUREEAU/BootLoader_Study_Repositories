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
* Filename      : hal_extflash.h
* Version       : V1.00.00
* Programmer(s) : PUREEAU
*********************************************************************************************************
* Note(s)       : L4 硬件抽象与存储服务层 - 外置 Flash 逻辑分区管理服务
*
*********************************************************************************************************
*/

/*
*********************************************************************************************************
*                                                 MODULE
*********************************************************************************************************
*/
#ifndef __HAL_EXTFLASH_H__
#define __HAL_EXTFLASH_H__

/*
*********************************************************************************************************
*                                          INCLUDE HEADER FILES
*********************************************************************************************************
*/
#include <stdint.h>
#include "drv_extflash_adapt.h"
/*
*********************************************************************************************************
*                                                 EXTERNS
*********************************************************************************************************
*/
#ifdef DEF_HAL_EXTFLASH_MODULE
#define DEF_HAL_EXTFLASH_EXT
#else
#define DEF_HAL_EXTFLASH_EXT extern
#endif
/*
*********************************************************************************************************
*                                                 DEFINES
*********************************************************************************************************
*/
/* 4MB 外置 Flash 分区规划（全部按 64KB 块边界对齐） */
#define DEF_HAL_EXTFLASH_OTA_DL_ADDR        (0x000000UL)    /* 1024KB: OTA 升级下载区 */
#define DEF_HAL_EXTFLASH_OTA_DL_SIZE        (0x100000UL)

#define DEF_HAL_EXTFLASH_OTA_BAK_ADDR       (0x100000UL)    /* 1024KB: 出厂/回滚备份区 */
#define DEF_HAL_EXTFLASH_OTA_BAK_SIZE       (0x100000UL)

#define DEF_HAL_EXTFLASH_PARAM_ADDR         (0x200000UL)    /* 256KB : 配置参数区     */
#define DEF_HAL_EXTFLASH_PARAM_SIZE         (0x040000UL)

#define DEF_HAL_EXTFLASH_LOG_ADDR           (0x240000UL)    /* 1792KB: 日志/黑匣子区  */
#define DEF_HAL_EXTFLASH_LOG_SIZE           (0x1C0000UL)
/*
*********************************************************************************************************
*                                               DATA TYPES
*********************************************************************************************************
*/
typedef enum hal_extflash_err_e {
    HAL_EXTFLASH_OK           = 0,
    HAL_EXTFLASH_ERR_PARAM    = -1,
    HAL_EXTFLASH_ERR_NOT_INIT = -2,
    HAL_EXTFLASH_ERR_RANGE    = -3,
    HAL_EXTFLASH_ERR_DRV      = -4,
    HAL_EXTFLASH_ERR_VERIFY   = -5,
} HAL_EXTFLASH_ERR_E;

typedef enum hal_extflash_part_e {
    HAL_EXTFLASH_PART_OTA_DL = 0,       /* OTA 固件下载分区 */
    HAL_EXTFLASH_PART_OTA_BAK,          /* 固件备份分区     */
    HAL_EXTFLASH_PART_PARAM,            /* 系统参数分区     */
    HAL_EXTFLASH_PART_LOG,              /* 日志存储池分区   */
    HAL_EXTFLASH_PART_MAX,
} HAL_EXTFLASH_PART_E;

typedef struct hal_extflash_part_desc_t {
    const char *Name;
    uint32_t    BaseAddr;
    uint32_t    Size;
} HAL_EXTFLASH_PART_DESC_T;
/*
*********************************************************************************************************
*                                           FUNCTION PROTOTYPES
*********************************************************************************************************
*/
DEF_HAL_EXTFLASH_EXT int Hal_ExtFlashInit(void);
DEF_HAL_EXTFLASH_EXT int Hal_ExtFlashGetChipInfo(DRV_EXTFLASH_INFO_T *info);
DEF_HAL_EXTFLASH_EXT int Hal_ExtFlashGetPartInfo(HAL_EXTFLASH_PART_E part, HAL_EXTFLASH_PART_DESC_T *desc);
DEF_HAL_EXTFLASH_EXT int Hal_ExtFlashRead(HAL_EXTFLASH_PART_E part, uint32_t offset, uint8_t *buf, uint32_t len);
/* NOR programming only clears bits; erase the affected sectors before rewriting. */
DEF_HAL_EXTFLASH_EXT int Hal_ExtFlashWrite(HAL_EXTFLASH_PART_E part, uint32_t offset, const uint8_t *buf, uint32_t len);
DEF_HAL_EXTFLASH_EXT int Hal_ExtFlashWriteVerify(HAL_EXTFLASH_PART_E part, uint32_t offset, const uint8_t *buf, uint32_t len);
/* Erases every 4KB sector touched by the range, including bytes outside the range.
 * The aligned partition boundaries prevent erasing an adjacent partition.
 * Call from the main loop/task with SysTick running, never from an ISR. */
DEF_HAL_EXTFLASH_EXT int Hal_ExtFlashErase(HAL_EXTFLASH_PART_E part, uint32_t offset, uint32_t len);
DEF_HAL_EXTFLASH_EXT int Hal_ExtFlashErasePart(HAL_EXTFLASH_PART_E part);
DEF_HAL_EXTFLASH_EXT int Hal_ExtFlashCalcCrc32(HAL_EXTFLASH_PART_E part, uint32_t offset, uint32_t len, uint32_t *crc_out);

/*
*********************************************************************************************************
*                                               MODULE END
*********************************************************************************************************
*/
#endif /* __HAL_EXTFLASH_H__ */
