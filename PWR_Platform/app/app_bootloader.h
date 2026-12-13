/*
*********************************************************************************************************
*                                                 MODULE
*********************************************************************************************************
*/
#ifndef __APPBOOTLOADER_H__
#define __APPBOOTLOADER_H__

/*
*********************************************************************************************************
*                                                 EXTERNS
*********************************************************************************************************
*/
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
#include "main.h"
#include "hal_bootloader.h"

/*
*********************************************************************************************************
*                                                 DEFINES
*********************************************************************************************************
*/

/*
*********************************************************************************************************
*                                               DATA TYPES
*********************************************************************************************************
*/
typedef enum app_bootloader_receive_state {
    BOOTLOADER_RECEIVE_INIT = 0,
    BOOTLOADER_RECEIVE_IDEL,
    BOOTLOADER_RECEIVE_UPGRADE_INFO,
    BOOTLOADER_SAVE_UPGRADE_INFO,
    BOOTLOADER_ERASE_W25Q32_FLASH,
    BOOTLOADER_WRITE_W25Q32_FLASH,
    BOOTLOADER_RECEIVE_WORK,
} APP_BOOTLOADER_RECEIVE_STATE;

typedef union {
    uint32_t word;
    uint8_t  bytes[4];
} U32_BYTES_T;

typedef struct app_upgrade_info_t {
    U32_BYTES_T firmware_len;
    U32_BYTES_T crc_value;
} APP_UPGRADE_INFO_T;

DEF_APP_BOOTLOADER_EXT uint8_t                             bootLoaderReceiverBuff[BOOTLOADER_UART_RECEIVE_BUFF_SIZE + 1U];
DEF_APP_BOOTLOADER_EXT volatile APP_BOOTLOADER_RECEIVE_STATE bootloader_state;
DEF_APP_BOOTLOADER_EXT APP_UPGRADE_INFO_T                   g_upgrade_info;

/*
*********************************************************************************************************
*                                           FUNCTION PROTOTYPES
*********************************************************************************************************
*/
DEF_APP_BOOTLOADER_EXT void App_BootLoader_Receive_Work(void);

/*
*********************************************************************************************************
*                                               MODULE END
*********************************************************************************************************
*/
#endif /* __APPBOOTLOADER_H__ */
