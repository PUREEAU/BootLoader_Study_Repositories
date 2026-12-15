/*
*********************************************************************************************************
*                                                  HAL
*                                     Bootloader UART & RingBuffer Module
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
*                                     Bootloader UART & RingBuffer Module
* Filename      : hal_bootloader.c
* Version       : V1.00.00
* Programmer(s) : PUREEAU
*********************************************************************************************************
* Note(s)       : L4 硬件抽象层 - Bootloader 串口中断接收、轻量环形缓冲区（ISR 写 / 主循环读）及 CRC16
*
*********************************************************************************************************
*/
/*
*********************************************************************************************************
*                                              INCLUDE FILES
*********************************************************************************************************
*/
#define DEF_HAL_BOOTLOADER_MODULE
#include "hal_bootloader.h"
#include "app_bootloader.h"
#include "usart.h"
#include <stdio.h>
#include <string.h>
/*
*********************************************************************************************************
*                                              LOCAL DEFINES
*********************************************************************************************************
*/
/* 编译期检查：缓冲区容量必须为 2 的幂次且 >= 2（预留 1 字节区分空/满） */
#if ((DEF_HAL_BOOTLOADER_RING_SIZE & (DEF_HAL_BOOTLOADER_RING_SIZE - 1U)) != 0U) || \
    (DEF_HAL_BOOTLOADER_RING_SIZE < 2U)
#error "DEF_HAL_BOOTLOADER_RING_SIZE must be a power of 2 and >= 2"
#endif

/* 索引回绕位掩码（用 index & MASK 代替 index % SIZE 实现快速取模） */
#define DEF_HAL_BOOTLOADER_RING_MASK        (DEF_HAL_BOOTLOADER_RING_SIZE - 1U)
/*
*********************************************************************************************************
*                                            LOCAL DATA TYPES
*********************************************************************************************************
*/
/* Bootloader 环形缓冲区结构体（hal = 硬件抽象层，_t = 类型后缀） */
typedef struct hal_bootloader_ring_t {
    uint8_t           Buffer[DEF_HAL_BOOTLOADER_RING_SIZE]; /* 环形数据存储数组 */
    volatile uint16_t WriteIndex;                           /* 写索引：指向下一个可写位置（仅中断服务程序更新） */
    volatile uint16_t ReadIndex;                            /* 读索引：指向下一个可读位置（仅主循环更新） */
    volatile uint32_t OverflowCount;                        /* 溢出计数：缓冲区满时被丢弃的总字节数 */
} HAL_BOOTLOADER_RING_T;
/*
*********************************************************************************************************
*                                         LOCAL GLOBAL VARIABLES
*********************************************************************************************************
*/
/* Bootloader 串口接收环形缓冲区实例（s_ = static 文件内静态私有变量） */
static HAL_BOOTLOADER_RING_T s_bootloader_ring = {0};

/*
*********************************************************************************************************
*                                            GLOBAL FUNCTIONS
*********************************************************************************************************
*/
/* 复位环形缓冲区 */
void Hal_BootloaderRingReset(void)
{
    uint32_t saved_primask = __get_PRIMASK(); /* 备份进入临界区前的中断开关状态 */
    __disable_irq();
    s_bootloader_ring.WriteIndex    = 0U;
    s_bootloader_ring.ReadIndex     = 0U;
    s_bootloader_ring.OverflowCount = 0UL;
    __set_PRIMASK(saved_primask);
}

