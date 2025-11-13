/**
 * @file m104bpcsx_5024.c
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
/* Includes ------------------------------------------------------------------*/
#include "m104bpcsx_5024.h"
/* Private includes ----------------------------------------------------------*/

/* Private typedef -----------------------------------------------------------*/

/* Private define ------------------------------------------------------------*/
#define FRAME_BUFF_SIZE 64
/* Private macro -------------------------------------------------------------*/

/* Private variables ---------------------------------------------------------*/

/* Private function prototypes -----------------------------------------------*/
static uint8_t data_sum(uint8_t *data, uint8_t data_size);
static uint8_t m104bpcsx_5024_send_before_parse(uint8_t* data, uint16_t count);
static uint8_t m104bpcsx_5024_receive_after_parse(uint8_t* data, uint16_t count);
static int16_t m104bpcsx_5024_read_parse(M104bpcsx_5024* rfid_handle_temp, uint8_t *buffer, uint16_t count);
/*---------------------------------iso15693-----------------------------------*/
/**
 * @brief  寻卡返回解析
 * @note   
 * @param  src: 
 * @param  count: 
 * @param  dest: 拷贝UID至dest,一共8个字节
 * @retval 非0:成功 0:失败
 */
static int16_t m104bpcsx_5024_iso15693_find_card_decode(uint8_t* src, int count, uint8_t* dest)
{
    int result;
    uint8_t crc_temp;
    M104bpcsx_5024ISO15693FindCardReceiveFrame* frame_temp;
    frame_temp = (M104bpcsx_5024ISO15693FindCardReceiveFrame*)src;

    result = 0;

    if(count > M104BPCSX_5024_FRAME_COMMON_LEN)
    {
        if(frame_temp->frame_count == 12)
        {
            crc_temp = data_sum(&src[M104BPCSX_5024_FRAME_ADDR_START], count - M104BPCSX_5024_FRAME_HEADER_LEN - M104BPCSX_5024_FRAME_FOOTER_LEN - M104BPCSX_5024_FRAME_CRC_LEN);
            if(frame_temp->crc == crc_temp)
            {
                if(frame_temp->frame_result == 0x00)
                {
                    memcpy(dest, &frame_temp->frame_result, sizeof(frame_temp->frame_result));
                    memcpy(&dest[1], frame_temp->frame_user_data, M104BPCSX_5024_ISO15693_FIND_CARD_DATA_LEN);
                    result = 9;
                }
                else
                {
                    result = 0;
                }
            }
            else
            {
                result = -12;
            }
        }
        else
        {
            result = -11;
        }
    }
    else
    {
        result = -10;
    }

    return result;
}
/**
 * @brief  读取卡数据返回解析
 * @note   
 * @param  src: 
 * @param  count: 
 * @param  dest: 
 * @retval 返回解析结果
 */
static int16_t m104bpcsx_5024_iso15693_read_card_decode(uint8_t* src, int count, uint8_t* dest)
{
    int result;
    uint8_t crc_temp;
    M104bpcsx_5024ISO15693ReadChunkReceiveFrame* frame_temp;
    frame_temp = (M104bpcsx_5024ISO15693ReadChunkReceiveFrame*)src;

    result = 0;

    if(count > M104BPCSX_5024_FRAME_COMMON_LEN)
    {
        if(frame_temp->frame_count >= 6)
        {
            crc_temp = data_sum(&src[M104BPCSX_5024_FRAME_ADDR_START], count - M104BPCSX_5024_FRAME_HEADER_LEN - M104BPCSX_5024_FRAME_FOOTER_LEN - M104BPCSX_5024_FRAME_CRC_LEN);
            if(frame_temp->crc == crc_temp)
            {
                if(frame_temp->frame_result == 0x00)
                {
                    memcpy(dest, &frame_temp->frame_result, sizeof(frame_temp->frame_result));
                    memcpy(&dest[1], frame_temp->frame_user_data, count - 8);
                    result = count - 8;
                }
                else
                {
                    result = 0;
                }
            }
            else
            {
                result = -12;
            }
        }
        else
        {
            result = -11;
        }
    }
    else
    {
        result = -10;
    }

    return result;
}
/**
 * @brief  天线状态返回解析
 * @note   
 * @param  src: 
 * @param  count: 
 * @param  dest: 
 * @retval 
 */
