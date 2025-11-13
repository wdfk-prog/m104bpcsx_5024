/**
 * @file rfid_driver_spi.c
 * @brief
 * @author huangly ()
 * @version 1.0
 * @date 2024-10-21
 *
 * @copyright Copyright (c) 2024
 *
 * @note :
 * @par 修改日志:
 * Date       Version Author      Description
 * 2024-10-21 1.0     huangly     first version
 */
/* Includes ------------------------------------------------------------------*/
#include "rfid_driver_spi.h"
/* Private includes ----------------------------------------------------------*/
#if (RFID_DRIVER_MODE == 1)
#include "rtdevice.h"
#include "max14830.h"
#include "drv_spi.h"

#define DBG_TAG "rfid spi"
#define DBG_LVL DBG_INFO
#include <rtdbg.h>
/* Private define ------------------------------------------------------------*/
#define SPI_BUS_NAME            DRVIER_MAX14830_SPI_BUS_NAME
#define SPI_READ_CHECK_INTERVAL (10) // 读取检查间隔 ms
/* Private macro -------------------------------------------------------------*/

/* Private typedef -----------------------------------------------------------*/
/* RFID SPI设备 */
typedef struct
{
    const char           *name;
    const char           *spi_cs_name;
    struct rt_spi_device *spi_device;
    rt_bool_t             is_init;
} rfid_spi_t;
/* RFID总线 */
typedef struct
{
    rfid_spi_t *spi;      /* SPI设备 */
    rt_uint8_t  rfid_num; /* RFID编号 */
} rfid_bus_t;
/* Private variables ---------------------------------------------------------*/
/* RFID SPI设备 */
static rfid_spi_t rfid_spi[] =
    {
        {"RFID1", "PA.0"},
        {"RFID2", "PA.1"},
        {"RFID3", "PA.2"},
        {"RFID4", "PA.3"},
        {"RFID5", "PB.0"},
        {"RFID6", "PC.0"},
};
/* RFID 总线 */
static rfid_bus_t rfid_bus                   = {0};
static Max14830   s_max14830[RFID_BOARD_NUM] = {0};
/* Exported variables ---------------------------------------------------------*/
static void       rfid_driver_init(M104bpcsx_5024 *rfid);
static void       rfid_driver_deinit(M104bpcsx_5024 *rfid);
static rt_int8_t  rfid_bus_setting(uint8_t num);
static int16_t    m104bpcsx_5024_read(m104bpcsx_5024_t m104bpcsx_5024, uint8_t *data, uint16_t size, uint16_t timeout);
static osStatus_t m104bpcsx_5024_write(m104bpcsx_5024_t m104bpcsx_5024, uint8_t *data, uint16_t size);
rfid_app_t        rfid_app_spi =
    {
        .init        = rfid_driver_init,
        .deinit      = rfid_driver_deinit,
        .bus_setting = rfid_bus_setting,
        .read        = m104bpcsx_5024_read,
        .write       = m104bpcsx_5024_write,
};
/* Private function prototypes -----------------------------------------------*/
/**
 * @brief  RFID总线设置
 * @note
 * @param  num:
 * @retval 返回0表示设置成功，返回-1表示设置失败, -2表示参数错误
 */
static rt_int8_t rfid_bus_setting(uint8_t num)
{
    if (num >= RFID_TO_UART_NUM * RFID_BOARD_NUM)
    {
        return -2;
    }
    if (rfid_spi[num / RFID_TO_UART_NUM].is_init == 0)
    {
        return -1;
    }
    else
    {
        rfid_bus.spi      = &rfid_spi[num / RFID_TO_UART_NUM];
        rfid_bus.rfid_num = num;
        return 0;
    }
}
/**
 * @brief  读取数据
 * @note   调用即阻塞等待数据回复
 * @param  m104bpcsx_5024:
 * @param  data:
 * @param  size:
 * @param  timeout:
 * @retval
 */
