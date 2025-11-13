/**
 * @file rfid_driver_uart.c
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
#include "rfid_driver_uart.h"
/* Private includes ----------------------------------------------------------*/
#if (RFID_DRIVER_MODE == 2)
#ifdef __RTTHREAD__
#include "rtdevice.h"

#define DBG_TAG "rfid uart"
#define DBG_LVL DBG_INFO
#include <rtdbg.h>
#endif // __RTTHREAD__
/* Private define ------------------------------------------------------------*/
#define BSP_UART_BUFSIZE    64
/* Private macro -------------------------------------------------------------*/

/* Private typedef -----------------------------------------------------------*/
/* 串口接收消息结构 */
struct rx_msg
{
    rt_device_t dev;
    rt_size_t size;
};
/* RFID 串口设备 */
typedef struct 
{
    const char *name;       /* RFID名 */
    const char *dev_name;   /* 设备名 */
    rt_device_t serial;     /* 串口设备 */
    rt_bool_t is_init;      /* 是否初始化 */
    osMessageQueueId_t serialQueueHandle;
}rfid_serial_t;
/* RFID总线 */
typedef struct 
{
    rfid_serial_t *dev;     /* 串口设备 */
    rt_uint8_t  rfid_num;   /* RFID编号 */
}rfid_bus_t;
/* Private variables ---------------------------------------------------------*/
/* RFID uart设备 */
static rfid_serial_t rfid_serial[RFID_BOARD_NUM] = 
{
    {"RFID1", RFID1_UART_NAME},
    {"RFID2", RFID2_UART_NAME},
};
/* RFID 总线 */
static rfid_bus_t rfid_bus = {0};
/* Definitions for rfidQueue */
const osMessageQueueAttr_t serialQueue_attributes = 
{
    .name = "rfidSerialQueue"
};

static void rfid_driver_init(M104bpcsx_5024 *rfid);
static void rfid_driver_deinit(M104bpcsx_5024 *rfid);
static rt_int8_t rfid_bus_setting(uint8_t num);
static int16_t m104bpcsx_5024_read(m104bpcsx_5024_t m104bpcsx_5024, uint8_t* data, uint16_t size, uint16_t timeout);
static osStatus_t m104bpcsx_5024_write(m104bpcsx_5024_t m104bpcsx_5024, uint8_t* data, uint16_t size);
/* Exported variables ---------------------------------------------------------*/
rfid_app_t rfid_app_uart = 
{
    .is_init = 0,
    .init = rfid_driver_init,
    .deinit = rfid_driver_deinit,
    .bus_setting = rfid_bus_setting,
    .read = m104bpcsx_5024_read,
    .write = m104bpcsx_5024_write,
};
/* Private function prototypes -----------------------------------------------*/
#ifndef __RTTHREAD__
typedef struct 
{
    UART_HandleTypeDef *huart;
    DMA_HandleTypeDef *hdma_rx;
    uint8_t rx_buffer[BSP_UART_BUFSIZE];
    osSemaphoreId_t rx_semaphore;
    uint16_t rx_len;
}rfid_driver_uart;

extern UART_HandleTypeDef huart1;
extern UART_HandleTypeDef huart3;
extern DMA_HandleTypeDef hdma_usart1_rx;
extern DMA_HandleTypeDef hdma_usart3_rx;

rfid_driver_uart device[RFID_BOARD_NUM] =
{
    {&huart3, &hdma_usart3_rx},
    {&huart1, &hdma_usart1_rx},
};

rt_device_t serial[RFID_BOARD_NUM] =
{
    &huart3,
    &huart1,
};

rfid_driver_uart *device_find(rt_device_t dev)
{
    if(dev == &huart3)
    {
        return &device[0];
    }
    else if(dev == &huart1)
    {
        return &device[1];
    }
    else
    {
        return NULL;
    }
}

