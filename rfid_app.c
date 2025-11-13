/**
 * @file rfid.c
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
#include "rfid_app.h"
/* Private includes ----------------------------------------------------------*/
#include <stdbool.h>
#include "../../application_layer/parameter_general/general.h"
#include "../../communication_layer/cantsk/cantsk.h"
#include "../../communication_layer/canmsg/canmsg_interface.h"

#ifdef __RTTHREAD__
#define DBG_TAG "rfid"
#define DBG_LVL DBG_INFO
#include <rtdbg.h>
#endif /* __RTTHREAD__ */
/* Private define ------------------------------------------------------------*/
#define RFID_PROTOCOL_NUM (6 * 8) //协议支持通讯的卡数量
#define RFID_ADDR         (0x00)

#define RFID_HARDWARE_NUM (RFID_TO_UART_NUM * RFID_BOARD_NUM) //硬件支持通讯的卡数量
#define RFID_DATA_NUM     (M104BPCSX_5024_FRAME_USER_DATA_MAX_LEN)
/* Private macro -------------------------------------------------------------*/
#define USER_SET_BIT(x, bit) (x |= (1 << bit))  /* 置位第bit位 */
#define USER_CLR_BIT(x, bit) (x &= ~(1 << bit)) /* 清除第bit位 */
#define USER_GET_BIT(x, bit) (x & (1 << bit))   /* 获取第bit位 */
/* Private typedef -----------------------------------------------------------*/
/* 卡结构 */
typedef struct
{
    /* 卡ID */
    uint8_t id[M104BPCSX_5024_FRAME_ISO15693_CARD_UID_LEN];
    /* 卡数据 */
    uint8_t data[16 * 4];
} card_t;
typedef struct
{
    uint8_t addr;
    uint8_t size;
} rfid_queue_t;
enum
{
    RFID_DATA_OK    = 0XA5,
    RFID_DATA_EMPTY = 0XA6,
    RFID_MAP_OK     = 0XAB,
};
/* Private variables ---------------------------------------------------------*/
#if (RFID_DRIVER_MODE == 1)
static rfid_app_t *rfid_app = &rfid_app_spi;
#elif (RFID_DRIVER_MODE == 2)
static rfid_app_t *rfid_app = &rfid_app_uart;
#endif /* RFID_DRIVER_MODE */
/* 卡数据 */
static card_t card[RFID_PROTOCOL_NUM] = {0};
/* 卡映射 */
static uint8_t card_map[RFID_PROTOCOL_NUM / 8] = {0};
/* RFID设备 */
static M104bpcsx_5024 rfid = {0};

const osMessageQueueAttr_t rfidQueue_attributes =
    {
        .name = "rfidqueue"};
osMessageQueueId_t rfidQueueHandle = NULL;

const osThreadAttr_t rfidTask_attributes =
    {
        .name       = "rfidTask",
        .priority   = (osPriority_t)osPriorityNormal,
        .stack_size = 512 * 4};
osThreadId_t rfidthreadHandle = NULL;
/* Private function prototypes -----------------------------------------------*/
/**
 * @brief  控制RFID天线
 * @param  enable: 1 - 打开 0 - 关闭
 * @retval 返回状态
 */
static osStatus_t rfid_antenna_control(rt_bool_t enable)
{
    osStatus_t status = osOK;
    if (enable)
    {
        status = m104bpcsx_5024_antenna_status(&rfid, 1, RFID_TIMEOUT);
    }
    else
    {
        status = m104bpcsx_5024_antenna_status(&rfid, 0, RFID_TIMEOUT);
    }

    if (status != osOK && status != osErrorTimeout)
    {
        LOG_E("antenna control error %d", status);
    }
    return status;
}
/**
 * @brief Checks if all bytes in the data array are zero.
 *
 * @param data Pointer to the data array.
 * @param size Size of the data array.
 * @return true if all bytes are zero, false otherwise.
 */
static bool is_all_zeros(const U8 *data, int size)
{
    for (int i = 0; i < size; i++)
    {
        if (data[i] != 0)
        {
            return false;
        }
    }
    return true;
}
/**
 * @brief Sets the card data in the appropriate data fields.
 *
 * @param data Pointer to the data array.
 */
static void set_card_data(const U8 *data)
{
    set_ModuleOptionalPDO_OptionalData2(data[0]);
    set_ModuleOptionalPDO_OptionalData3(data[1]);
    set_ModuleOptionalPDO_OptionalData4(data[2]);
    set_ModuleOptionalPDO_OptionalData5(data[3]);
    set_ModuleOptionalPDO_OptionalData6(data[4]);
    set_ModuleOptionalPDO_OptionalData7(data[5]);
}
/**
 * @brief Sets the RFID CAN status.
 *
 * @param status Status of the RFID operation.
 */
static void set_rfid_can_status(U8 status)
{
    set_ModuleOptionalPDO_OptionalData8(status);
}
/**
 * @brief Handles reading of a single RFID card.
 *
 * @param map Pointer to the array where the RFID map will be stored.
 * @param addr Address for the RFID map.
 * @param status Status of the operation.
 */