static int m104bpcsx_5024_antenna_status_decode(uint8_t* src, int count, uint8_t* dest)
{
    int result;
    uint8_t crc_temp;
    M104bpcsx_5024AntennaStatusReceiveFrame* frame_temp;
    frame_temp = (M104bpcsx_5024AntennaStatusReceiveFrame*)src;

    result = 0;

    if(count > M104BPCSX_5024_FRAME_COMMON_LEN)
    {
        crc_temp = data_sum(&src[M104BPCSX_5024_FRAME_ADDR_START], count - M104BPCSX_5024_FRAME_HEADER_LEN - M104BPCSX_5024_FRAME_FOOTER_LEN - M104BPCSX_5024_FRAME_CRC_LEN);

        if(frame_temp->crc == crc_temp)
        {
            dest[0] = frame_temp->frame_result;
            dest[1] = frame_temp->frame_result;
            result = 1;
        }
        else
        {
            result = -12;
        }
    }
    else
    {
        result = -10;
    }

    return result;
}
/**
 * @brief  ISO15693寻卡
 * @note   发送寻卡命令,阻塞等待数据回复
 * @param  rfid_handle:  RFID句柄
 * @param  card_id:      卡ID
 * @param  execute_time: 执行时间(超时时间)单位ms
 * @retval osOK: 成功 osErrorParameter: 参数错误
 */
osStatus_t m104bpcsx_5024_iso15693_find_card(M104bpcsx_5024* rfid_handle, uint8_t card_id[M104BPCSX_5024_FRAME_ISO15693_CARD_UID_LEN], uint16_t execute_time)
{
    if(rfid_handle == NULL || card_id == NULL || rfid_handle->write == NULL || rfid_handle->read == NULL)
    {
        return osErrorParameter;
    }

    uint16_t send_size_temp;
    uint8_t frame_buff[FRAME_BUFF_SIZE] = {0};
    M104bpcsx_5024ISO15693FindCardSendFrame* frame_temp;
    frame_temp = (M104bpcsx_5024ISO15693FindCardSendFrame*)frame_buff;

    send_size_temp = 0;
    frame_temp->frame_header = M104BPCSX_5024_FRAME_HEADER;
    send_size_temp += M104BPCSX_5024_FRAME_HEADER_LEN;
    frame_temp->frame_addr[0] = (rfid_handle->addr & 0xFF);
    frame_temp->frame_addr[1] = ((rfid_handle->addr >> 8) & 0xFF);
    send_size_temp += M104BPCSX_5024_FRAME_ADDR_LEN;
    frame_temp->frame_count = M104BPCSX_5024_FRAME_COUNT_LEN + M104BPCSX_5024_FRAME_CMD_LEN + M104BPCSX_5024_FRAME_CRC_LEN;
    send_size_temp += M104BPCSX_5024_FRAME_COUNT_LEN;
    frame_temp->frame_cmd = M104BPCSX_5024_ISO15693_FIND_CARD;
    send_size_temp += M104BPCSX_5024_FRAME_CMD_LEN;
    frame_temp->crc = data_sum(&frame_buff[M104BPCSX_5024_FRAME_ADDR_START], send_size_temp - M104BPCSX_5024_FRAME_HEADER_LEN);
    send_size_temp += M104BPCSX_5024_FRAME_CRC_LEN;
    frame_temp->frame_footer = M104BPCSX_5024_FRAME_FOOTER;
    send_size_temp += M104BPCSX_5024_FRAME_FOOTER_LEN;
    send_size_temp += m104bpcsx_5024_send_before_parse(&frame_buff[M104BPCSX_5024_FRAME_ADDR_START], send_size_temp - M104BPCSX_5024_FRAME_HEADER_LEN - M104BPCSX_5024_FRAME_FOOTER_LEN);
    frame_buff[send_size_temp - 1] = M104BPCSX_5024_FRAME_FOOTER;

    osStatus_t status = osOK;
    status = rfid_handle->write(rfid_handle, frame_buff, send_size_temp);
    if(status != osOK)
    {
        return status;
    }
    status = rfid_handle->read(rfid_handle, frame_buff, FRAME_BUFF_SIZE, execute_time);
    if(status < 0)
    {
        return status;
    }
    else
    {
        int16_t size = m104bpcsx_5024_read_parse(rfid_handle, frame_buff, status);
        if(size <= 0)
        {
            return size;
        }
        else
        {
            if(size != M104BPCSX_5024_ISO15693_FIND_CARD_DATA_LEN)
            {
                return osError;
            }
            else
            {
                //忽略第一个字节
                memcpy(card_id, &frame_buff[1], size - 1);
                return osOK;
            }
        }
    }
}
/**
 * @brief  读取ISO15693卡数据
 * @note   发送读取块数据命令,阻塞等待数据回复
 * @param  rfid_handle:         RFID句柄
 * @param  card_id:             卡ID
 * @param  data:                读取数据
 * @param  read_chunk_addr:    读取块地址
 * @param  read_chunk_number:  读取块数量
 * @param  execute_time: 执行时间(超时时间)单位ms
 * @retval osOK: 成功 osErrorParameter: 参数错误
 */
