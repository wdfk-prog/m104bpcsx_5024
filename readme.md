
# RFID Reader Driver and Application (M104BPCSX-5024)

This project provides a complete driver and application layer solution for the M104BPCSX-5024 RFID module. It is designed with a layered architecture, supporting both SPI and UART communication protocols, making it flexible and easy to integrate into different hardware platforms. The primary application is to detect the presence of multiple RFID cards and report their status via the CAN bus.

---

# 中文版

## 概述

本项目是为 M104BPCSX-5024 RFID 模块设计的驱动与应用层完整解决方案。该方案采用分层架构，通过硬件抽象层支持 SPI 和 UART 两种通信方式，实现了高度的灵活性和可移植性。

核心功能是轮询检测多个 RFID 卡片是否存在，并将卡片状态位图通过 CAN 总线上报给主控单元。

## 主要特性

- **分层设计**：应用层与驱动层分离，逻辑清晰，易于维护。
- **通信协议抽象**：通过函数指针注册，无缝切换 SPI 或 UART 驱动，上层应用代码无需修改。
- **支持多通道**：能够管理和轮询多个 RFID 读卡器。
- **SPI 模式**：使用 MAX14830 SPI-to-UART 桥接芯片，通过 DMA 提升数据传输效率。
- **UART 模式**：采用串口空闲中断，实现高效、可靠的数据包接收。
- **低功耗策略**：在每次卡片检测后关闭 RFID 天线，以降低系统功耗。
- **CAN 总线集成**：通过消息队列接收上位机指令，并通过 CAN PDO 报文上报检测结果。

## 目录结构

```TREE
│  m104bpcsx_5024.c         // M104BPCSX-5024 协议解析与指令封装
│  m104bpcsx_5024.h
│  rfid_app.c                 // RFID 应用层，包含主任务逻辑
│  rfid_app.h
│
├─spi                         // SPI 通信驱动层
│      max14830.c             // MAX14830 (SPI-to-UART) 驱动
│      max14830.h
│      rfid_driver_spi.c      // RFID SPI 驱动接口实现
│      rfid_driver_spi.h
│
└─uart                        // UART 通信驱动层
        rfid_driver_uart.c     // RFID UART 驱动接口实现
        rfid_driver_uart.h
```

## 架构与实现细节

### 1. 应用层 (Application Layer)

应用层负责业务逻辑的实现，例如初始化、总线切换、卡片轮询和状态上报。

#### 硬件驱动抽象 (`rfid_app_t`)

为了解耦应用层和具体的硬件通信方式，我们定义了一个 `rfid_app_t` 结构体，通过注册不同的函数指针来适配 SPI 或 UART 驱动。

```c
typedef struct
{
    uint8_t is_init;
    void (*init)(M104bpcsx_5024 *rfid);
    void (*deinit)(void);
    rt_int8_t (*bus_setting)(uint8_t num);
    int16_t (*read)(m104bpcsx_5024_t m104bpcsx_5024, uint8_t* data, uint16_t size, uint16_t timeout);
    osStatus_t (*write)(m104bpcsx_5024_t m104bpcsx_5024, uint8_t* data, uint16_t size);
} rfid_app_t;
```

- **UART 驱动实例**:
  ```c
  rfid_app_t rfid_app_uart =
  {
      .init = rfid_driver_init,
      // ... 其他函数指针注册
      .read = m104bpcsx_5024_read,
      .write = m104bpcsx_5024_write,
  };
  ```
- **SPI 驱动实例**:
  ```c
  rfid_app_t rfid_app_spi =
  {
      .init = rfid_driver_init,
      // ... 其他函数指针注册
      .read = m104bpcsx_5024_read,
      .write = m104bpcsx_5024_write,
  };
  ```

#### 主任务线程 (`rfid_thread_entry`)

RFID 的核心逻辑在一个独立的 RTOS 线程中运行。

1.  **初始化**:
    - 根据选择的通信方式（SPI/UART），初始化对应的 `rfid_app_t` 实例。
    - 调用 `m104bpcsx_5024_init` 注册读写函数。
    - 调用 `rfid_app->init()` 初始化底层硬件。

2.  **总线探测**:
    - 线程启动后，会遍历所有可能的 RFID 通道。
    - 通过调用 `bus_setting(i)` 切换到指定通道，并尝试通信。
    - 如果通信成功，则关闭该通道的天线以节省功耗，并标记为可用。