static void handle_single_read(U8 *map, U8 addr, int status)
{
    if (status != osOK)
    {
        set_rfid_can_status(status);
    }
    else
    {
        if (rfid_app->bus_setting(addr) != 0)
        {
            return;
        }

        rfid_antenna_control(RT_TRUE);
        int16_t size = m104bpcsx_5024_iso15693_read_card(&rfid, card[addr].id, card[addr].data, RFID_ADDR, RFID_DATA_NUM, RFID_TIMEOUT);
        rfid_antenna_control(RT_FALSE);
        if (size <= 0)
        {
            LOG_E("num %d read card error size %d", addr, size);
            set_rfid_can_status(size);
        }
        else
        {
            LOG_D("num %d", addr);
            LOG_HEX("readcard", 8, card[addr].data, size);
            if (is_all_zeros(card[addr].data, size))
            {
                set_rfid_can_status(RFID_DATA_EMPTY);
            }
            else
            {
                set_rfid_can_status(RFID_DATA_OK);
                set_card_data(card[addr].data);
            }
        }
    }
}
/**
 * @brief Handles reading of multiple RFID cards.
 */
static void handle_multiple_read(U8 *map)
{
    LOG_HEX("cardmap", 8, card_map, sizeof(card_map));
    set_card_data(map);
    set_rfid_can_status(RFID_MAP_OK);
}
/**
 * @brief Processes the RFID read operation and determines the appropriate action.
 *
 * @param len Length of the RFID data.
 * @param map Pointer to the array where the RFID map will be stored.
 * @param addr Address for the RFID map.
 * @param status Status of the operation.
 * @return TRUE if successful, FALSE otherwise.
 */
static bool process_read(int len, U8 *map, U8 addr, int status)
{
    rt_memset(card[addr].data, 0, sizeof(card[addr].data));
    set_card_data(card[addr].data);
    if (len == 1)
    {
        handle_single_read(map, addr, status);
    }
    else
    {
        handle_multiple_read(map);
    }
    return (status == osOK) ? TRUE : FALSE;
}
/**
 * @brief  发送数据
 * @note   
 * @param  addr: 
 * @param  size: 
 * @retval 
 */
osStatus_t rfid_queue_send(U32 CtrlModuleExtend_optionalControlData)
{
    if (rfid_app->is_init == 0)
    {
        return osError;
    }
    uint8_t addr = CtrlModuleExtend_optionalControlData;
    uint8_t size = CtrlModuleExtend_optionalControlData >> 8;

    rfid_queue_t data =
        {
            .addr = addr,
            .size = size};
    return osMessageQueuePut(rfidQueueHandle, &data, 0, 0);
}
/**
 * @brief  RFID任务
 * @note   
 * @retval None
 */
