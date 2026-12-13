/*
*********************************************************************************************************
*                                                  app_bootloader
*                                               app_bootloader Application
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
*                                               app_bootloader Application
* Filename      : app_bootloader.c
* Version       : V1.00.00
* Programmer(s) : PUREEAU
*********************************************************************************************************
* Note(s)       : TBD
*
*********************************************************************************************************
*/

/*
*********************************************************************************************************
*                                              INCLUDE FILES
*********************************************************************************************************
*/
#define DEF_APP_BOOTLOADER_MODULE

#include "app_bootloader.h"
#include "usart.h"
#include "stdio.h"
#include "string.h"
#include "stdbool.h"
#include "stdlib.h"
#include "hal_extflash.h"
#include "hal_at24c64.h"
#include "hal_bootloader.h"
#include "lib_trace.h"

/*
*********************************************************************************************************
*                                              LOCAL DEFINES
*********************************************************************************************************
*/
/* 上位机升级头信息协议关键字与单位标识（CRC32 = 32 位循环冗余校验） */
#define UPGRADE_KEY_START_LENGTH    "StartLength:"
#define UPGRADE_KEY_CRC32           "CRC32:"
#define UPGRADE_UNIT_BYTE           'B'

/* 升级有效标志魔数：UPG = Upgrade 升级，MAGIC = 魔数，须与 Bootloader 工程约定一致 */
#define APP_BOOTLOADER_UPG_MAGIC    (0x5A5AA5A5UL)

/*
*********************************************************************************************************
*                                            LOCAL DATA_TYPES
*********************************************************************************************************
*/
typedef struct app_upgrade_receive_context_t {
    uint32_t written_bytes;
    uint16_t expected_sequence;
    uint16_t total_packets;
    bool     is_started;
} APP_UPGRADE_RECEIVE_CONTEXT_T;

typedef enum app_bootloader_unpack_result_e {
    BOOTLOADER_UNPACK_WAIT_MORE = 0,
    BOOTLOADER_UNPACK_OK,
    BOOTLOADER_UNPACK_ERROR_SEQUENCE,
    BOOTLOADER_UNPACK_ERROR_CRC,
    BOOTLOADER_UNPACK_ERROR_FLASH,
} APP_BOOTLOADER_UNPACK_RESULT_E;
/*
*********************************************************************************************************
*                                             LOCAL CONSTANTS
*********************************************************************************************************
*/

uint8_t bootLoaderReceiverBuff[BOOTLOADER_UART_RECEIVE_BUFF_SIZE + 1U];

/*
*********************************************************************************************************
*                                            LOCAL DATA_TYPES
*********************************************************************************************************
*/

volatile APP_BOOTLOADER_RECEIVE_STATE bootloader_state = BOOTLOADER_RECEIVE_INIT;
APP_UPGRADE_INFO_T g_upgrade_info = {0};

/*
*********************************************************************************************************
*                                         LOCAL GLOBAL VARIABLES
*********************************************************************************************************
*/
static APP_UPGRADE_RECEIVE_CONTEXT_T s_upgrade_receive_context = {0};

/*
*********************************************************************************************************
*                                        LOCAL FUNCTION PROTOTYPES
*********************************************************************************************************
*/
static bool                           Parse_Upgrade_Info(const uint8_t *buf);
static APP_BOOTLOADER_UNPACK_RESULT_E BootLoader_UnpackAndWriteOneFrame(void);

/* 上位机发送数据
  StartLength:32768B;CRC32:0xAFD4A3DF
*/
static bool Parse_Upgrade_Info(const uint8_t *buf)
{
    const char *p = (const char *)buf;          /* 只转这一次 */

    const char *p_len = strstr(p, UPGRADE_KEY_START_LENGTH);
    const char *p_crc = strstr(p, UPGRADE_KEY_CRC32);
    if (p_len == NULL || p_crc == NULL) {
        return false;
    }

    char *endptr = NULL;

    p_len += strlen(UPGRADE_KEY_START_LENGTH);
    unsigned long len = strtoul(p_len, &endptr, 10);
    if (endptr == p_len || *endptr != UPGRADE_UNIT_BYTE) {
        return false;
    }

    p_crc += strlen(UPGRADE_KEY_CRC32);
    unsigned long crc = strtoul(p_crc, &endptr, 16);
    if (endptr == p_crc) {
        return false;
    }

    if (len == 0UL || len > DEF_HAL_EXTFLASH_OTA_DL_SIZE) {
        return false;
    }

    g_upgrade_info.firmware_len.word = (uint32_t)len;
    g_upgrade_info.crc_value.word    = (uint32_t)crc;
    return true;
}

/**
 * @brief  从串口环形缓冲区中解析并写入一帧固件数据到外置 Flash
 * @retval APP_BOOTLOADER_UNPACK_RESULT_E 单帧解包与写入结果
 */
