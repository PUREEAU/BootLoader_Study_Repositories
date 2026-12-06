/*
*********************************************************************************************************
*                                                  DRV
*                                               External Flash Adapter (VTable)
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
*                                               External Flash Adapter (VTable)
* Filename      : drv_extflash_adapt.h
* Version       : V1.00.00
* Programmer(s) : PUREEAU
*********************************************************************************************************
* Note(s)       : L2 驱动与器件适配层 - 外置 Flash 抽象虚表（类比 PWR_Platform drv_afe_adapt）
*
*********************************************************************************************************
*/

/*
*********************************************************************************************************
*                                                 MODULE
*********************************************************************************************************
*/
#ifndef __DRV_EXTFLASH_ADAPT_H__
#define __DRV_EXTFLASH_ADAPT_H__

/*
*********************************************************************************************************
*                                          INCLUDE HEADER FILES
*********************************************************************************************************
*/
#include <stdint.h>
/*
*********************************************************************************************************
*                                                 EXTERNS
*********************************************************************************************************
*/
#ifdef DEF_DRV_EXTFLASH_ADAPT_MODULE
#define DEF_DRV_EXTFLASH_ADAPT_EXT
#else
#define DEF_DRV_EXTFLASH_ADAPT_EXT extern
#endif
/*
*********************************************************************************************************
*                                               DATA TYPES
*********************************************************************************************************
*/
typedef enum drv_extflash_err_e {
    DRV_EXTFLASH_OK           = 0,
    DRV_EXTFLASH_ERR_PARAM    = -1,
    DRV_EXTFLASH_ERR_TIMEOUT  = -2,
    DRV_EXTFLASH_ERR_ID       = -3,
    DRV_EXTFLASH_ERR_NOT_INIT = -4,
    DRV_EXTFLASH_ERR_VERIFY   = -5,
} DRV_EXTFLASH_ERR_E;
typedef struct drv_extflash_info_t {
    uint32_t TotalSize;
    uint32_t PageSize;
    uint32_t SectorSize;
    uint32_t Block32Size;
    uint32_t Block64Size;
    uint32_t JedecId;
} DRV_EXTFLASH_INFO_T;

typedef int (*Drv_ExtFlashInit_Fn)(void);
typedef int (*Drv_ExtFlashReadJedec_Fn)(uint32_t *jedec_id);
typedef int (*Drv_ExtFlashReadMid_Fn)(uint16_t *mid);
typedef int (*Drv_ExtFlashRead_Fn)(uint32_t addr, uint8_t *buf, uint32_t len);
typedef int (*Drv_ExtFlashWrite_Fn)(uint32_t addr, const uint8_t *buf, uint32_t len);
typedef int (*Drv_ExtFlashEraseRange_Fn)(uint32_t addr, uint32_t len);
typedef int (*Drv_ExtFlashGetInfo_Fn)(DRV_EXTFLASH_INFO_T *info);

typedef struct drv_extflash_ops_handle_t {
    Drv_ExtFlashInit_Fn       InitFn;
    Drv_ExtFlashReadJedec_Fn  ReadJedecFn;
    Drv_ExtFlashReadMid_Fn    ReadMidFn;
    Drv_ExtFlashRead_Fn       ReadFn;
    Drv_ExtFlashWrite_Fn      WriteFn;
    Drv_ExtFlashEraseRange_Fn EraseRangeFn;
    Drv_ExtFlashGetInfo_Fn    GetInfoFn;
} DRV_EXTFLASH_OPS_HANDLE_T;

/*
*********************************************************************************************************
*                                           FUNCTION PROTOTYPES
*********************************************************************************************************
*/
DEF_DRV_EXTFLASH_ADAPT_EXT DRV_EXTFLASH_OPS_HANDLE_T *Drv_ExtFlashOpsHandlePtr(void);

/*
*********************************************************************************************************
*                                               MODULE END
*********************************************************************************************************
*/
#endif /* __DRV_EXTFLASH_ADAPT_H__ */