3.  **循环检测**:
    - 线程阻塞等待来自 CAN 总线的消息队列。
    - 消息中包含需要检测的卡片起始地址 `start_addr` 和数量 `len`。
    - 遍历指定的通道：
        a. 调用 `bus_setting(i)` 切换到当前通道。
        b. 调用 `rfid_antenna_control(RT_TRUE)` 打开天线。
        c. 调用 `m104bpcsx_5024_iso15693_find_card` 探测卡片。
        d. 如果探测到卡片（返回 `osOK` 且卡 ID 不为全零），则在 `card_map` 位图中设置对应位。
        e. 如果未探测到卡片，则清除 `card_map` 中的对应位。
        f. 调用 `rfid_antenna_control(RT_FALSE)` 关闭天线。
    - 全部通道检测完毕后，将 `card_map` 结果通过 CAN 报文发送出去。

### 2. 驱动层 (Driver Layer)

驱动层负责底层硬件的通信实现。

#### SPI 驱动

- **硬件**: 通过 MAX14830 芯片将主控的 SPI 信号转换为四路 UART 信号，每路 UART 连接一个 RFID 模块。
- **收发方式**: 发送采用阻塞式 SPI，接收采用 DMA 方式，减少 CPU 占用。
- **数据接收**: 由于 SPI-to-UART 桥接的特性，无法直接使用硬件空闲中断。因此，我们采用**软件模拟空闲中断**的逻辑：
    1. 在 `timeout` 时间内，以固定的时间间隔 (`SPI_READ_CHECK_INTERVAL`) 查询 MAX14830 的接收 FIFO 深度。
    2. 如果 FIFO 深度在一次查询后不再增加，则认为一帧数据已接收完毕。
    3. 调用 `max14830_UART_Read` 读取所有数据。
    4. 如果超时仍未接收到稳定数据，则返回超时错误。

    ```c
    // 软件实现空闲中断逻辑伪代码
    while (timeout_not_expired)
    {
        last_fifo_depth = current_fifo_depth;
        current_fifo_depth = max14830_GetFifoDepth(); // 读取FIFO深度

        if (current_fifo_depth > 0 && current_fifo_depth == last_fifo_depth)
        {
            // FIFO深度稳定，数据接收完成
            max14830_ReadData();
            return success;
        }
        osDelay(CHECK_INTERVAL);
    }
    return timeout;
    ```

#### UART 驱动

- **硬件**: 主控的 UART 外设直接连接到 RFID 模块。
- **收发方式**: 发送采用阻塞式发送，接收则利用 UART 的**空闲中断**。
- **数据接收**:
    - 当总线上一段时间没有数据传输时，会触发 UART 空闲中断。
    - 在中断服务程序中，我们标记数据接收完成，并通知应用线程前来处理，实现了高效的数据帧接收。

---

# English Version

## Overview

This project is a complete driver and application layer solution designed for the M104BPCSX-5024 RFID module. It features a layered architecture that supports both SPI and UART communication protocols through a hardware abstraction layer, ensuring high flexibility and portability.

The core functionality is to poll for the presence of multiple RFID cards and report their status as a bitmap to a host controller via the CAN bus.

## Key Features

- **Layered Architecture**: Clear separation between the application and driver layers, simplifying maintenance.
- **Communication Protocol Abstraction**: Seamlessly switch between SPI or UART drivers by registering function pointers, requiring no changes to the application code.
- **Multi-Channel Support**: Capable of managing and polling multiple RFID readers.
- **SPI Mode**: Utilizes the MAX14830 SPI-to-UART bridge chip, with DMA for efficient data transfer.
- **UART Mode**: Employs UART idle-line interrupts for robust and efficient data packet reception.
- **Low-Power Strategy**: The RFID antenna is turned off after each card detection cycle to reduce power consumption.
- **CAN Bus Integration**: Receives commands from a host controller via a message queue and reports detection results using CAN PDO messages.

## Directory Structure

```TREE
│  m104bpcsx_5024.c         // M104BPCSX-5024 protocol parsing and command encapsulation
│  m104bpcsx_5024.h
│  rfid_app.c                 // RFID application layer, including the main task logic
│  rfid_app.h
│
├─spi                         // SPI communication driver layer
│      max14830.c             // MAX14830 (SPI-to-UART) driver
│      max14830.h
│      rfid_driver_spi.c      // RFID SPI driver interface implementation
│      rfid_driver_spi.h
│
└─uart                        // UART communication driver layer
        rfid_driver_uart.c     // RFID UART driver interface implementation
        rfid_driver_uart.h
```

## Architecture and Implementation Details

### 1. Application Layer

The application layer is responsible for business logic, such as initialization, bus switching, card polling, and status reporting.

