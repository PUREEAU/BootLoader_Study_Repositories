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
#include "string.h"
#include "stdbool.h"
#include "stdlib.h"
#include "hal_extflash.h"
#include "hal_at24c64.h"
#include "hal_bootloader.h"
#include "hal_flash.h"
#include "hal_led.h"
#include "hal_button.h"
#include "lib_trace.h"

/*
*********************************************************************************************************
*                                              LOCAL DEFINES
*********************************************************************************************************
*/
/* 升级头格式：Mode0,StartLength:32768B;CRC32:0xAFD4A3DF */
#define UPGRADE_KEY_APP_MODE         "Mode0,"
#define UPGRADE_KEY_BACKUP_MODE      "Mode1,"
#define UPGRADE_KEY_START_LENGTH     "StartLength:"
#define UPGRADE_KEY_CRC32            "CRC32:"
#define UPGRADE_UNIT_BYTE            'B'
/* 升级有效标志魔数：UPG = Upgrade 升级，MAGIC = 魔数，须与 Bootloader 工程约定一致 */
#define APP_BOOTLOADER_UPG_MAGIC    (0x5A5AA5A5UL)

/* 片内 Flash 分块搬运缓冲区大小（BUF = Buffer 缓冲区，需为 4 的倍数） */
#define APP_FLASH_COPY_BUF_SIZE     (256U)