static APP_BOOTLOADER_UNPACK_RESULT_E BootLoader_UnpackAndWriteOneFrame(void)
{
    uint8_t  frame_buffer[DEF_HAL_BOOTLOADER_FRAME_MAX_BYTES];
    uint16_t payload_length;
    uint16_t frame_length;
    uint16_t received_crc16;
    uint16_t calculated_crc16;
    uint16_t packet_sequence;
    uint16_t total_packets;

    while (Hal_BootloaderRingAvailable() >= DEF_HAL_BOOTLOADER_FRAME_OVERHEAD_BYTES) {
        if (Hal_BootloaderRingPeekAt(0U) != DEF_HAL_BOOTLOADER_FRAME_HEAD_0 ||
            Hal_BootloaderRingPeekAt(1U) != DEF_HAL_BOOTLOADER_FRAME_HEAD_1) {
            Hal_BootloaderRingDrop(1U);
            continue;
        }

        payload_length = (uint16_t)Hal_BootloaderRingPeekAt(6U) |
                         (uint16_t)((uint16_t)Hal_BootloaderRingPeekAt(7U) << 8U);
        if (payload_length == 0U || payload_length > DEF_HAL_BOOTLOADER_FRAME_MAX_PAYLOAD) {
            Hal_BootloaderRingDrop(1U);
            continue;
        }

        frame_length = (uint16_t)(DEF_HAL_BOOTLOADER_FRAME_OVERHEAD_BYTES + payload_length);
        if (Hal_BootloaderRingAvailable() < frame_length) {
            return BOOTLOADER_UNPACK_WAIT_MORE;
        }

        (void)Hal_BootloaderRingPeekBlock(0U, frame_buffer, frame_length);
        if (frame_buffer[10U + payload_length] != DEF_HAL_BOOTLOADER_FRAME_TAIL_0 ||
            frame_buffer[11U + payload_length] != DEF_HAL_BOOTLOADER_FRAME_TAIL_1) {
            Hal_BootloaderRingDrop(1U);
            continue;
        }

        received_crc16   = (uint16_t)frame_buffer[8U + payload_length] |
                           (uint16_t)((uint16_t)frame_buffer[9U + payload_length] << 8U);
        calculated_crc16 = Hal_BootloaderCalcCrc16Modbus(frame_buffer, (uint16_t)(8U + payload_length));
        if (received_crc16 != calculated_crc16) {
            Hal_BootloaderRingDrop(frame_length);
            return BOOTLOADER_UNPACK_ERROR_CRC;
        }

        packet_sequence = (uint16_t)frame_buffer[2] | (uint16_t)((uint16_t)frame_buffer[3] << 8U);
        total_packets   = (uint16_t)frame_buffer[4] | (uint16_t)((uint16_t)frame_buffer[5] << 8U);
        Hal_BootloaderRingDrop(frame_length);

        if (!s_upgrade_receive_context.is_started) {
            if (packet_sequence != 0U || total_packets == 0U) {
                return BOOTLOADER_UNPACK_ERROR_SEQUENCE;
            }
            s_upgrade_receive_context.total_packets = total_packets;
            s_upgrade_receive_context.is_started    = true;
        } else {
            if (packet_sequence != s_upgrade_receive_context.expected_sequence ||
                total_packets != s_upgrade_receive_context.total_packets) {
                return BOOTLOADER_UNPACK_ERROR_SEQUENCE;
            }
        }

        if ((s_upgrade_receive_context.written_bytes + (uint32_t)payload_length) >
            g_upgrade_info.firmware_len.word) {
            return BOOTLOADER_UNPACK_ERROR_FLASH;
        }

        if (Hal_ExtFlashWriteVerify(HAL_EXTFLASH_PART_OTA_DL,
                                    s_upgrade_receive_context.written_bytes,
                                    &frame_buffer[8],
                                    (uint32_t)payload_length) != HAL_EXTFLASH_OK) {
            return BOOTLOADER_UNPACK_ERROR_FLASH;
        }

        s_upgrade_receive_context.written_bytes += (uint32_t)payload_length;
        s_upgrade_receive_context.expected_sequence++;
        return BOOTLOADER_UNPACK_OK;
    }

    return BOOTLOADER_UNPACK_WAIT_MORE;
}

/*
*********************************************************************************************************
*                                       LOCAL CONFIGURATION ERRORS
*********************************************************************************************************
*/

/*
*********************************************************************************************************
*                                       GLOBAL FUNCTION PROTOTYPES
*********************************************************************************************************
*/

/*
*********************************************************************************************************
*                                            GLOBAL FUNCTIONS
*********************************************************************************************************
*/