#### Hardware Driver Abstraction (`rfid_app_t`)

To decouple the application layer from the specific hardware communication method, an `rfid_app_t` struct is defined. It uses function pointers to adapt to either the SPI or UART driver.

```c
typedef struct
{
    uint8_t is_init;
    void (*init)(M104bpcsx_5024 *rfid);
    void (*deinit)(void);
    rt_int8_t (*bus_setting)(uint8_t num);
    int16_t (*read)(m104bpcsx_5024_t m104bpcsx_5024, uint8_t* data, uint16_t size, uint16_t timeout);
    osStatus_t (*write)(m104bpcsx_5024_t m104bpcsx_5024, uint8_t* data, uint16_t size);
} rfid_app_t;
```

- **UART Driver Instance**:
  ```c
  rfid_app_t rfid_app_uart =
  {
      .init = rfid_driver_init,
      // ... other function pointer registrations
      .read = m104bpcsx_5024_read,
      .write = m104bpcsx_5024_write,
  };
  ```
- **SPI Driver Instance**:
  ```c
  rfid_app_t rfid_app_spi =
  {
      .init = rfid_driver_init,
      // ... other function pointer registrations
      .read = m104bpcsx_5024_read,
      .write = m104bpcsx_5024_write,
  };
  ```

#### Main Task Thread (`rfid_thread_entry`)

The core RFID logic runs in a dedicated RTOS thread.

1.  **Initialization**:
    - Initializes the appropriate `rfid_app_t` instance based on the selected communication mode (SPI/UART).
    - Registers the read/write functions by calling `m104bpcsx_5024_init`.
    - Initializes the underlying hardware by calling `rfid_app->init()`.

2.  **Bus Probing**:
    - On startup, the thread iterates through all possible RFID channels.
    - It switches to each channel using `bus_setting(i)` and attempts communication.
    - If successful, the channel's antenna is turned off to save power, and the channel is marked as available.

3.  **Polling Loop**:
    - The thread blocks, waiting for a message from the CAN bus message queue.
    - The message contains the starting address `start_addr` and the number of cards `len` to check.
    - It then iterates through the specified channels:
        a. Switch to the current channel using `bus_setting(i)`.
        b. Turn on the antenna with `rfid_antenna_control(RT_TRUE)`.
        c. Poll for a card using `m104bpcsx_5024_iso15693_find_card`.
        d. If a card is detected (returns `osOK` and card ID is not all zeros), the corresponding bit is set in the `card_map` bitmap.
        e. If no card is found, the corresponding bit in `card_map` is cleared.
        f. Turn off the antenna with `rfid_antenna_control(RT_FALSE)`.
    - After checking all requested channels, the resulting `card_map` is transmitted via a CAN message.

### 2. Driver Layer

The driver layer is responsible for low-level hardware communication.

#### SPI Driver

- **Hardware**: The host's SPI is connected to a MAX14830 chip, which bridges the SPI signal to four UART channels. Each UART channel connects to an RFID module.
- **Transmission**: Transmit operations are blocking. Receive operations use DMA to minimize CPU load.
- **Data Reception**: Due to the nature of the SPI-to-UART bridge, a hardware idle-line interrupt is not available. Instead, a **software-based idle detection** logic is implemented:
    1. Within a `timeout` period, the MAX14830's receive FIFO depth is polled at a fixed interval (`SPI_READ_CHECK_INTERVAL`).
    2. If the FIFO depth remains unchanged between polls, the data frame is considered complete.
    3. `max14830_UART_Read` is then called to retrieve all data from the FIFO.
    4. If the timeout is reached before a stable data frame is received, a timeout error is returned.

    ```c
    // Pseudocode for software-based idle detection
    while (timeout_not_expired)
    {
        last_fifo_depth = current_fifo_depth;
        current_fifo_depth = max14830_GetFifoDepth(); // Read FIFO depth

        if (current_fifo_depth > 0 && current_fifo_depth == last_fifo_depth)
        {
            // FIFO is stable, data reception is complete
            max14830_ReadData();
            return success;
        }
        osDelay(CHECK_INTERVAL);
    }
    return timeout;
    ```

#### UART Driver

- **Hardware**: The host's UART peripheral is directly connected to the RFID module.
- **Transmission**: Transmit operations are blocking. Receive operations utilize the UART's **idle-line interrupt**.
- **Data Reception**:
    - When the bus is idle for a certain period, a UART idle interrupt is triggered.
    - In the interrupt service routine (ISR), a flag is set to indicate that data reception is complete, and the application thread is notified to process the data, ensuring efficient frame handling.