int16_t m104bpcsx_5024_iso15693_read_card(  M104bpcsx_5024* rfid_handle, uint8_t card_id[M104BPCSX_5024_FRAME_ISO15693_CARD_UID_LEN],
                                            uint8_t *data, uint8_t read_chunk_addr, uint8_t read_chunk_number, uint16_t execute_time)
{
    if(rfid_handle == NULL || card_id == NULL || rfid_handle->write == NULL || rfid_handle->read == NULL || read_chunk_number == 0 || data == NULL)
    {
        return osErrorParameter;
    }

    uint16_t send_size_temp;
    uint8_t frame_buff[FRAME_BUFF_SIZE] = {0};
    M104bpcsx_5024ISO15693ReadCardSendFrame* frame_temp;;
    frame_temp = (M104bpcsx_5024ISO15693ReadCardSendFrame*)frame_buff;

    send_size_temp = 0;
    frame_temp->frame_header = M104BPCSX_5024_FRAME_HEADER;
    send_size_temp += M104BPCSX_5024_FRAME_HEADER_LEN;
    frame_temp->frame_addr[0] = (rfid_handle->addr & 0xFF);
    frame_temp->frame_addr[1] = ((rfid_handle->addr >> 8) & 0xFF);
    send_size_temp += M104BPCSX_5024_FRAME_ADDR_LEN;
    
    frame_temp->frame_count = M104BPCSX_5024_FRAME_COUNT_LEN + M104BPCSX_5024_FRAME_CMD_LEN + M104BPCSX_5024_FRAME_CRC_LEN + 11;
    send_size_temp += M104BPCSX_5024_FRAME_COUNT_LEN;
    frame_temp->frame_cmd = M104BPCSX_5024_ISO15693_READ_CARD_CHUMK;
    send_size_temp += M104BPCSX_5024_FRAME_CMD_LEN;
    
    frame_temp->frame_mode_select = M104BPCSX_5024_FRAME_ISO15693_MODE_SELECT_UID ;
    send_size_temp += M104BPCSX_5024_FRAME_ISO15693_MODE_SELECT_LEN;
    memcpy(&frame_temp->frame_uid[0], card_id, M104BPCSX_5024_FRAME_ISO15693_CARD_UID_LEN);
    send_size_temp += M104BPCSX_5024_FRAME_ISO15693_CARD_UID_LEN;
    frame_temp->frame_chunk_addr = read_chunk_addr;
    send_size_temp += M104BPCSX_5024_FRAME_ISO15693_CHUNK_ADDR_LEN;
    frame_temp->frame_chunk_number = read_chunk_number;
    send_size_temp += M104BPCSX_5024_FRAME_ISO15693_CHUNK_NUMBER_LEN;
    
    
    frame_temp->crc = data_sum(&frame_buff[M104BPCSX_5024_FRAME_ADDR_START], send_size_temp - M104BPCSX_5024_FRAME_HEADER_LEN);
    send_size_temp += M104BPCSX_5024_FRAME_CRC_LEN;
    frame_temp->frame_footer = M104BPCSX_5024_FRAME_FOOTER;
    send_size_temp += M104BPCSX_5024_FRAME_FOOTER_LEN;
    send_size_temp += m104bpcsx_5024_send_before_parse(&frame_buff[M104BPCSX_5024_FRAME_ADDR_START], send_size_temp - M104BPCSX_5024_FRAME_HEADER_LEN - M104BPCSX_5024_FRAME_FOOTER_LEN);
    frame_buff[send_size_temp - 1] = M104BPCSX_5024_FRAME_FOOTER;

    osStatus_t status = osOK;
    status = rfid_handle->write(rfid_handle, frame_buff, send_size_temp);
    if(status != osOK)
    {
        return status;
    }
    status = rfid_handle->read(rfid_handle, frame_buff, FRAME_BUFF_SIZE, execute_time);
    if(status < 0)
    {
        return status;
    }
    else
    {
        int16_t size = m104bpcsx_5024_read_parse(rfid_handle, frame_buff, status);
        if(size <= 0)
        {
            return size;
        }
        else
        {
            //一个块数据为4个字节
            if(size != read_chunk_number * M104BPCSX_5024_CHUNK_SIZE)
            {
                return osError;
            }
            else
            {
                memcpy(data, frame_buff, read_chunk_number * M104BPCSX_5024_CHUNK_SIZE);
                return size;
            }
        }
    }
}
/**
 * @brief  天线状态控制发送
 * @note   发送天线状态控制命令
 * @param  rfid_handle:  RFID句柄
 * @param  status:  0:关闭天线 1:打开天线 其他值:不操作
 * @param  execute_time:  执行时间(超时时间)单位ms
 * @retval osOK: 成功 osErrorParameter: 参数错误
 */