void App_BootLoader_Receive_Work(void)
{
    switch (bootloader_state) {
        case BOOTLOADER_RECEIVE_INIT: {
            memset(bootLoaderReceiverBuff, '\0', BOOTLOADER_UART_RECEIVE_BUFF_SIZE);
            HAL_UARTEx_ReceiveToIdle_IT(&huart1, bootLoaderReceiverBuff, BOOTLOADER_UART_RECEIVE_BUFF_SIZE);
            bootloader_state = BOOTLOADER_RECEIVE_IDEL;
        }
            break;
        case BOOTLOADER_RECEIVE_IDEL: {
        }
            break;

        case BOOTLOADER_RECEIVE_UPGRADE_INFO: {
            if (Parse_Upgrade_Info(bootLoaderReceiverBuff)) {
                bootloader_state = BOOTLOADER_SAVE_UPGRADE_INFO;
            } else {
                memset(bootLoaderReceiverBuff, '\0', BOOTLOADER_UART_RECEIVE_BUFF_SIZE);
                bootloader_state = BOOTLOADER_RECEIVE_IDEL;
            }
        }
            break;
        case BOOTLOADER_SAVE_UPGRADE_INFO: {
            if (Hal_At24c64WriteItem(HAL_AT24C64_ITEM_UPG_FW_LEN,
                                     g_upgrade_info.firmware_len.bytes,
                                     sizeof(g_upgrade_info.firmware_len.bytes)) != HAL_AT24C64_OK ||
                Hal_At24c64WriteItem(HAL_AT24C64_ITEM_UPG_CRC_VALUE,
                                     g_upgrade_info.crc_value.bytes,
                                     sizeof(g_upgrade_info.crc_value.bytes)) != HAL_AT24C64_OK) {
                LIB_TRACE_ERR("Upgrade information save failed\r\n");
                bootloader_state = BOOTLOADER_RECEIVE_IDEL;
            } else {
                bootloader_state = BOOTLOADER_ERASE_W25Q32_FLASH;
            }
        }
            break;
        case BOOTLOADER_ERASE_W25Q32_FLASH: {
            if (Hal_ExtFlashErase(HAL_EXTFLASH_PART_OTA_DL, 0U,
                                  g_upgrade_info.firmware_len.word) == HAL_EXTFLASH_OK) {
                Hal_BootloaderRingReset();
                memset(&s_upgrade_receive_context, 0, sizeof(s_upgrade_receive_context));
                LIB_TRACE_INFO("OTA flash erased, ready for packets\r\n");
                bootloader_state = BOOTLOADER_WRITE_W25Q32_FLASH;
            } else {
                LIB_TRACE_ERR("OTA download partition erase failed\r\n");
                bootloader_state = BOOTLOADER_RECEIVE_IDEL;
            }
        }
            break;
        case BOOTLOADER_WRITE_W25Q32_FLASH: {
            APP_BOOTLOADER_UNPACK_RESULT_E unpack_result = BootLoader_UnpackAndWriteOneFrame();

            if (unpack_result == BOOTLOADER_UNPACK_OK) {
                if (s_upgrade_receive_context.is_started &&
                    s_upgrade_receive_context.expected_sequence == s_upgrade_receive_context.total_packets &&
                    s_upgrade_receive_context.written_bytes == g_upgrade_info.firmware_len.word) {
                    uint32_t calculated_crc32 = 0UL;

                    if (Hal_ExtFlashCalcCrc32(HAL_EXTFLASH_PART_OTA_DL,
                                              0UL,
                                              g_upgrade_info.firmware_len.word,
                                              &calculated_crc32) == HAL_EXTFLASH_OK &&
                        calculated_crc32 == g_upgrade_info.crc_value.word) {
                        uint32_t upgrade_magic = APP_BOOTLOADER_UPG_MAGIC;

                        if (Hal_At24c64WriteItem(HAL_AT24C64_ITEM_UPG_MAGIC,
                                                 &upgrade_magic,
                                                 sizeof(upgrade_magic)) == HAL_AT24C64_OK) {
                            LIB_TRACE_INFO("OTA download & CRC32 OK, rebooting...\r\n");
                            HAL_Delay(50U);
                            NVIC_SystemReset();
                        } else {
                            LIB_TRACE_ERR("Write OTA upgrade magic failed!\r\n");
                            memset(&s_upgrade_receive_context, 0, sizeof(s_upgrade_receive_context));
                            Hal_BootloaderRingReset();
                            bootloader_state = BOOTLOADER_RECEIVE_IDEL;
                        }
                    } else {
                        LIB_TRACE_ERR("Whole firmware CRC32 mismatch!\r\n");
                        memset(&s_upgrade_receive_context, 0, sizeof(s_upgrade_receive_context));
                        Hal_BootloaderRingReset();
                        bootloader_state = BOOTLOADER_RECEIVE_IDEL;
                    }
                }
            } else if (unpack_result != BOOTLOADER_UNPACK_WAIT_MORE) {
                LIB_TRACE_ERR("OTA unpack error: %d (expect seq=%u)\r\n",
                              (int)unpack_result, s_upgrade_receive_context.expected_sequence);
                memset(&s_upgrade_receive_context, 0, sizeof(s_upgrade_receive_context));
                Hal_BootloaderRingReset();
                bootloader_state = BOOTLOADER_RECEIVE_IDEL;
            }
        }
            break;
        default:
            break;
    }
}

/*
*********************************************************************************************************
*                                               MODULE END
*********************************************************************************************************
*/