rt_device_t rt_device_find(const char *name)
{
    if(!strcmp(name, RFID1_UART_NAME))
    {
        return serial[0];
    }
    else if(!strcmp(name, RFID2_UART_NAME))
    {
        return serial[1];
    }
    else
    {
        return NULL;
    }
}
rt_err_t rt_device_control(rt_device_t dev, int cmd, void *arg)
{
    struct serial_configure *config = (struct serial_configure *)arg;
    dev->Init.BaudRate = config->baud_rate;
    if (HAL_UART_Init(dev) != HAL_OK)
    {
        Error_Handler();
    }
    return 0;
}
rt_err_t rt_device_open(rt_device_t dev, rt_uint16_t oflag)
{
    device_find(dev)->rx_semaphore = osSemaphoreNew(1, 0, NULL);
    HAL_UARTEx_ReceiveToIdle_DMA(dev, device_find(dev)->rx_buffer, BSP_UART_BUFSIZE);
    return 0;
}
rt_err_t rt_device_set_rx_indicate(rt_device_t dev,
                                   rt_err_t (*rx_ind)(rt_device_t dev,
                                   rt_size_t size))
{
    return 0;
}
rt_err_t rt_device_close(rt_device_t dev)
{
    return 0;
}
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size)
{
    rfid_driver_uart *uart = NULL;
    if (huart->Instance == USART1)
    {
        uart = &device[1];
    }
    else if( huart->Instance == USART3)
    {
        uart = &device[0];
    }

    if(uart != NULL)
    {
        uart->rx_len = Size;
        osSemaphoreRelease(uart->rx_semaphore);
    }
}
rt_ssize_t rt_device_read(rt_device_t dev,
                         rt_off_t    pos,
                         void       *buffer,
                         rt_size_t   size)
{
    uint16_t rx_len = 0;
    rfid_driver_uart *uart = device_find(dev);
    osStatus_t ret = osSemaphoreAcquire(uart->rx_semaphore, RFID_TIMEOUT);
    HAL_UARTEx_ReceiveToIdle_DMA(dev, uart->rx_buffer, BSP_UART_BUFSIZE);
    if(ret == osOK)
    {
        rx_len = uart->rx_len;
        uart->rx_len = 0;
        memcpy(buffer, uart->rx_buffer, rx_len);
        memset(uart->rx_buffer, 0, BSP_UART_BUFSIZE);
        return rx_len;
    }
    else
    {
        return ret;
    }
}
rt_ssize_t rt_device_write(rt_device_t dev,
                          rt_off_t    pos,
                          const void *buffer,
                          rt_size_t   size)
{
    HAL_StatusTypeDef ret = HAL_UART_Transmit(dev, buffer, size, RFID_TIMEOUT);
    if(ret == HAL_OK)
    {
        return size;
    }
    else
    {
        return -ret;
    }
}
#endif //! __RTTHREAD__
/* 接收数据回调函数 */
static rt_err_t uart_input(rt_device_t dev, rt_size_t size)
{
    struct rx_msg msg = {0};
    msg.dev = dev;
    msg.size = size;

    rt_uint8_t i = 0;
    for(i = 0; i < RFID_BOARD_NUM; i++)
    {
        if(rfid_serial[i].serial == dev)
        {
            break;
        }
    }
    if(i == RFID_BOARD_NUM)
    {
        LOG_E("%s uart input error", rfid_serial[i].name);
        return -1;
    }
    /* 发送数据到消息队列 */
    osStatus_t result = osMessageQueuePut(rfid_serial[i].serialQueueHandle, &msg, 0, 0);
    if (result == osErrorResource)
    {
        /* 消息队列满 */
        LOG_W("%s message queue full", rfid_serial[i].name);
    }
    return result;
}
/**
 * @brief  驱动初始化
 * @note   
 * @retval None
 */
static void rfid_driver_init(M104bpcsx_5024 *rfid)
{
    rt_uint8_t i = 0;
    for (i = 0; i < RFID_BOARD_NUM; i++)
    {
        rfid_serial[i].serial = rt_device_find(rfid_serial[i].dev_name);
        if(rfid_serial[i].serial == RT_NULL)
        {
            LOG_E("%s find %s error", rfid_serial[i].name, rfid_serial[i].dev_name);
            continue;
        }

        struct serial_configure config = RT_SERIAL_CONFIG_DEFAULT;  /* 初始化配置参数 */
        config.baud_rate = BAUD_RATE_19200;
        config.rx_bufsz = BSP_UART_BUFSIZE;
        config.tx_bufsz = BSP_UART_BUFSIZE;
#ifdef __RTTHREAD__
        config.dma_ping_bufsz = BSP_UART_BUFSIZE;
#endif //__RTTHREAD__
        if(rt_device_control(rfid_serial[i].serial, RT_DEVICE_CTRL_CONFIG, &config) != RT_EOK)
        {
            LOG_E("%s config %s error", rfid_serial[i].name, rfid_serial[i].dev_name);
            continue;
        }
        /* 以 DMA 接收及轮询发送方式打开串口设备 */
        if(rt_device_open(rfid_serial[i].serial, RT_DEVICE_FLAG_RX_NON_BLOCKING | RT_DEVICE_FLAG_TX_NON_BLOCKING) != RT_EOK)
        {
            LOG_E("%s open %s error", rfid_serial[i].name, rfid_serial[i].dev_name);
            continue;
        }
        /* 设置接收回调函数 */
        if(rt_device_set_rx_indicate(rfid_serial[i].serial, uart_input) != RT_EOK)
        {
            LOG_E("%s set %s rx indicate error", rfid_serial[i].name, rfid_serial[i].dev_name);

            continue;
        }
        /* creation of rfid_app_uart to serial Queue */
#ifdef __RTTHREAD__
        rfid_serial[i].serialQueueHandle = osMessageQueueNew (1, sizeof(struct rx_msg), &serialQueue_attributes);
        if(rfid_serial[i].serialQueueHandle == NULL)
        {
            LOG_E("%s serial %s queue create error", rfid_serial[i].name, rfid_serial[i].dev_name);
            continue;
        }
#endif //__RTTHREAD__
        rfid_serial[i].is_init = 1;
    }

    if(i != RFID_BOARD_NUM)
    {
        rfid_app_uart.is_init = 0;
        LOG_E("uart init failed %s", __func__);
    }
    else
    {
        rfid_app_uart.is_init = 1;
        rfid->priv = &rfid_bus;
    }
}
/**
 * @brief  驱动反初始化
 * @note   
 * @retval None
 */