/*
*********************************************************************************************************
*                                            LOCAL DATA_TYPES
*********************************************************************************************************
*/
/* 固件分帧接收上下文结构体（T = Type 类型） */
typedef struct app_upgrade_receive_context_t {
    uint32_t written_bytes;             /* 已写入外部 Flash 的固件字节数 */
    uint16_t expected_sequence;         /* 期望接收的下一帧序号（从 0 递增） */
    uint16_t total_packets;             /* 固件分帧总包数 */
    bool     is_started;                /* 是否已收到第 0 帧并启动接收流程 */
} APP_UPGRADE_RECEIVE_CONTEXT_T;
/* 单帧解包结果枚举（E = Enum 枚举，CRC = 循环冗余校验） */
typedef enum app_bootloader_unpack_result_e {
    BOOTLOADER_UNPACK_WAIT_MORE = 0,    /* 数据不足一帧，继续等待串口数据 */
    BOOTLOADER_UNPACK_OK,               /* 成功解包并写入一帧 */
    BOOTLOADER_UNPACK_ERROR_SEQUENCE,   /* 帧序号或总包数不连续/不匹配 */
    BOOTLOADER_UNPACK_ERROR_CRC,        /* 单帧 CRC16 校验失败 */
    BOOTLOADER_UNPACK_ERROR_FLASH,      /* 写入外部 Flash 失败或长度越界 */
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

volatile APP_BOOTLOADER_RECEIVE_STATE app_bootloader_state = BOOTLOADER_RECEIVE_INIT;
APP_UPGRADE_INFO_T g_upgrade_info = {0};

/*
*********************************************************************************************************
*                                         LOCAL GLOBAL VARIABLES
*********************************************************************************************************
*/
static APP_UPGRADE_RECEIVE_CONTEXT_T s_upgrade_receive_context = {0};
static volatile APP_BOOTLOADER_STATE_E s_bootloader_state = BOOTLOADER_INIT;
static HAL_EXTFLASH_PART_E s_upgrade_target_part = HAL_EXTFLASH_PART_OTA_DL;
static uint32_t s_upgrade_fw_len = 0UL;
static uint32_t s_upgrade_crc32 = 0UL;

/*
*********************************************************************************************************
*                                        LOCAL FUNCTION PROTOTYPES
*********************************************************************************************************
*/
static bool Parse_Upgrade_Info(const uint8_t *buf, HAL_EXTFLASH_PART_E *part_out);
static APP_BOOTLOADER_UNPACK_RESULT_E App_BootLoaderUnpackAndWriteOneFrame(void);
static void                           App_ReceiveDataLedWork(void);
static APP_BOOTLOADER_STATE_E         App_BootLoaderKeyScan(void);
static bool                           App_BootLoaderCopyExtFlashToInternal(HAL_EXTFLASH_PART_E part, uint32_t fw_len);

/**
 * @brief  解析升级头，区分 App 更新（Mode0）与备份更新（Mode1）
 *         示例：Mode0,StartLength:32768B;CRC32:0xAFD4A3DF
 * @param  buf      NUL 结尾的串口接收数据
 * @param  part_out 输出固件目标分区；仅成功时更新
 * @retval true 解析成功且所有字段合法；false 输入无效
 */
static bool Parse_Upgrade_Info(const uint8_t *buf, HAL_EXTFLASH_PART_E *part_out)
{
    const char          *text;
    const char          *mode_text;
    const char          *len_text;
    const char          *crc_text;
    char                *endptr;
    unsigned long        firmware_len;
    unsigned long        firmware_crc;
    HAL_EXTFLASH_PART_E  target_part;

    if ((buf == NULL) || (part_out == NULL)) {
        return false;
    }

    text = (const char *)buf;
    if (strncmp(text, UPGRADE_KEY_APP_MODE, strlen(UPGRADE_KEY_APP_MODE)) == 0) {
        mode_text   = text + strlen(UPGRADE_KEY_APP_MODE);
        target_part = HAL_EXTFLASH_PART_OTA_DL;
    } else if (strncmp(text, UPGRADE_KEY_BACKUP_MODE, strlen(UPGRADE_KEY_BACKUP_MODE)) == 0) {
        mode_text   = text + strlen(UPGRADE_KEY_BACKUP_MODE);
        target_part = HAL_EXTFLASH_PART_OTA_BAK;
    } else {
        return false;
    }

    len_text = strstr(mode_text, UPGRADE_KEY_START_LENGTH);
    crc_text = strstr(mode_text, UPGRADE_KEY_CRC32);
    if ((len_text == NULL) || (crc_text == NULL) || (len_text >= crc_text)) {
        return false;
    }

    len_text += strlen(UPGRADE_KEY_START_LENGTH);
    firmware_len = strtoul(len_text, &endptr, 10);
    if ((endptr == len_text) || (*endptr != UPGRADE_UNIT_BYTE) ||
        (endptr[1] != ';') || (firmware_len == 0UL)) {
        return false;
    }

    crc_text += strlen(UPGRADE_KEY_CRC32);
    firmware_crc = strtoul(crc_text, &endptr, 16);
    if ((endptr == crc_text) ||
        ((*endptr != '\0') && (*endptr != '\r') && (*endptr != '\n') && (*endptr != ';'))) {
        return false;
    }

    if (((target_part == HAL_EXTFLASH_PART_OTA_DL) &&
         (firmware_len > DEF_HAL_EXTFLASH_OTA_DL_SIZE)) ||
        ((target_part == HAL_EXTFLASH_PART_OTA_BAK) &&
         (firmware_len > DEF_HAL_EXTFLASH_OTA_BAK_SIZE)) ||
        (firmware_crc > 0xFFFFFFFFUL)) {
        return false;
    }

    g_upgrade_info.firmware_len.word = (uint32_t)firmware_len;
    g_upgrade_info.crc_value.word    = (uint32_t)firmware_crc;
    *part_out = target_part;
    return true;
}

/**
 * @brief  从串口环形缓冲区中解析并写入一帧固件数据到外置 Flash
 * @retval APP_BOOTLOADER_UNPACK_RESULT_E 单帧解包与写入结果
 */
static APP_BOOTLOADER_UNPACK_RESULT_E App_BootLoaderUnpackAndWriteOneFrame(void)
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

        if (Hal_ExtFlashWriteVerify(s_upgrade_target_part,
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

static void App_ReceiveDataLedWork(void)
{
    Hal_LedSetMode(HAL_LED_ID_SYS, HAL_LED_MODE_BLINK_APP);
    Hal_LedWork();
}
/**
 * @brief  查询 L4 按键扫描事件并映射为 Bootloader 业务状态机下一步状态
 * @retval APP_BOOTLOADER_STATE_E 下一步状态机状态
 */
static APP_BOOTLOADER_STATE_E App_BootLoaderKeyScan(void)
{
    switch (Hal_ButtonScan()) {
        case HAL_BUTTON_EVENT_IDLE_TIMEOUT:
            return BOOTLOADER_JUMPTOAPP;

        case HAL_BUTTON_EVENT_SHORT_PRESS:
            return BOOTLOADER_FLASHUPGRADE_WORK;

        case HAL_BUTTON_EVENT_MEDIUM_PRESS:
            return BOOTLOADER_BACKUPUPGRADE_WORK;

        case HAL_BUTTON_EVENT_LONG_PRESS:
            return BOOTLOADER_UARTUPGRADE_WORK;

        case HAL_BUTTON_EVENT_NONE:
        default:
            return BOOTLOADER_WAITKEYTOWORKMODE;
    }
}
/**
 * @brief  从外部 Flash 指定分区搬运固件到片内 App Flash
 * @param  part    外部 Flash 逻辑分区 ID
 * @param  fw_len  Firmware Length（待搬运固件总长度，单位：字节）
 * @retval true 搬运成功；false 擦除、读取或编程失败
 */
static bool App_BootLoaderCopyExtFlashToInternal(HAL_EXTFLASH_PART_E part, uint32_t fw_len)
{
    /* buf = Buffer（分块搬运缓冲区），4 字节对齐以便按 32 位字写入片内 Flash */
    uint8_t  buf[APP_FLASH_COPY_BUF_SIZE] __attribute__((aligned(4)));
    uint32_t offset = 0UL;

    if (Hal_FlashEraseApp(0UL, fw_len) != HAL_FLASH_OK) {
        return false;
    }

    while (offset < fw_len) {
        uint32_t remain    = fw_len - offset;
        uint32_t chunk_len = (remain > APP_FLASH_COPY_BUF_SIZE) ? APP_FLASH_COPY_BUF_SIZE : remain;

        if (Hal_ExtFlashRead(part, offset, buf, chunk_len) != HAL_EXTFLASH_OK) {
            LIB_TRACE_ERR("ExtFlash read failed at offset %lu\r\n", (unsigned long)offset);
            return false;
        }

        if (Hal_FlashWriteApp(offset, buf, chunk_len) != HAL_FLASH_OK) {
            return false;
        }

        Hal_LedWork();
        offset += chunk_len;
    }

    return true;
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
    /* App 运行期间持续非阻塞闪烁指示灯，避免阻塞主循环与串口收包 */
    App_ReceiveDataLedWork();

    switch (app_bootloader_state) {
        case BOOTLOADER_RECEIVE_INIT: {
            memset(bootLoaderReceiverBuff, '\0', BOOTLOADER_UART_RECEIVE_BUFF_SIZE);
            HAL_UARTEx_ReceiveToIdle_IT(&huart1, bootLoaderReceiverBuff, BOOTLOADER_UART_RECEIVE_BUFF_SIZE);
            app_bootloader_state = BOOTLOADER_RECEIVE_IDEL;
        }
            break;
        case BOOTLOADER_RECEIVE_IDEL: {
        }
            break;

        case BOOTLOADER_RECEIVE_UPGRADE_INFO: {
            HAL_EXTFLASH_PART_E parsed_part;

            if (Parse_Upgrade_Info(bootLoaderReceiverBuff, &parsed_part)) {
                s_upgrade_target_part = parsed_part;
                app_bootloader_state = BOOTLOADER_SAVE_UPGRADE_INFO;
            } else {
                memset(bootLoaderReceiverBuff, '\0', BOOTLOADER_UART_RECEIVE_BUFF_SIZE);
                app_bootloader_state = BOOTLOADER_RECEIVE_IDEL;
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
                app_bootloader_state = BOOTLOADER_RECEIVE_IDEL;
            } else {
                app_bootloader_state = BOOTLOADER_ERASE_W25Q32_FLASH;
            }
        }
            break;
        case BOOTLOADER_ERASE_W25Q32_FLASH: {
            if (Hal_ExtFlashErase(s_upgrade_target_part, 0U,
                                  g_upgrade_info.firmware_len.word) == HAL_EXTFLASH_OK) {
                Hal_BootloaderRingReset();
                memset(&s_upgrade_receive_context, 0, sizeof(s_upgrade_receive_context));
                LIB_TRACE_INFO("OTA flash erased, ready for packets\r\n");
                app_bootloader_state = BOOTLOADER_WRITE_W25Q32_FLASH;
            } else {
                LIB_TRACE_ERR("OTA download partition erase failed\r\n");
                app_bootloader_state = BOOTLOADER_RECEIVE_IDEL;
            }
        }
            break;
        case BOOTLOADER_WRITE_W25Q32_FLASH: {
            APP_BOOTLOADER_UNPACK_RESULT_E unpack_result = App_BootLoaderUnpackAndWriteOneFrame();

            if (unpack_result == BOOTLOADER_UNPACK_OK) {
                if (s_upgrade_receive_context.is_started &&
                    s_upgrade_receive_context.expected_sequence == s_upgrade_receive_context.total_packets &&
                    s_upgrade_receive_context.written_bytes == g_upgrade_info.firmware_len.word) {
                    uint32_t calculated_crc32 = 0UL;

                    if (Hal_ExtFlashCalcCrc32(s_upgrade_target_part,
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
                            app_bootloader_state = BOOTLOADER_RECEIVE_IDEL;
                        }
                    } else {
                        LIB_TRACE_ERR("Whole firmware CRC32 mismatch!\r\n");
                        memset(&s_upgrade_receive_context, 0, sizeof(s_upgrade_receive_context));
                        Hal_BootloaderRingReset();
                        app_bootloader_state = BOOTLOADER_RECEIVE_IDEL;
                    }
                }
            } else if (unpack_result != BOOTLOADER_UNPACK_WAIT_MORE) {
                LIB_TRACE_ERR("OTA unpack error: %d (expect seq=%u)\r\n",
                              (int)unpack_result, s_upgrade_receive_context.expected_sequence);
                memset(&s_upgrade_receive_context, 0, sizeof(s_upgrade_receive_context));
                Hal_BootloaderRingReset();
                app_bootloader_state = BOOTLOADER_RECEIVE_IDEL;
            }
        }
            break;
        default:
            break;
    }
}

/* App 分区边界使用左闭右开区间，便于进行向量地址范围检查。 */
#define APP_START_ADDR                 DEF_HAL_FLASH_APP_START_ADDR
#define APP_END_ADDR_EXCLUSIVE         (DEF_HAL_FLASH_APP_END_ADDR + 1UL)
#define APP_SRAM_START_ADDR            (0x20000000UL)
#define APP_SRAM_END_ADDR_EXCLUSIVE    (0x20030000UL)
#define APP_VECTOR_TABLE_ALIGNMENT    (0x200UL)

/**
 * @brief  校验 App 向量表并跳转到 App Reset Handler
 * @retval false App 向量表无效，未执行跳转
 * @retval true  App Reset Handler 意外返回
 */
bool App_BootLoader_JumpToApp(void)
{
    uint32_t app_stack;
    uint32_t app_reset_addr;
    uint32_t app_reset_code_addr;
    uint32_t irq_index;
    void (*app_reset_handler)(void);

    if ((APP_START_ADDR & (APP_VECTOR_TABLE_ALIGNMENT - 1UL)) != 0UL) {
        LIB_TRACE_ERR("App vector table address is not aligned\r\n");
        return false;
    }

    app_stack      = *(__IO uint32_t *)APP_START_ADDR;
    app_reset_addr = *(__IO uint32_t *)(APP_START_ADDR + sizeof(uint32_t));

    /* 初始 MSP 必须 8 字节对齐；SRAM 顶地址可作为初始 MSP。 */
    if (((app_stack & 0x07UL) != 0UL) ||
        (app_stack <= APP_SRAM_START_ADDR) ||
        (app_stack > APP_SRAM_END_ADDR_EXCLUSIVE)) {
        LIB_TRACE_ERR("Invalid App initial stack pointer: 0x%08lX\r\n",
                      (unsigned long)app_stack);
        return false;
    }

    /* Reset Handler 必须是 Thumb 地址，且位于 App Flash 分区内。 */
    app_reset_code_addr = app_reset_addr & ~1UL;
    if (((app_reset_addr & 1UL) == 0UL) ||
        (app_reset_code_addr < APP_START_ADDR) ||
        (app_reset_code_addr >= APP_END_ADDR_EXCLUSIVE)) {
        LIB_TRACE_ERR("Invalid App Reset Handler: 0x%08lX\r\n",
                      (unsigned long)app_reset_addr);
        return false;
    }

    app_reset_handler = (void (*)(void))app_reset_addr;

    /* 关闭 SysTick 和所有 NVIC 中断，清除挂起状态，避免中断带入 App。 */
    __disable_irq();
    SysTick->CTRL = 0UL;
    SysTick->LOAD = 0UL;
    SysTick->VAL  = 0UL;

    for (irq_index = 0UL; irq_index < (sizeof(NVIC->ICER) / sizeof(NVIC->ICER[0])); irq_index++) {
        NVIC->ICER[irq_index] = 0xFFFFFFFFUL;
        NVIC->ICPR[irq_index] = 0xFFFFFFFFUL;
    }

    SCB->VTOR = APP_START_ADDR;
    __DSB();
    __ISB();

    /* 设置 App 初始栈并调用 Reset Handler；正常情况下该函数不会返回。 */
    __set_MSP(app_stack);
    app_reset_handler();

    /* 仅在 Reset Handler 异常返回时到达；调用方将触发系统复位。 */
    return true;
}

/**
 * @brief  Bootloader 端主调度状态机函数（在 Bootloader 模式下周期调用）
 */
void App_BootLoader_Work(void)
{
    /* Bootloader 运行期间使用单闪灯效，与正常 App（500ms 均闪）及备份 App（双闪）区分 */
    Hal_LedSetMode(HAL_LED_ID_SYS, HAL_LED_MODE_BLINK_BOOTLOADER);
    Hal_LedWork();

    switch (s_bootloader_state) {
        case BOOTLOADER_INIT: {
            s_bootloader_state = BOOTLOADER_IDLE;
        }
            break;

        case BOOTLOADER_IDLE: {
            s_upgrade_fw_len   = 0UL;
            s_upgrade_crc32    = 0UL;
            Hal_ButtonInit();
            s_bootloader_state = BOOTLOADER_WAITKEYTOWORKMODE;
        }
            break;

        case BOOTLOADER_WAITKEYTOWORKMODE: {
            s_bootloader_state = App_BootLoaderKeyScan();
        }
            break;
        case BOOTLOADER_FLASHUPGRADE_WORK: {
            /* ext_crc32 = External Flash CRC32（外部 Flash 固件校验值） */
            uint32_t ext_crc32 = 0UL;

            /* 1. 先从 AT24C64 读出固件长度与期望 CRC32，并校验长度合法性 */
            if (Hal_At24c64ReadItem(HAL_AT24C64_ITEM_UPG_FW_LEN, &s_upgrade_fw_len, sizeof(s_upgrade_fw_len)) != HAL_AT24C64_OK ||
                Hal_At24c64ReadItem(HAL_AT24C64_ITEM_UPG_CRC_VALUE, &s_upgrade_crc32, sizeof(s_upgrade_crc32)) != HAL_AT24C64_OK ||
                s_upgrade_fw_len == 0UL ||
                s_upgrade_fw_len > DEF_HAL_FLASH_APP_MAX_SIZE) {
                LIB_TRACE_ERR("Read upgrade info invalid: len=%lu\r\n", (unsigned long)s_upgrade_fw_len);
                s_bootloader_state = BOOTLOADER_IDLE;
                break;
            }
            /* 2. 擦写片内 App Flash 前先校验外部 Flash 固件完整性，防止损坏旧 App */
            if (Hal_ExtFlashCalcCrc32(HAL_EXTFLASH_PART_OTA_DL, 0UL, s_upgrade_fw_len, &ext_crc32) != HAL_EXTFLASH_OK ||
                ext_crc32 != s_upgrade_crc32) {
                LIB_TRACE_ERR("ExtFlash CRC32 mismatch: calc=0x%08lX exp=0x%08lX\r\n",
                              (unsigned long)ext_crc32, (unsigned long)s_upgrade_crc32);
                s_bootloader_state = BOOTLOADER_IDLE;
                break;
            }

            /* 3. 外部 Flash 校验通过后，擦除并搬运固件到片内 App Flash */
            if (App_BootLoaderCopyExtFlashToInternal(HAL_EXTFLASH_PART_OTA_DL, s_upgrade_fw_len) == true) {
                s_bootloader_state = BOOTLOADER_CRCUPGRADE_FLASH;
            } else {
                s_bootloader_state = BOOTLOADER_IDLE;
            }
        }
            break;
        case BOOTLOADER_BACKUPUPGRADE_WORK: {
            /* TODO: 接入从 HAL_EXTFLASH_PART_OTA_BAK 备份区恢复固件逻辑 */
            s_bootloader_state = BOOTLOADER_CRCUPGRADE_FLASH;
        }
            break;

        case BOOTLOADER_UARTUPGRADE_WORK: {
            if (Parse_Upgrade_Info(bootLoaderReceiverBuff)) {
                app_bootloader_state = BOOTLOADER_CRCUPGRADE_FLASH;
            } else {
                memset(bootLoaderReceiverBuff, '\0', BOOTLOADER_UART_RECEIVE_BUFF_SIZE);
                s_bootloader_state = BOOTLOADER_IDLE;
            }
        }
            break;
        case BOOTLOADER_CRCUPGRADE_FLASH: {
            uint32_t calculated_crc32 = 0UL;

            if (Hal_FlashCalcAppCrc32(0UL, s_upgrade_fw_len, &calculated_crc32) == HAL_FLASH_OK &&
                calculated_crc32 == s_upgrade_crc32) {
                LIB_TRACE_INFO("Internal App Flash CRC32 OK: 0x%08lX\r\n", (unsigned long)calculated_crc32);
                s_bootloader_state = BOOTLOADER_JUMPTOAPP;
            } else {
                LIB_TRACE_ERR("Internal App Flash CRC32 mismatch: calc=0x%08lX exp=0x%08lX\r\n",
                              (unsigned long)calculated_crc32, (unsigned long)s_upgrade_crc32);
                s_bootloader_state = BOOTLOADER_IDLE;
            }
        }
            break;
        case BOOTLOADER_JUMPTOAPP: {
            if (App_BootLoader_JumpToApp()) {
                LIB_TRACE_ERR("App Reset Handler returned unexpectedly\r\n");
                NVIC_SystemReset();
            }
            LIB_TRACE_ERR("App vector table invalid; stay in Bootloader\r\n");
            s_bootloader_state = BOOTLOADER_IDLE;
        }
            break;

        default: {
            s_bootloader_state = BOOTLOADER_IDLE;
        }
            break;
    }
}

/*
*********************************************************************************************************
*                                               MODULE END
*********************************************************************************************************
*/