static int16_t m104bpcsx_5024_read(m104bpcsx_5024_t m104bpcsx_5024, uint8_t *data, uint16_t size, uint16_t timeout)
{
    rfid_bus_t *bus = (rfid_bus_t *)m104bpcsx_5024->priv;
    if (bus == NULL || bus->spi == NULL)
    {
        LOG_E("%s bus error", __func__);
        return osError;
    }

    if (data == NULL || size == 0)
    {
        LOG_E("%s_%d data or size error)", bus->spi->name, bus->rfid_num);
        return osError;
    }

    uint16_t   cnt  = timeout / SPI_READ_CHECK_INTERVAL;
    uint8_t    fifo = 0, last_fifo = 0;
    rt_int16_t ret = 0;
    while (cnt)
    {
        // 该部分为软件实现空闲中断逻辑
        last_fifo = fifo;
        fifo      = max14830_UART_ReadFifo(&s_max14830[bus->rfid_num / RFID_TO_UART_NUM], bus->rfid_num % RFID_TO_UART_NUM);
        if (fifo == 0)
        {
            osDelay(SPI_READ_CHECK_INTERVAL);
            cnt--;
            continue;
        }
        else
        {
            if (fifo != last_fifo)
            {
                osDelay(SPI_READ_CHECK_INTERVAL);
                cnt--;
                continue;
            }
        }

        ret = max14830_UART_Read(&s_max14830[bus->rfid_num / RFID_TO_UART_NUM], bus->rfid_num % RFID_TO_UART_NUM, data, size);
        if (ret < MAX14830_EOK)
        {
            LOG_E("%s_%d read error %d", bus->spi->name, bus->rfid_num, ret);
            break;
        }
        else
        {
            LOG_D("%s_%d read success", bus->spi->name, bus->rfid_num);
            LOG_HEX("rfid read", 8, data, ret);
            break;
        }
    }
    if (cnt == 0)
    {
        LOG_D("%s_%d rfid read timeout, fifo = %d", bus->spi->name, bus->rfid_num, fifo);
        return osErrorTimeout;
    }
    else
    {
        return ret;
    }
}
/**
 * @brief  写入数据
 * @note
 * @param  m104bpcsx_5024:
 * @param  data:
 * @param  size:
 * @retval
 */
static osStatus_t m104bpcsx_5024_write(m104bpcsx_5024_t m104bpcsx_5024, uint8_t *data, uint16_t size)
{
    rfid_bus_t *bus = (rfid_bus_t *)m104bpcsx_5024->priv;
    if (bus == NULL || bus->spi == NULL)
    {
        LOG_E("%s bus error", __func__);
        return osError;
    }
    LOG_D("%s_%d write", bus->spi->name, bus->rfid_num);
    LOG_HEX("rfid write", 8, data, size);
    eMAX14830_Err_t ret = max14830_UART_Write(&s_max14830[bus->rfid_num / RFID_TO_UART_NUM], bus->rfid_num % RFID_TO_UART_NUM, data, size);
    if (ret != MAX14830_EOK)
    {
        LOG_E("%s_%d write error %d", bus->spi->name, bus->rfid_num, ret);
        return osError;
    }
    return osOK;
}
/**
 * @brief  SPI数据传输
 * @note
 * @param  max14830:
 * @param  *msg:
 * @param  msg_size:
 * @retval
 */
static eMAX14830_Err_t max14830_xfer(max14830_t max14830, max14830_message_t *msg, uint8_t msg_size)
{
    rfid_spi_t *spi = (rfid_spi_t *)max14830->priv;
    if (spi == NULL || spi->name == NULL)
    {
        LOG_E("%s spi error", __func__);
        return MAX14830_ERR;
    }

    if (spi->spi_device == NULL)
    {
        LOG_E("%s spi device error", spi->name);
        return MAX14830_ERR;
    }

    if (msg == NULL || msg_size == 0)
    {
        LOG_E("%s msg or msg_size error", spi->name);
        return MAX14830_ERR;
    }

    struct rt_spi_message message;
    message.send_buf   = msg->send_buf;                                                               /* 发送缓冲区指针 */
    message.recv_buf   = msg->recv_buf;                                                               /* 接收缓冲区指针 */
    message.length     = (msg->send_length > msg->recv_length) ? msg->send_length : msg->recv_length; /* 发送 / 接收 数据字节数 */
    message.cs_take    = 1;                                                                           /* 发送前片选选中 */
    message.cs_release = 1;                                                                           /* 接收后释放片选 */
    message.next       = RT_NULL;                                                                     /* 指向继续发送的下一条消息的指针 */

    if (rt_spi_transfer_message(spi->spi_device, &message) != RT_NULL)
    {
        LOG_E("spi recv failed %s", spi->name);
        return MAX14830_ERR;
    }
    else
    {
        LOG_HEX("spi send", 8, message.send_buf, message.length);
        if (message.recv_buf != NULL)
        {
            LOG_HEX("spi recv", 8, message.recv_buf, message.length);
        }
        return HAL_OK;
    }
}
/**
 * @brief  延时函数
 * @note
 * @param  *level:
 * @retval
 */