osStatus_t m104bpcsx_5024_antenna_status(M104bpcsx_5024* rfid_handle, uint8_t enable, uint16_t execute_time)
{
    if(rfid_handle == NULL || rfid_handle->write == NULL || rfid_handle->read == NULL)
    {
        return osErrorParameter;
    }
    int result = 0;
    uint16_t send_size_temp;
    uint8_t frame_buff[64] = {0};
    M104bpcsx_5024AntennaStatusSendFrame* frame_temp;;
    frame_temp = (M104bpcsx_5024AntennaStatusSendFrame*)frame_buff;

    send_size_temp = 0;
    frame_temp->frame_header = M104BPCSX_5024_FRAME_HEADER;
    send_size_temp += M104BPCSX_5024_FRAME_HEADER_LEN;
    frame_temp->frame_addr[0] = (rfid_handle->addr & 0xFF);
    frame_temp->frame_addr[1] = ((rfid_handle->addr >> 8) & 0xFF);
    send_size_temp += M104BPCSX_5024_FRAME_ADDR_LEN;
    frame_temp->frame_count = M104BPCSX_5024_FRAME_COUNT_LEN + M104BPCSX_5024_FRAME_CMD_LEN + sizeof(frame_temp->frame_uaer_data) + M104BPCSX_5024_FRAME_CRC_LEN;
    send_size_temp += M104BPCSX_5024_FRAME_COUNT_LEN;
    frame_temp->frame_cmd = M104BPCSX_5024_ANTENNA_STATUS;
    send_size_temp += M104BPCSX_5024_FRAME_CMD_LEN;
    frame_temp->frame_uaer_data = enable;
    send_size_temp += sizeof(frame_temp->frame_uaer_data);
    frame_temp->crc = data_sum(&frame_buff[M104BPCSX_5024_FRAME_ADDR_START], send_size_temp - M104BPCSX_5024_FRAME_HEADER_LEN);
    send_size_temp += M104BPCSX_5024_FRAME_CRC_LEN;
    frame_temp->frame_footer = M104BPCSX_5024_FRAME_FOOTER;
    send_size_temp += M104BPCSX_5024_FRAME_FOOTER_LEN;
    send_size_temp += m104bpcsx_5024_send_before_parse(&frame_buff[M104BPCSX_5024_FRAME_ADDR_START], send_size_temp - M104BPCSX_5024_FRAME_HEADER_LEN - M104BPCSX_5024_FRAME_FOOTER_LEN);
    frame_buff[send_size_temp - 1] = M104BPCSX_5024_FRAME_FOOTER;

    osStatus_t status = rfid_handle->write(rfid_handle, frame_buff, send_size_temp);
    if(status != osOK)
    {
        return status;
    }
    status = rfid_handle->read(rfid_handle, frame_buff, FRAME_BUFF_SIZE, execute_time);
    if(status < 0)
    {
        return status;
    }
    else
    {
        int16_t size = m104bpcsx_5024_read_parse(rfid_handle, frame_buff, status);
        if(size <= 0)
        {
            return size;
        }
        else
        {
            if(size != 1)
            {
                return osError;
            }
            else
            {
                if(frame_buff[0] == 0X00)
                {
                    return osOK;
                }
                else
                {
                    return osError;
                }
            }
        }
    }

    return result;
}
/*---------------------------------common-----------------------------------*/
/**
 * @brief  数据校验和
 * @note   
 * @param  *data: 
 * @param  data_size: 
 * @retval 
 */