static void rfid_driver_deinit(M104bpcsx_5024 *rfid)
{
    for(rt_uint8_t i = 0; i < RFID_BOARD_NUM; i++)
    {
        if(rfid_serial[i].serial != RT_NULL)
        {
            rt_device_close(rfid_serial[i].serial);
        }
        if(rfid_serial[i].serialQueueHandle != NULL)
        {
            osMessageQueueDelete(rfid_serial[i].serialQueueHandle);
        }
    }
}
/**
 * @brief  RFID总线设置
 * @note   
 * @param  num: 
 * @retval 返回值
 */
static rt_int8_t rfid_bus_setting(uint8_t num)
{
    if(num >= RFID_TO_UART_NUM * RFID_BOARD_NUM)
    {
        return -2;
    }
    if(rfid_serial[num / RFID_TO_UART_NUM].is_init == 0)
    {
        return -1;
    }
    else
    {
        rfid_bus.dev = &rfid_serial[num / RFID_TO_UART_NUM];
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
static int16_t m104bpcsx_5024_read(m104bpcsx_5024_t m104bpcsx_5024, uint8_t* data, uint16_t size, uint16_t timeout)
{
    rfid_bus_t *bus = (rfid_bus_t*)m104bpcsx_5024->priv;
    if(bus == NULL || bus->dev == NULL)
    {
        LOG_E("%s bus error", __func__);
        return osError;
    }

    if(data == NULL || size == 0)
    {
        LOG_E("%s data or size error", bus->dev->name);
        return osError;
    }

    struct rx_msg msg = {0};
    rt_uint32_t rx_length;

    /* 从消息队列中读取消息 */
    if(bus->dev->serialQueueHandle != NULL)
    {
        osStatus_t result = osMessageQueueGet(bus->dev->serialQueueHandle, &msg, NULL, timeout);
        if (result != osOK)
        {
            LOG_E("%s serial message queue receive timeout", bus->dev->name);
            return osErrorTimeout;
        }
        if(msg.size > size)
        {
            LOG_E("%s data size error", bus->dev->name);
            return osError;
        }
        /* 从串口读取数据 */
        rx_length = rt_device_read(msg.dev, 0, data, msg.size);
    }
    else
    {
        rx_length = rt_device_read(bus->dev->serial, 0, data, size);
    }

    if (rx_length <= 0)
    {
        LOG_E("%s read error", bus->dev->name);
        return osError;
    }
    LOG_D("%s read %d", bus->dev->name, rx_length);
    LOG_HEX("read", 8, data, rx_length);
    return rx_length;
}
/**
 * @brief  写入数据
 * @note   
 * @param  m104bpcsx_5024:
 * @param  data: 
 * @param  size: 
 * @retval 
 */
static osStatus_t m104bpcsx_5024_write(m104bpcsx_5024_t m104bpcsx_5024, uint8_t* data, uint16_t size)
{
    rfid_bus_t *bus = (rfid_bus_t*)m104bpcsx_5024->priv;
    if(bus == NULL || bus->dev == NULL)
    {
        LOG_E("%s bus error", __func__);
        return osError;
    }

    if(data == NULL || size == 0)
    {
        LOG_E("%s data or size error", bus->dev->name);
        return osError;
    }
    LOG_D("%s write %d", bus->dev->name, size);
    LOG_HEX("write", 8, data, size);
    if(rt_device_write(bus->dev->serial, 0, data, size) == size)
    {
        return osOK;
    }
    else
    {
        return osErrorResource;
    }
}
#endif // RFID_DRIVER_MODE
