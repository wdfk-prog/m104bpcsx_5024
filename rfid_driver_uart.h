/**
 * @file rfid_driver_uart.h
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
/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef RFID_DRIVER_UART_H
#define RFID_DRIVER_UART_H

#ifdef __cplusplus
extern "C" {
#endif
/* Includes ------------------------------------------------------------------*/
#include "../../../driver_layer/RFID/rfid_app.h"
/* Exported constants --------------------------------------------------------*/
#ifndef __RTTHREAD__
#if (RFID_DRIVER_MODE == 2)
#define RFID_BOARD_NUM      (2)     //板子支持RFID插入数量
#define RFID_TO_UART_NUM    (1)     //SPI转UART的数量
#endif // RFID_DRIVER_MODE
#endif //! __RTTHREAD__
/* Exported macro ------------------------------------------------------------*/

/* Exported types ------------------------------------------------------------*/

/* Exported variables ---------------------------------------------------------*/
extern rfid_app_t rfid_app_uart;
/* Exported functions prototypes ---------------------------------------------*/
#ifdef __cplusplus
}
#endif

#endif /* RFID_DRIVER_UART_H */
