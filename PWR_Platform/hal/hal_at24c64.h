/*
*********************************************************************************************************
*                                                 MODULE
*********************************************************************************************************
*/
#ifndef __HAL_AT24C64_H__
#define __HAL_AT24C64_H__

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
#ifdef DEF_HAL_AT24C64_MODULE
#define DEF_HAL_AT24C64_EXT
#else
#define DEF_HAL_AT24C64_EXT extern
#endif
/*
*********************************************************************************************************
*                                                 DEFINES
*********************************************************************************************************
*/
/* 8KB AT24C64 EEPROM 分区规划（按 32B 页边界对齐，总容量 0x2000 = 8192B） */
#define DEF_HAL_AT24C64_UPG_INFO_ADDR       (0x0000UL)    /* 256B  : Bootloader 升级信息区 */
#define DEF_HAL_AT24C64_UPG_INFO_SIZE       (0x0100UL)

#define DEF_HAL_AT24C64_PARAM_ADDR          (0x0100UL)    /* 1792B : 系统运行参数区        */
#define DEF_HAL_AT24C64_PARAM_SIZE          (0x0700UL)

#define DEF_HAL_AT24C64_CALIB_ADDR          (0x0800UL)    /* 2048B : 校准/配置参数区       */
#define DEF_HAL_AT24C64_CALIB_SIZE          (0x0800UL)

#define DEF_HAL_AT24C64_USER_ADDR           (0x1000UL)    /* 4096B : 用户预留存储区        */
#define DEF_HAL_AT24C64_USER_SIZE           (0x1000UL)
/*
*********************************************************************************************************
*                                               DATA TYPES
*********************************************************************************************************
*/
/* 1. 服务错误码 */
typedef enum hal_at24c64_err_e {
    HAL_AT24C64_OK           =  0,          /* 操作成功               */
    HAL_AT24C64_ERR_PARAM    = -1,          /* 参数非法或长度不匹配   */
    HAL_AT24C64_ERR_NOT_INIT = -2,          /* 模块未初始化           */
    HAL_AT24C64_ERR_RANGE    = -3,          /* 地址或分区越界         */
    HAL_AT24C64_ERR_DRV      = -4,          /* 底层驱动返回错误       */
    HAL_AT24C64_ERR_VERIFY   = -5,          /* 写后回读校验不一致     */
} HAL_AT24C64_ERR_E;

/* 2. 逻辑分区定义 */
typedef enum hal_at24c64_part_e {
    HAL_AT24C64_PART_UPG_INFO = 0,          /* Bootloader 升级信息区  */
    HAL_AT24C64_PART_PARAM,                 /* 系统运行参数区         */
    HAL_AT24C64_PART_CALIB,                 /* 校准/配置参数区        */
    HAL_AT24C64_PART_USER,                  /* 用户预留存储区         */
    HAL_AT24C64_PART_MAX,
} HAL_AT24C64_PART_E;
typedef struct hal_at24c64_part_desc_t {
    const char *Name;                       /* 分区名称               */
    uint32_t    BaseAddr;                   /* 分区起始物理地址       */
    uint32_t    Size;                       /* 分区容量（字节）       */
} HAL_AT24C64_PART_DESC_T;

/* 3. 参数项 ID（新增字段时只需在此追加枚举，并在 hal_at24c64.c 映射表往后接偏移） */
typedef enum hal_at24c64_item_e {
    HAL_AT24C64_ITEM_UPG_FW_LEN = 0,        /* 升级固件长度 (4B)      */
    HAL_AT24C64_ITEM_UPG_CRC_VALUE,         /* 升级固件 CRC32 (4B)    */
    HAL_AT24C64_ITEM_UPG_MAGIC,             /* 升级有效魔数 (4B)      */
    HAL_AT24C64_ITEM_MAX,
} HAL_AT24C64_ITEM_E;
/*
*********************************************************************************************************
*                                           FUNCTION PROTOTYPES
*********************************************************************************************************
*/
/* 初始化与分区信息查询 */
DEF_HAL_AT24C64_EXT int Hal_At24c64Init(void);
DEF_HAL_AT24C64_EXT int Hal_At24c64GetPartInfo(HAL_AT24C64_PART_E part, HAL_AT24C64_PART_DESC_T *desc);

/* 分区字节流读写（适合批量数据） */
DEF_HAL_AT24C64_EXT int Hal_At24c64Read(HAL_AT24C64_PART_E part, uint32_t offset, uint8_t *buf, uint32_t len);
DEF_HAL_AT24C64_EXT int Hal_At24c64Write(HAL_AT24C64_PART_E part, uint32_t offset, const uint8_t *buf, uint32_t len);
DEF_HAL_AT24C64_EXT int Hal_At24c64WriteVerify(HAL_AT24C64_PART_E part, uint32_t offset, const uint8_t *buf, uint32_t len);

/* 参数项按 ID 读写（自动查表定位与长度校验，写入自带回读校验） */
DEF_HAL_AT24C64_EXT int Hal_At24c64WriteItem(HAL_AT24C64_ITEM_E item, const void *data, uint32_t len);
DEF_HAL_AT24C64_EXT int Hal_At24c64ReadItem(HAL_AT24C64_ITEM_E item, void *data, uint32_t len);
/*
*********************************************************************************************************
*                                               MODULE END
*********************************************************************************************************
*/
#endif /* __HAL_AT24C64_H__ */