static eMAX14830_Err_t max14830_osdelay(uint16_t ms)
{
    if (osDelay(ms) == osOK)
    {
        return MAX14830_EOK;
    }
    else
    {
        return MAX14830_ERR;
    }
}
/**
 * @brief  驱动初始化
 * @note
 * @retval None
 */
static void rfid_driver_init(M104bpcsx_5024 *rfid)
{
    uint8_t                     i = 0;
    struct rt_spi_configuration cfg;
    for (i = 0; i < sizeof(rfid_spi) / sizeof(rfid_spi[0]); i++)
    {
        /* PIN框架级 rt_pin_get api方式 */
        if (rt_hw_spi_device_attach(SPI_BUS_NAME, rfid_spi[i].name, rt_pin_get(rfid_spi[i].spi_cs_name)) != RT_EOK)
        {
            LOG_E("spi device attach failed %s", rfid_spi[i].name);
            continue;
        }

        rfid_spi[i].spi_device = (struct rt_spi_device *)rt_device_find(rfid_spi[i].name);
        if (rfid_spi[i].spi_device == NULL)
        {
            LOG_E("spi device find failed %s", rfid_spi[i].name);
            continue;
        }

        cfg.data_width = 8;
        cfg.mode       = RT_SPI_MASTER | RT_SPI_MODE_0 | RT_SPI_MSB;
        cfg.max_hz     = 2 * 1000 * 1000; /* 4M */
        // nothing to do, It can be config after the device has the bus
        rt_err_t ret = rt_spi_configure(rfid_spi[i].spi_device, &cfg);
        if (ret != RT_EOK && ret != -RT_EBUSY)
        {
            LOG_E("config failed %s, ret = %d", rfid_spi[i].name, ret);
            continue;
        }
    }

    if (i != sizeof(rfid_spi) / sizeof(rfid_spi[0]))
    {
        rfid_app_spi.is_init = 0;
        LOG_E("spi init failed %s", __func__);
        return;
    }

    rt_bool_t ret = 0;
    for (i = 0; i < sizeof(s_max14830) / sizeof(s_max14830[0]); i++)
    {
        s_max14830[i].xfer    = max14830_xfer;
        s_max14830[i].osdelay = max14830_osdelay;
        s_max14830[i].priv    = &rfid_spi[i];
        if (max14830_init(&s_max14830[i]) != MAX14830_EOK)
        {
            LOG_E("max14830 init failed %s", rfid_spi[i].name);
            rfid_spi[i].is_init = 0;
            continue;
        }
        else
        {
            LOG_D("max14830 init success %s", rfid_spi[i].name);
            rfid_spi[i].is_init = 1;
            ret                 = 1;
        }
    }
    // 只要有一路初始化成功即可使用
    if (ret == 1)
    {
        rfid_app_spi.is_init = 1;
        rfid->priv           = &rfid_bus;
    }
    else
    {
        rfid_app_spi.is_init = 0;
    }
}
/**
 * @brief  驱动反初始化
 * @note
 * @retval None
 */
static void rfid_driver_deinit(M104bpcsx_5024 *rfid)
{
    for (uint8_t i = 0; i < sizeof(rfid_spi) / sizeof(rfid_spi[0]); i++)
    {
        rt_hw_spi_device_detach(rfid_spi[i].name);
    }
    rfid->priv           = RT_NULL;
    rfid_app_spi.is_init = 0;
}
#endif // RFID_DRIVER_MODE