static uint8_t data_sum(uint8_t *data, uint8_t data_size)
{
    uint8_t sum_temp, i;

    sum_temp = 0;
    
    for (i = 0; i < data_size; i++)
    {
        sum_temp += data[i];
    }

    return sum_temp;
}
/**
 * @brief  发送数据前转义
 * @note   
 * @param  data:  
 * @param  count: 
 * @retval 返回转义后的数据长度
 */
static uint8_t m104bpcsx_5024_send_before_parse(uint8_t* data, uint16_t count)
{
    uint16_t index_temp;
    uint8_t data_temp[FRAME_BUFF_SIZE];
    uint16_t count_temp;

    memcpy(data_temp, data, count);
    count_temp = count;

    for(index_temp = 0; index_temp < count_temp; index_temp++)
    {
        if((data[index_temp] == M104BPCSX_5024_FRAME_HEADER) || (data[index_temp] == M104BPCSX_5024_FRAME_FOOTER) || (data[index_temp] == M104BPCSX_5024_FRAME_SPLIT_SYMBOL))
        {
            memcpy(&data[index_temp + 1], &data_temp[index_temp], count_temp - index_temp);
            data[index_temp] = M104BPCSX_5024_FRAME_SPLIT_SYMBOL;
            index_temp++;
            count_temp++;
            memcpy(data_temp, data, count_temp);
        }
    }

    return count_temp - count;
}
/**
 * @brief  接收数据后转义
 * @note   
 * @param  data: 
 * @param  count: 
 * @retval 返回转义后的数据长度
 */
