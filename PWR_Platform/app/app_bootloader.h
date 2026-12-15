/*
*********************************************************************************************************
*                                               Bootloader App Module
* Filename      : app_bootloader.h
* Version       : V1.00.00
* Programmer(s) : PUREEAU
*********************************************************************************************************
* Note(s)       : L5 应用业务层（APP = Application）
*                 负责 App 端 OTA（Over-The-Air 空中升级）固件接收状态机与 Bootloader 升级调度状态机
*********************************************************************************************************
*/
#ifndef __APP_BOOTLOADER_H__
#define __APP_BOOTLOADER_H__

/*
*********************************************************************************************************
*                                                 EXTERNS
*********************************************************************************************************
*/
/* EXT = External 外部声明宏：在模块 .c 中定义为空，在其他文件中展开为 extern */
#ifdef DEF_APP_BOOTLOADER_MODULE
    #define DEF_APP_BOOTLOADER_EXT
#else
    #define DEF_APP_BOOTLOADER_EXT extern
#endif
/*
*********************************************************************************************************
*                                          INCLUDE HEADER FILES
*********************************************************************************************************
*/
#include <stdbool.h>
#include "main.h"
#include "hal_bootloader.h"
#include "hal_flash.h"
/*
*********************************************************************************************************
*                                               DATA TYPES
*********************************************************************************************************
*/
/* App 端 OTA 接收状态机枚举（OTA = Over-The-Air 空中升级，INFO = Information 信息，IDEL 为历史拼写保留） */
typedef enum app_bootloader_receive_state {
    BOOTLOADER_RECEIVE_INIT = 0,        /* INIT = Initialize（初始化接收缓冲区与串口中断） */
    BOOTLOADER_RECEIVE_IDEL,            /* IDLE（空闲等待上位机升级头） */
    BOOTLOADER_RECEIVE_UPGRADE_INFO,    /* 解析上位机发送的固件长度与 CRC32 头信息 */
    BOOTLOADER_SAVE_UPGRADE_INFO,       /* 将升级信息写入 AT24C64 EEPROM 保存 */
    BOOTLOADER_ERASE_W25Q32_FLASH,      /* 擦除外部 Flash OTA 下载分区 */
    BOOTLOADER_WRITE_W25Q32_FLASH,      /* 接收分帧数据包并写入外部 Flash */
    BOOTLOADER_RECEIVE_WORK,            /* 预留接收工作态 */
} APP_BOOTLOADER_RECEIVE_STATE;
/* Bootloader 端升级主状态机枚举（E = Enum 枚举，CRC = 循环冗余校验，UART = 通用异步收发器，APP = 应用程序） */
typedef enum app_bootloader_state_e {
    BOOTLOADER_INIT = 0,                /* INIT = Initialize（初始化 Bootloader 状态） */
    BOOTLOADER_IDLE,                    /* IDLE（空闲状态） */
    BOOTLOADER_WAITKEYTOWORKMODE,       /* 等待按键选择工作模式（短按/长按/超时跳转） */
    BOOTLOADER_FLASHUPGRADE_WORK,       /* 从外部 Flash OTA 下载区搬运固件到片内 Flash */
    BOOTLOADER_BACKUPUPGRADE_WORK,      /* 从外部 Flash 备份区恢复固件（TODO） */
    BOOTLOADER_UARTUPGRADE_WORK,        /* 通过 UART 串口直接接收固件升级（TODO） */
    BOOTLOADER_CRCUPGRADE_FLASH,        /* 校验片内 App 区固件 CRC32（TODO） */
    BOOTLOADER_JUMPTOAPP,               /* 跳转到片内 App 应用程序执行（TODO） */
} APP_BOOTLOADER_STATE_E;
/* 32 位整型与 4 字节数组共用体（U32 = uint32_t 32 位无符号整型） */
typedef union {
    uint32_t word;                      /* 32 位整字访问 */
    uint8_t  bytes[4];                  /* 4 字节小端字节数组访问 */
} U32_BYTES_T;

/* 固件升级头信息结构体（T = Type 类型，LEN = Length 长度，CRC = 循环冗余校验） */
typedef struct app_upgrade_info_t {
    U32_BYTES_T firmware_len;           /* 固件总长度（字节） */
    U32_BYTES_T crc_value;              /* 整包固件 CRC32 校验值 */
} APP_UPGRADE_INFO_T;
/*
*********************************************************************************************************
*                                            GLOBAL VARIABLES
*********************************************************************************************************
*/
/* 串口空闲中断接收缓冲区（BUFF = Buffer 缓冲区，多留 1 字节存字符串结束符 '\0'） */
DEF_APP_BOOTLOADER_EXT uint8_t                              bootLoaderReceiverBuff[BOOTLOADER_UART_RECEIVE_BUFF_SIZE + 1U];
/* App 端接收状态机当前状态（供 L4 串口接收回调读取与切换） */
DEF_APP_BOOTLOADER_EXT volatile APP_BOOTLOADER_RECEIVE_STATE app_bootloader_state;
/* 当前解析到的固件升级头信息 */
DEF_APP_BOOTLOADER_EXT APP_UPGRADE_INFO_T                    g_upgrade_info;
/*
*********************************************************************************************************
*                                           FUNCTION PROTOTYPES
*********************************************************************************************************
*/
DEF_APP_BOOTLOADER_EXT void App_BootLoader_Receive_Work(void);
DEF_APP_BOOTLOADER_EXT void App_BootLoader_Work(void);
DEF_APP_BOOTLOADER_EXT bool App_BootLoader_JumpToApp(void);

/*
*********************************************************************************************************
*                                               MODULE END
*********************************************************************************************************
*/
#endif /* __APP_BOOTLOADER_H__ */
