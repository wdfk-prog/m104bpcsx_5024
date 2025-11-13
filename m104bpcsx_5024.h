/**
 * @file m104bpcsx_5024.h
 * @brief 
 * @author huangly ()
 * @version 1.0
 * @date 2024-10-11
 * 
 * @copyright Copyright (c) 2024  
 * 
 * @note :
 * @par 修改日志:
 * Date       Version Author      Description
 * 2024-10-11 1.0     huangly     first version
 */
/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __M104BPCSX_5024_H_
#define __M104BPCSX_5024_H_


#ifdef __cplusplus
extern "C" {
#endif
/* Includes ------------------------------------------------------------------*/
#include "cmsis_os2.h"
#include "string.h"
/* Exported constants --------------------------------------------------------*/
#define M104BPCSX_5024_FRAME_USER_DATA_MAX_LEN  2
#define M104BPCSX_5024_CHUNK_SIZE               0x4

#define M104BPCSX_5024_FRAME_HEADER 0x02
#define M104BPCSX_5024_FRAME_FOOTER 0x03
#define M104BPCSX_5024_FRAME_SPLIT_SYMBOL 0x10

#define M104BPCSX_5024_FRAME_COMMON_LEN 0x07
#define M104BPCSX_5024_FRAME_HEADER_LEN 0x01
#define M104BPCSX_5024_FRAME_ADDR_LEN 0x02
#define M104BPCSX_5024_FRAME_COUNT_LEN 0x01
#define M104BPCSX_5024_FRAME_CMD_LEN 0x01
#define M104BPCSX_5024_FRAME_CRC_LEN 0x01
#define M104BPCSX_5024_FRAME_FOOTER_LEN 0x01
#define M104BPCSX_5024_FRAME_RESULT_LEN 0x01

#define M104BPCSX_5024_FRAME_HEADER_START 0x00
#define M104BPCSX_5024_FRAME_ADDR_START 0x01
#define M104BPCSX_5024_FRAME_COUNT_START 0x03
#define M104BPCSX_5024_FRAME_CMDT_START 0x04

#define M104BPCSX_5024_ANTENNA_STATUS 0x05

#define M104BPCSX_5024_FRAME_ISO15693_MODE_SELECT_LEN   0x01
#define M104BPCSX_5024_ISO15693_FIND_CARD_DATA_LEN      0x09
#define M104BPCSX_5024_FRAME_ISO15693_CARD_UID_LEN      0x08
#define M104BPCSX_5024_FRAME_ISO15693_CHUNK_ADDR_LEN    0x01
#define M104BPCSX_5024_FRAME_ISO15693_CHUNK_NUMBER_LEN  0x01
#define M104BPCSX_5024_FRAME_ISO15693_WRITE_DATA_LEN    0x04
#define M104BPCSX_5024_FRAME_ISO15693_MODE_SELECT_UID   0x02    // 采用UID方式

#define M104BPCSX_5024_ISO15693_FIND_CARD               0x70
#define M104BPCSX_5024_ISO15693_READ_CARD_SYSTEM        0x7B
#define M104BPCSX_5024_ISO15693_READ_CARD_CHUMK         0x74
#define M104BPCSX_5024_ISO15693_WRITE_CARD_CHUMK        0x75
/* Exported macro ------------------------------------------------------------*/

/* Exported types ------------------------------------------------------------*/
typedef struct m104bpcsx_5024_frame
{
    uint8_t frame_header;
    uint8_t frame_addr[M104BPCSX_5024_FRAME_ADDR_LEN];
    uint8_t frame_count;
    uint8_t frame_cmd;
} M104bpcsx_5024_Frame;

typedef struct m104bpcsx_5024 *m104bpcsx_5024_t;
typedef osStatus_t  (*m104bpcsx_5024_write_t)(m104bpcsx_5024_t m104bpcsx_5024, uint8_t* data, uint16_t size);
typedef int16_t     (*m104bpcsx_5024_read_t)(m104bpcsx_5024_t m104bpcsx_5024, uint8_t* data, uint16_t size, uint16_t timeout);

typedef struct m104bpcsx_5024
{
    /* Private */
    uint16_t    addr;
    void        *priv;
    /* Public */
    m104bpcsx_5024_write_t  write;
    m104bpcsx_5024_read_t   read;
} M104bpcsx_5024;
/*---------------------------------iso15693-----------------------------------*/
typedef struct m104bpcsx_5024_iso15693_find_card_send_frame
{
    uint8_t frame_header;
    uint8_t frame_addr[M104BPCSX_5024_FRAME_ADDR_LEN];
    uint8_t frame_count;
    uint8_t frame_cmd;
    uint8_t crc;
    uint8_t frame_footer;
} M104bpcsx_5024ISO15693FindCardSendFrame;
typedef struct m104bpcsx_5024_iso15693_find_card_receive_frame
{
    uint8_t frame_header;
    uint8_t frame_addr[M104BPCSX_5024_FRAME_ADDR_LEN];
    uint8_t frame_count;
    uint8_t frame_cmd;
    uint8_t frame_result;
    uint8_t frame_user_data[M104BPCSX_5024_ISO15693_FIND_CARD_DATA_LEN];
    uint8_t crc;
    uint8_t frame_footer;
} M104bpcsx_5024ISO15693FindCardReceiveFrame;
typedef struct m104bpcsx_5024_iso15693_read_chunk_receive_frame
{
    uint8_t frame_header;
    uint8_t frame_addr[M104BPCSX_5024_FRAME_ADDR_LEN];
    uint8_t frame_count;
    uint8_t frame_cmd;
    uint8_t frame_result;
    uint8_t frame_user_data[M104BPCSX_5024_FRAME_USER_DATA_MAX_LEN * M104BPCSX_5024_CHUNK_SIZE];
    uint8_t crc;
    uint8_t frame_footer;
} M104bpcsx_5024ISO15693ReadChunkReceiveFrame;
typedef struct m104bpcsx_5024_iso15693_read_card_send_frame
{
    uint8_t frame_header;
    uint8_t frame_addr[M104BPCSX_5024_FRAME_ADDR_LEN];
    uint8_t frame_count;
    uint8_t frame_cmd;
    uint8_t frame_mode_select;
    uint8_t frame_uid[8];
    uint8_t frame_chunk_addr;
    uint8_t frame_chunk_number;
    uint8_t crc;
    uint8_t frame_footer;
} M104bpcsx_5024ISO15693ReadCardSendFrame;
typedef struct m104bpcsx_5024_antenna_status_receive_frame
{
    uint8_t frame_header;
    uint8_t frame_addr[M104BPCSX_5024_FRAME_ADDR_LEN];
    uint8_t frame_count;
    uint8_t frame_cmd;
    uint8_t frame_result;
    uint8_t crc;
    uint8_t frame_footer;
} M104bpcsx_5024AntennaStatusReceiveFrame;
typedef struct m104bpcsx_5024_antenna_status_send_frame
{
    uint8_t frame_header;
    uint8_t frame_addr[M104BPCSX_5024_FRAME_ADDR_LEN];
    uint8_t frame_count;
    uint8_t frame_cmd;
    uint8_t frame_uaer_data;
    uint8_t crc;
    uint8_t frame_footer;
} M104bpcsx_5024AntennaStatusSendFrame;
/* Exported variables --------------------------------------------------------*/

/* Exported functions prototypes ---------------------------------------------*/
osStatus_t m104bpcsx_5024_init(M104bpcsx_5024* rfid_handle, uint16_t addr, m104bpcsx_5024_write_t write, m104bpcsx_5024_read_t read);
/*---------------------------------iso15693-----------------------------------*/
osStatus_t m104bpcsx_5024_iso15693_find_card(M104bpcsx_5024* rfid_handle, uint8_t card_id[M104BPCSX_5024_FRAME_ISO15693_CARD_UID_LEN], uint16_t execute_time);
int16_t m104bpcsx_5024_iso15693_read_card(  M104bpcsx_5024* rfid_handle, uint8_t card_id[M104BPCSX_5024_FRAME_ISO15693_CARD_UID_LEN],
                                            uint8_t *data, uint8_t read_chunk_addr, uint8_t read_chunk_number, uint16_t execute_time);
osStatus_t m104bpcsx_5024_antenna_status(M104bpcsx_5024* rfid_handle, uint8_t enable, uint16_t execute_time);
#ifdef __cplusplus
}
#endif

#endif /* __M104BPCSX_5024_H_ */
