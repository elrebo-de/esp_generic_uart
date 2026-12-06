/*
 * Example program to use a GNSS receiver (LC76G) with elrebo-de/generic_uart
 * It uses GenericUart with an event queue and with pattern detection.
 * The pattern detection detects Newline characters and reads single lines from the UART
 * It calls readCb for every single record detected
 */

#include <string>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "generic_uart.hpp"

std::string tag = "Basic LC76G GNSS receiver";

void readCb(std::string stringBuffer)
{
    // remove line end characters
    std::string sentence = stringBuffer.substr(0, stringBuffer.find_first_of("\r\n"));
    //  print NMEA sentences to LOG
    ESP_LOGI(tag.c_str(), "Buffer(length=%i): %s", stringBuffer.length(), sentence.c_str());
}

extern "C" void app_main(void)
{
    vTaskDelay(500 / portTICK_PERIOD_MS); // delay 0.5 seconds

    ESP_LOGI(tag.c_str(), "Basic LC76G GNSS receiver Example Program using GenericUart with readCb, internal rx_task, event queue and pattern detection");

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
        ESP_LOGI(tag.c_str(), "GenericUart with readCb, internal rx_task_for_pattern_detection and pattern detection");
        // GenericUart class is allocated on the heap, so that it survives the end of the main task
        // for each NMEA sentence detected, callback function readCb() is called
        GenericUart* gnssUart = new GenericUart(
                     "LC76G GNSS UART",
                     uart_num,
                     &uart_config,
                     uart_tx_pin,
                     uart_rx_pin,
                     uart_buffer_size,
                     readCb,
                     std::string("\n"));

        // 1. send PAIR command cold start (using all available data)
        //ESP_ERROR_CHECK(gnssUart->writeString("$PAIR006*3C\r\n"));
        //vTaskDelay(250 / portTICK_PERIOD_MS); // delay 250 ms

        // 1. alternative: send PAIR command hot start (using all available data)
        ESP_ERROR_CHECK(gnssUart->writeString("$PAIR004*3E\r\n"));
        vTaskDelay(250 / portTICK_PERIOD_MS); // delay 250 ms

        // 2.a. send PAIR command to enable GAA records
        ESP_ERROR_CHECK(gnssUart->writeString("$PAIR062,0,1*3F\r\n"));
        vTaskDelay(100 / portTICK_PERIOD_MS); // delay 10 ms

        // 2.b. send PAIR command to enable RMC records
        ESP_ERROR_CHECK(gnssUart->writeString("$PAIR062,4,1*3B\r\n"));
        vTaskDelay(100 / portTICK_PERIOD_MS); // delay 10 ms

        // 2.c. send PAIR command to enable VTG records
        ESP_ERROR_CHECK(gnssUart->writeString("$PAIR062,5,1*3A\r\n"));
        vTaskDelay(100 / portTICK_PERIOD_MS); // delay 10 ms

        // 3.a send PAIR command to disable GLL records
        ESP_ERROR_CHECK(gnssUart->writeString("$PAIR062,1,0*3F\r\n"));
        vTaskDelay(100 / portTICK_PERIOD_MS); // delay 10 ms

        // 3.b. send PAIR command to disable GSA records
        ESP_ERROR_CHECK(gnssUart->writeString("$PAIR062,2,0*3C\r\n"));
        vTaskDelay(100 / portTICK_PERIOD_MS); // delay 10 ms

        // 3.c. send PAIR command to disable GSV records
        ESP_ERROR_CHECK(gnssUart->writeString("$PAIR062,3,0*3D\r\n"));
        vTaskDelay(100 / portTICK_PERIOD_MS); // delay 10 ms

        // 4. send PAIR command to set 5Hz update rate
        ESP_ERROR_CHECK(gnssUart->writeString("$PAIR050,200*21\r\n"));
        vTaskDelay(100 / portTICK_PERIOD_MS); // delay 10 ms

        // 4. alternative: send PAIR command to set 1Hz update rate
        //ESP_ERROR_CHECK(gnssUart->writeString("$PAIR050,1000*12\r\n"));
        //vTaskDelay(100 / portTICK_PERIOD_MS); // delay 10 ms
    }
}
