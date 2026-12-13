/*
*********************************************************************************************************
*                                                  HAL
*                                       Bootloader UART & RingBuffer Module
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
*                                       Bootloader UART & RingBuffer Module
* Filename      : hal_bootloader.h
* Version       : V1.00.00
* Programmer(s) : PUREEAU
*********************************************************************************************************
* Note(s)       : L4 硬件抽象层（HAL = Hardware Abstraction Layer）
*                 负责 Bootloader 串口（UART = Universal Asynchronous Receiver/Transmitter）接收、
*                 轻量环形缓冲区（Ring Buffer）管理以及单包 CRC16 校验接口
*
*********************************************************************************************************
*/

/*
*********************************************************************************************************
*                                                 MODULE
*********************************************************************************************************
*/
#ifndef __HAL_BOOTLOADER_H__
#define __HAL_BOOTLOADER_H__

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
/* EXT = External 外部声明宏：在模块 .c 中定义为空，在其他文件中展开为 extern */
#ifdef DEF_HAL_BOOTLOADER_MODULE
#define DEF_HAL_BOOTLOADER_EXT
#else
#define DEF_HAL_BOOTLOADER_EXT extern
#endif

/*
*********************************************************************************************************
*                                                 DEFINES
*********************************************************************************************************
*/
/* 串口单次空闲中断接收缓冲区长度（BUFF = Buffer 缓冲区，单位：字节） */
#define BOOTLOADER_UART_RECEIVE_BUFF_SIZE       (512U)

/* Bootloader 环形缓冲区容量（单位：字节；必须为 2 的幂次，用于按位与快速取模） */
#define DEF_HAL_BOOTLOADER_RING_SIZE            (4096U)

/* 上位机分帧协议常量（OTA = Over-The-Air 空中升级，CRC = 循环冗余校验） */
#define DEF_HAL_BOOTLOADER_FRAME_HEAD_0         (0xAAU) /* 帧头第 1 字节 */
#define DEF_HAL_BOOTLOADER_FRAME_HEAD_1         (0x55U) /* 帧头第 2 字节 */
#define DEF_HAL_BOOTLOADER_FRAME_TAIL_0         (0x0DU) /* 帧尾第 1 字节（CR 回车） */
#define DEF_HAL_BOOTLOADER_FRAME_TAIL_1         (0x0AU) /* 帧尾第 2 字节（LF 换行） */
#define DEF_HAL_BOOTLOADER_FRAME_OVERHEAD_BYTES (12U)   /* 单包固定开销：Head(2)+Seq(2 序号)+Total(2 总包数)+Len(2 长度)+CRC(2)+Tail(2) */
#define DEF_HAL_BOOTLOADER_FRAME_MAX_PAYLOAD    (256U)  /* 单包最大有效载荷长度（字节） */
#define DEF_HAL_BOOTLOADER_FRAME_MAX_BYTES      (DEF_HAL_BOOTLOADER_FRAME_OVERHEAD_BYTES + DEF_HAL_BOOTLOADER_FRAME_MAX_PAYLOAD) /* 单帧最大总长度 */

/*
*********************************************************************************************************
*                                           FUNCTION PROTOTYPES
*********************************************************************************************************
*/
/* 轻量环形缓冲区接口（ISR = 中断服务程序写 / 主循环读，单生产者单消费者） */
DEF_HAL_BOOTLOADER_EXT void     Hal_BootloaderRingReset(void);
DEF_HAL_BOOTLOADER_EXT uint16_t Hal_BootloaderRingPush(const uint8_t *src_buf, uint16_t data_bytes);
DEF_HAL_BOOTLOADER_EXT uint16_t Hal_BootloaderRingAvailable(void);
DEF_HAL_BOOTLOADER_EXT uint16_t Hal_BootloaderRingFreeSpace(void);
DEF_HAL_BOOTLOADER_EXT uint8_t  Hal_BootloaderRingPeekAt(uint16_t offset_bytes);
DEF_HAL_BOOTLOADER_EXT uint16_t Hal_BootloaderRingPeekBlock(uint16_t offset_bytes, uint8_t *out_buf, uint16_t peek_bytes);
DEF_HAL_BOOTLOADER_EXT void     Hal_BootloaderRingDrop(uint16_t drop_bytes);
DEF_HAL_BOOTLOADER_EXT uint16_t Hal_BootloaderRingRead(uint8_t *out_buf, uint16_t read_bytes);
DEF_HAL_BOOTLOADER_EXT uint32_t Hal_BootloaderRingGetOverflowCount(void);
/* 协议辅助工具（CRC = 循环冗余校验） */
DEF_HAL_BOOTLOADER_EXT uint16_t Hal_BootloaderCalcCrc16Modbus(const uint8_t *data_buf, uint16_t data_bytes);

/*
*********************************************************************************************************
*                                               MODULE END
*********************************************************************************************************
*/
#endif /* __HAL_BOOTLOADER_H__ */