static uint8_t m104bpcsx_5024_receive_after_parse(uint8_t* data, uint16_t count)
{
    uint16_t index_temp;
    uint16_t count_temp;

    count_temp = count;

    for(index_temp = 0; index_temp < count_temp; index_temp++)
    {
        if(data[index_temp] == M104BPCSX_5024_FRAME_SPLIT_SYMBOL)
        {
            if((data[index_temp + 1] == M104BPCSX_5024_FRAME_HEADER) || (data[index_temp + 1] == M104BPCSX_5024_FRAME_FOOTER) || (data[index_temp + 1] == M104BPCSX_5024_FRAME_SPLIT_SYMBOL))
            {
                memcpy(&data[index_temp], &data[index_temp + 1], count_temp - index_temp - 1);
                count_temp--;
            }
        }
    }

    memset(&data[count_temp], 0, count - count_temp);

    return  count - count_temp;
}
/**
 * @brief  读取数据解析
 * @note   
 * @param  rfid_handle_temp: rfid句柄
 * @param  *buffer: 传入数据并返回解析后的数据
 * @param  count: 传入数据长度
 * @retval 返回解析长度
 */
static int16_t m104bpcsx_5024_read_parse(M104bpcsx_5024* rfid_handle_temp, uint8_t *buffer, uint16_t count)
{
    if(count <= 6)
    {
        return -7;
    }

    uint16_t data_count_tmep = count;
    if((buffer[0] == M104BPCSX_5024_FRAME_HEADER) && (buffer[data_count_tmep - 1] == M104BPCSX_5024_FRAME_FOOTER))
    {
        data_count_tmep -= m104bpcsx_5024_receive_after_parse(&buffer[1], data_count_tmep - M104BPCSX_5024_FRAME_HEADER_LEN - M104BPCSX_5024_FRAME_FOOTER_LEN);

        if(data_count_tmep > count || data_count_tmep <= 0)
        {
            return -8;
        }

        buffer[data_count_tmep - 1] = M104BPCSX_5024_FRAME_FOOTER;
        M104bpcsx_5024_Frame* frame_header_temp = (M104bpcsx_5024_Frame*)buffer;
        uint16_t addr_tmep = (frame_header_temp->frame_addr[1] << 8) + frame_header_temp->frame_addr[0];
        if(addr_tmep != rfid_handle_temp->addr)
        {
            return -9;
        }
        int32_t result_count = 0;
        uint8_t result[FRAME_BUFF_SIZE] = {0};
        switch(frame_header_temp->frame_cmd)
        {
            case M104BPCSX_5024_ISO15693_READ_CARD_CHUMK:
                result_count = m104bpcsx_5024_iso15693_read_card_decode(buffer, data_count_tmep, result);
                break;
            case M104BPCSX_5024_ISO15693_FIND_CARD:
            {
                result_count = m104bpcsx_5024_iso15693_find_card_decode(buffer, data_count_tmep, result);
                break;
            }
            case M104BPCSX_5024_ANTENNA_STATUS:
            {
                result_count = m104bpcsx_5024_antenna_status_decode(buffer, data_count_tmep, result);
                break;
            }
            default:
            {
                break;
            }
        }

        if(result_count > 0 && result_count <= FRAME_BUFF_SIZE)
        {
            memcpy(buffer, &result[1], result_count);
            return result_count;
        }
        else
        {
            return result_count;
        }
    }
    else
    {
        return osError;
    }
}
/*------------------------------------------init------------------------------*/
/**
 * @brief  RFID初始化
 * @note   
 * @param  *rfid_handle: 
 * @param  addr: 
 * @param  write: 
 * @param  read: 
 * @retval 
 */
osStatus_t m104bpcsx_5024_init(M104bpcsx_5024* rfid_handle, uint16_t addr, m104bpcsx_5024_write_t write, m104bpcsx_5024_read_t read)
{
    if(rfid_handle == NULL || write == NULL || read == NULL)
    {
        return osErrorParameter;
    }

    rfid_handle->addr = addr;
    rfid_handle->write = write;
    rfid_handle->read = read;

    return osOK;
}