/* 查询环形缓冲区当前可读字节数 */
uint16_t Hal_BootloaderRingAvailable(void)
{
    /* 先拍下读写索引快照，避免计算过程中被中断改写 WriteIndex */
    uint16_t write_index = s_bootloader_ring.WriteIndex;
    uint16_t read_index  = s_bootloader_ring.ReadIndex;

    return (write_index >= read_index)
         ? (uint16_t)(write_index - read_index)
         : (uint16_t)(DEF_HAL_BOOTLOADER_RING_SIZE - read_index + write_index);
}
/* 查询环形缓冲区当前剩余可写字节数 */
uint16_t Hal_BootloaderRingFreeSpace(void)
{
    /* 预留 1 字节用于区分“满”与“空”，因此最大可用容量为 SIZE - 1 */
    return (uint16_t)((DEF_HAL_BOOTLOADER_RING_SIZE - 1U) - Hal_BootloaderRingAvailable());
}
/* 向环形缓冲区写入数据：src_buf 为源数据缓冲区，返回实际写入字节数 */
uint16_t Hal_BootloaderRingPush(const uint8_t *src_buf, uint16_t data_bytes)
{
    uint16_t write_index;
    uint16_t read_index;
    uint16_t used_bytes;
    uint16_t free_bytes;
    uint16_t write_bytes;
    uint16_t first_segment_bytes;

    if (src_buf == NULL || data_bytes == 0U) {
        return 0U;
    }

    write_index = s_bootloader_ring.WriteIndex;
    read_index  = s_bootloader_ring.ReadIndex;
    used_bytes  = (write_index >= read_index)
                ? (uint16_t)(write_index - read_index)
                : (uint16_t)(DEF_HAL_BOOTLOADER_RING_SIZE - read_index + write_index);
    free_bytes  = (uint16_t)((DEF_HAL_BOOTLOADER_RING_SIZE - 1U) - used_bytes);
    write_bytes = (data_bytes <= free_bytes) ? data_bytes : free_bytes;

    if (write_bytes < data_bytes) {
        s_bootloader_ring.OverflowCount += (uint32_t)(data_bytes - write_bytes);
    }
    if (write_bytes == 0U) {
        return 0U;
    }


    /* 第一段：从当前写索引到数组物理末尾可连续存放的字节数 */
    first_segment_bytes = (uint16_t)(DEF_HAL_BOOTLOADER_RING_SIZE - write_index);
    if (first_segment_bytes > write_bytes) {
        first_segment_bytes = write_bytes;
    }
    memcpy(&s_bootloader_ring.Buffer[write_index], src_buf, first_segment_bytes);

    /* 第二段：若到达数组物理末尾仍有剩余字节，则回绕到 Buffer[0] 继续拷贝 */
    if (write_bytes > first_segment_bytes) {
        memcpy(&s_bootloader_ring.Buffer[0],
               src_buf + first_segment_bytes,
               (size_t)(write_bytes - first_segment_bytes));
    }

    /* DMB 数据内存屏障：确保数据先写入 Buffer，再更新 WriteIndex 通知主循环 */
    __DMB();
    s_bootloader_ring.WriteIndex = (uint16_t)((write_index + write_bytes) & DEF_HAL_BOOTLOADER_RING_MASK);
    return write_bytes;
}
/* 预读环形缓冲区指定偏移处的单字节，不更新读索引 */
uint8_t Hal_BootloaderRingPeekAt(uint16_t offset_bytes)
{
    uint16_t available_bytes = Hal_BootloaderRingAvailable();

    if (offset_bytes >= available_bytes) {
        return 0U;
    }
    return s_bootloader_ring.Buffer[(s_bootloader_ring.ReadIndex + offset_bytes) & DEF_HAL_BOOTLOADER_RING_MASK];
}
/* 预读环形缓冲区指定偏移处的连续字节块，不更新读索引：out_buf 为输出数据缓冲区 */
uint16_t Hal_BootloaderRingPeekBlock(uint16_t offset_bytes, uint8_t *out_buf, uint16_t peek_bytes)
{
    uint16_t available_bytes;
    uint16_t max_copy_bytes;
    uint16_t copy_bytes;
    uint16_t start_index;
    uint16_t first_segment_bytes;

    if (out_buf == NULL || peek_bytes == 0U) {
        return 0U;
    }

    available_bytes = Hal_BootloaderRingAvailable();
    if (offset_bytes >= available_bytes) {
        return 0U;
    }

    max_copy_bytes = (uint16_t)(available_bytes - offset_bytes);
    copy_bytes     = (peek_bytes <= max_copy_bytes) ? peek_bytes : max_copy_bytes;

    start_index         = (uint16_t)((s_bootloader_ring.ReadIndex + offset_bytes) & DEF_HAL_BOOTLOADER_RING_MASK);
    first_segment_bytes = (uint16_t)(DEF_HAL_BOOTLOADER_RING_SIZE - start_index);
    if (first_segment_bytes > copy_bytes) {
        first_segment_bytes = copy_bytes;
    }
    memcpy(out_buf, &s_bootloader_ring.Buffer[start_index], first_segment_bytes);


    if (copy_bytes > first_segment_bytes) {
        memcpy(out_buf + first_segment_bytes,
               &s_bootloader_ring.Buffer[0],
               (size_t)(copy_bytes - first_segment_bytes));
    }

    return copy_bytes;
}
/* 从环形缓冲区头部丢弃指定字节数 */
void Hal_BootloaderRingDrop(uint16_t drop_bytes)
{
    uint16_t available_bytes   = Hal_BootloaderRingAvailable();
    uint16_t actual_drop_bytes = (drop_bytes <= available_bytes) ? drop_bytes : available_bytes;

    if (actual_drop_bytes > 0U) {
        __DMB();
        s_bootloader_ring.ReadIndex = (uint16_t)((s_bootloader_ring.ReadIndex + actual_drop_bytes) & DEF_HAL_BOOTLOADER_RING_MASK);
    }
}

