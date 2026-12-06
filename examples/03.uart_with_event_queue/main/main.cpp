/*
 * Example program to use a GNSS receiver (LC76G) with elrebo-de/generic_uart
 * if calls readCb callback function with all data at read timeout
 * so e.g. after a burst from LC76G GNSS receiver
 */

#include <string>
#include <vector>
#include <sstream>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "generic_uart.hpp"
#include "esp_log.h"

std::string tag = "Basic LC76G GNSS receiver";

void readCb(std::string stringBuffer)
{
    ESP_LOGI(tag.c_str(), "Buffer(length=%i): \n%s", stringBuffer.length(), stringBuffer.c_str());
}

extern "C" void app_main(void)
{
    vTaskDelay(500 / portTICK_PERIOD_MS); // delay 0.5 seconds

    ESP_LOGI(tag.c_str(), "Basic LC76G GNSS receiver Example Program using GenericUart with internal rx_task and event queue");

    // set UART configuration
    const uart_port_t uart_num = UART_NUM_2;
    uint32_t uart_buffer_size = 2048;

    uart_config_t uart_config = {
        .baud_rate = 115200,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .rx_flow_ctrl_thresh = 0,
#if ESP_IDF_VERSION_MAJOR == 6
        .rx_glitch_filt_thresh = 0,
#endif
        .source_clk = UART_SCLK_DEFAULT,
        .flags = {
           .allow_pd = 0,
           .backup_before_sleep = 0,
        },
    };
    // M5STACK CORE2 V1.1
    const int uart_tx_pin = 32;
    const int uart_rx_pin = 33;

    // M5ATOM LITE
    // const int uart_tx_pin = 26;
    // const int uart_rx_pin = 32;

    {
        ESP_LOGI(tag.c_str(), "GenericUart with rx_task");
        // GenericUart class is allocated on the heap, so that it survives the end of the main task
        // for each burst of NMEA sentences, callback function readCb() is called (triggered by timeout)
        GenericUart* gnssUart = new GenericUart(
                     "LC76G GNSS UART",
                     uart_num,
                     &uart_config,
                     uart_tx_pin,
                     uart_rx_pin,
                     uart_buffer_size,
                     readCb);

        std::string command;
        // send PAIR command cold start
        gnssUart->writeString("$PAIR006*3C\r\n");
        vTaskDelay(500 / portTICK_PERIOD_MS); // delay 500 ms

        // send PAIR command to set 1Hz update rate
        gnssUart->writeString("$PAIR050,1000*12\r\n");
        vTaskDelay(10 / portTICK_PERIOD_MS); // delay 10 ms
    }
}