void rfid_task(void *parameter)
{
#ifdef F407_6MOTORS_BOARD
    HAL_GPIO_WritePin(GPIOE, GPIO_PIN_13, GPIO_PIN_SET);
#else
    HAL_GPIO_WritePin(GPIOE, GPIO_PIN_13, GPIO_PIN_RESET);
#endif // F407_6MOTORS_BOARD

    //等待RFID初始化完成
    osDelay(3000);
    //! 上位机缓存初始化为0,这里必须初始化不为0,否则会导致上位机缓存错误
    uint8_t    cnt    = 0X03;
    osStatus_t status = m104bpcsx_5024_init(&rfid, 0x00, rfid_app->write, rfid_app->read);
    if (status != osOK)
    {
        LOG_E("rfid init error %d", status);
        rfid_app->is_init = 0;
    }
    /* creation of rfid to canRx Queue */
    rfidQueueHandle = osMessageQueueNew(1, sizeof(rfid_queue_t), &rfidQueue_attributes);
    if (rfidQueueHandle == NULL)
    {
        LOG_E("rfid queue create error");
        rfid_app->is_init = 0;
    }
    rfid_app->init(&rfid);
    /* 错误处理 */
    if (rfid_app->is_init == 0)
    {
        rfid_app->deinit(&rfid);
        osMessageQueueDelete(rfidQueueHandle);
        rt_memset(&rfid, 0, sizeof(rfid));
        osThreadExit();
    }
    else
    {
        rt_int8_t ret = 0;
        for (uint8_t i = 0; i < RFID_HARDWARE_NUM; i++)
        {
            ret = rfid_app->bus_setting(i);
            if (ret == -1)
            {
                LOG_W("num %d bus init failed", i);
                continue;
            }
            else if (ret == -2)
            {
                LOG_E("num %d bus setting error", i);
                break;
            }
            if (rfid_antenna_control(RT_FALSE) == osOK)
            {
                LOG_I("RFID _%d successfully identified", i);
            }
        }
    }

    while (1)
    {
        uint8_t      i               = 0;
        uint8_t      start_addr      = 0XFF;
        uint8_t      len             = 0XFF;
        rfid_queue_t receivedMessage = {0};

        status = osMessageQueueGet(rfidQueueHandle, &receivedMessage, NULL, osWaitForever);

        if (status != osOK)
        {
            LOG_E("message queue receive error %d", status);
            goto out;
        }

        start_addr = receivedMessage.addr;
        len        = receivedMessage.size;

        if (start_addr + len > RFID_PROTOCOL_NUM || len == 0)
        {
            LOG_E("card num error addr %d len %d", start_addr, len);
            status = osErrorParameter;
            goto out;
        }
        else
        {
            LOG_D("card num addr %d len %d", start_addr, len);
        }

        for (i = start_addr; i < start_addr + len; i++)
        {
            //查找卡id
            rt_int8_t ret = rfid_app->bus_setting(i);
            if (ret == -1)
            {
                LOG_W("num %d bus init failed", i);
                continue;
            }
            else if (ret == -2)
            {
                LOG_E("num %d bus setting error", i);
                goto out;
            }
            status = rfid_antenna_control(RT_TRUE);
            if (status != osOK)
            {
                LOG_W("num %d cannot find chip", i);
                USER_CLR_BIT(card_map[i / 8], i % 8);
                continue;
            }
            status = m104bpcsx_5024_iso15693_find_card(&rfid, card[i].id, RFID_TIMEOUT);
            if (status != osOK)
            {
                //找不到卡为-11
                if (status != -11)
                {
                    LOG_E("num %d find card error %d", i, status);
                    goto out;
                }
                else
                {
                    LOG_I("num %d cannot find card", i);
                    USER_CLR_BIT(card_map[i / 8], i % 8);
                }
            }
            else
            {
                LOG_I("num %d can find card", i);
                LOG_HEX("findcard", 8, card[i].id, sizeof(card[i].id));
                uint8_t j = 0;
                for (j = 0; j < sizeof(card[i].id); j++)
                {
                    if (card[i].id[j] != 0)
                    {
                        break;
                    }
                }
                //卡id全0则清除,认为卡不存在
                if (j == sizeof(card[i].id))
                {
                    USER_CLR_BIT(card_map[i / 8], i % 8);
                }
                else
                {
                    USER_SET_BIT(card_map[i / 8], i % 8);
                }
            }
            //! 关闭天线失败, 不做处理;由下一次开关进行尝试;失败可以处理的手段为重复尝试或关闭电源
            rfid_antenna_control(RT_FALSE);
        }

    out:
        process_read(len, card_map, start_addr, status);
        set_ModuleOptionalPDO_OptionalData9(cnt << 6 | start_addr);
        if (++cnt > 3)
        {
            cnt = 0; //重置计数器
        }
        cantsk_optional_tx2(FALSE);
    }
}
/**
 * @brief  RFID初始化
 * @note   
 * @retval 返回0表示初始化成功，返回-1表示初始化失败
 */
int rfid_init(void)
{
    rfidthreadHandle = osThreadNew(rfid_task, NULL, &rfidTask_attributes);
    if (rfidthreadHandle == NULL)
    {
        LOG_E("rfid task create error");
        return -1;
    }
    else
    {
        LOG_D("rfid task create success");
        return 0;
    }
}

#ifdef DRVIER_RFID_FINSH
#include <string.h>
void rfid_finsh(int argc, char *argv[])
{
    if (argc > 1)
    {
        if (!strcmp(argv[1], "read"))
        {
            if (argc > 2)
            {
                rt_uint32_t addr = atoi(argv[2]);
                rt_kprintf("read from %d\r\n", addr);
                U32 CtrlModuleExtend_optionalControlData = 1 << 8 | addr;
                rfid_queue_send(CtrlModuleExtend_optionalControlData);
            }
            else
            {
                rt_kprintf("rfid read <addr>        - read rfid data\n");
            }
        }
        else if (!strcmp(argv[1], "map"))
        {
            if (argc > 2)
            {
                rt_uint32_t addr = atoi(argv[2]);
                rt_uint32_t len  = atoi(argv[3]);
                if (len == 1)
                {
                    rt_kprintf("len = 1, please input read\r\n");
                    return;
                }
                rt_kprintf("read from %d len %d\r\n", addr, len);
                U32 CtrlModuleExtend_optionalControlData = len << 8 | addr;
                rfid_queue_send(CtrlModuleExtend_optionalControlData);
            }
            else
            {
                rt_kprintf("rfid map <addr> <len>   - read rfid map\n");
            }
        }
        else
        {
            rt_kprintf("Unknown command. Please enter 'rfid' for help\r\n");
        }
    }
    else
    {
        rt_kprintf("Usage: Please enter the data in base 10 format\r\n");
        rt_kprintf("rfid read <addr>        - read rfid data\r\n");
        rt_kprintf("rfid map <addr> <len>   - read rfid map\r\n");
    }
}
MSH_CMD_EXPORT(rfid_finsh, rfid_finsh test);
#endif // DRVIER_RFID_FINSH