/* 从环形缓冲区读取数据并更新读索引：out_buf 为输出数据缓冲区 */
uint16_t Hal_BootloaderRingRead(uint8_t *out_buf, uint16_t read_bytes)
{
    uint16_t actual_read_bytes = Hal_BootloaderRingPeekBlock(0U, out_buf, read_bytes);
    Hal_BootloaderRingDrop(actual_read_bytes);
    return actual_read_bytes;
}
/* 获取环形缓冲区累计溢出丢弃的总字节数 */
uint32_t Hal_BootloaderRingGetOverflowCount(void)
{
    return s_bootloader_ring.OverflowCount;
}

/* 计算 CRC16-Modbus 循环冗余校验值：data_buf 为待校验数据缓冲区 */
uint16_t Hal_BootloaderCalcCrc16Modbus(const uint8_t *data_buf, uint16_t data_bytes)
{
    uint16_t crc_value = 0xFFFFU;
    uint16_t byte_index;
    uint8_t  bit_index;

    if (data_buf == NULL || data_bytes == 0U) {
        return crc_value;
    }

    for (byte_index = 0U; byte_index < data_bytes; byte_index++) {
        crc_value ^= data_buf[byte_index];
        for (bit_index = 0U; bit_index < 8U; bit_index++) {
            if (crc_value & 0x0001U) {
                crc_value = (crc_value >> 1) ^ 0xA001U;
            } else {
                crc_value >>= 1;
            }
        }
    }
    return crc_value;
}
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size)
{
    if (huart != NULL && huart->Instance == USART1 && Size <= BOOTLOADER_UART_RECEIVE_BUFF_SIZE) {
        if (app_bootloader_state == BOOTLOADER_RECEIVE_IDEL) {
            bootLoaderReceiverBuff[Size] = '\0';
            app_bootloader_state = BOOTLOADER_RECEIVE_UPGRADE_INFO;
        } else if (app_bootloader_state == BOOTLOADER_WRITE_W25Q32_FLASH) {
            Hal_BootloaderRingPush(bootLoaderReceiverBuff, Size);
        }
        HAL_UARTEx_ReceiveToIdle_IT(&huart1, bootLoaderReceiverBuff, BOOTLOADER_UART_RECEIVE_BUFF_SIZE);
    }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart != NULL && huart->Instance == USART1) {
        __HAL_UART_CLEAR_OREFLAG(huart);
        __HAL_UART_CLEAR_NEFLAG(huart);
        __HAL_UART_CLEAR_FEFLAG(huart);
        (void)HAL_UARTEx_ReceiveToIdle_IT(&huart1, bootLoaderReceiverBuff, BOOTLOADER_UART_RECEIVE_BUFF_SIZE);
    }
}
int fputc(int ch, FILE *f)
{
    (void)f;
    (void)HAL_UART_Transmit(&huart1, (uint8_t *)&ch, 1U, 50U);
    return ch;
}

/*
*********************************************************************************************************
*                                               MODULE END
*********************************************************************************************************
*/
