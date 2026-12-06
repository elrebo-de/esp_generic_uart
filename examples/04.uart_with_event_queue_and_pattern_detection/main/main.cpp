/*
 * Example program to use a GNSS receiver (LC76G) with elrebo-de/generic_uart
 * It uses GenericUart with an event queue and with pattern detection.
 * The pattern detection detects Newline characters and reads single lines from the UART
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
    ESP_LOGI(tag.c_str(), "Buffer(length=%i): %s", stringBuffer.length(), stringBuffer.c_str());
}

extern "C" void rx_task(void *arg)
{
    GenericUart* uart = (GenericUart *) arg;
    uart_event_t event;

    uint8_t *dtmp = (uint8_t *) malloc(uart->getUartBufferSize());

    if (dtmp == NULL) {
        ESP_LOGE(uart->getTag().c_str(), "no memory for RX buffer!");
        vTaskDelete(NULL);
    }

    ESP_LOGI(uart->getTag().c_str(), "Tag: %s", uart->getTag().c_str());
    ESP_LOGI(uart->getTag().c_str(), "UartNum: %d", uart->getUartNum());
    ESP_LOGI(uart->getTag().c_str(), "UartBufferSize: %d", uart->getUartBufferSize());

    while (1) {
        // Wait for UART events with timeout to allow task yielding
        if (xQueueReceive(uart->getUartQueue(), (void *)&event, pdMS_TO_TICKS(100))) {
            switch (event.type) {
                case UART_PATTERN_DET: {
                    int pos;
                    // fetch all valid positions from the pattern queue
                    // if there is an event in the queue which has no corresponding pattern position
                    // in the pattern queue. pos == -1 and is ignored silently (no log, no flush!)
                    while ((pos = uart_pattern_get_pos(uart->getUartNum())) != -1) {
                        pos = uart_pattern_pop_pos(uart->getUartNum());
                        if (pos >= uart->getUartBufferSize() - 1) {
                            ESP_LOGW(uart->getTag().c_str(), "NMEA sentence too long (%d Bytes), it is discarded", pos);
                            uart_flush_input(uart->getUartNum());
                            ESP_ERROR_CHECK(uart_pattern_queue_reset(uart->getUartNum(), 50));
                            break;
                        }

                        int read_len = uart_read_bytes(uart->getUartNum(), dtmp, pos + 1, pdMS_TO_TICKS(100));
                        if (read_len >= 0) {
                            dtmp[read_len] = '\0';
                            char *nmea_start = strchr((char *)dtmp, '$');
                            if (nmea_start != NULL) {
                                nmea_start[strcspn(nmea_start, "\r\n")] = 0;
                                readCb(std::string(nmea_start));
                            }
                        }
                        else {
                            ESP_LOGI(uart->getTag().c_str(), "uart_read_bytes read_len=%d", read_len);
                        }
                    }
                    break;
                }

                case UART_DATA:
                {
                    break;
                }

                case UART_FIFO_OVF:
                    ESP_LOGW(uart->getTag().c_str(), "UART FIFO overflow");
                    uart_flush_input(uart->getUartNum());
                    ESP_ERROR_CHECK(uart_pattern_queue_reset(uart->getUartNum(), 50));
                    xQueueReset(uart->getUartQueue());
                    break;

                case UART_BUFFER_FULL:
                    ESP_LOGW(uart->getTag().c_str(), "UART ring buffer full");
                    uart_flush_input(uart->getUartNum());
                    ESP_ERROR_CHECK(uart_pattern_queue_reset(uart->getUartNum(), 50));
                    xQueueReset(uart->getUartQueue());
                    break;

                default:
                    break;
            }
        }
        // Yield to other tasks periodically
        taskYIELD();
    }
    vTaskDelete(NULL);
}

extern "C" void app_main(void)
{
    vTaskDelay(500 / portTICK_PERIOD_MS); // delay 0.5 seconds

    ESP_LOGI(tag.c_str(), "Basic LC76G GNSS receiver Example Program using GenericUart with rx_task, event queue and pattern detection");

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
        GenericUart* gnssUart = new GenericUart(
                     "LC76G GNSS UART",
                     uart_num,
                     &uart_config,
                     uart_tx_pin,
                     uart_rx_pin,
                     uart_buffer_size,
                     rx_task,
                     std::string("\n"));

        // send PAIR command cold start (using all available data)
        //ESP_ERROR_CHECK(gnssUart->writeString("$PAIR006*3C\r\n"));
        //vTaskDelay(250 / portTICK_PERIOD_MS); // delay 250 ms

        // send PAIR command hot start (using all available data)
        ESP_ERROR_CHECK(gnssUart->writeString("$PAIR004*3E\r\n"));
        vTaskDelay(250 / portTICK_PERIOD_MS); // delay 250 ms

        // send PAIR command to enable GAA records
        ESP_ERROR_CHECK(gnssUart->writeString("$PAIR062,0,1*3F\r\n"));
        vTaskDelay(100 / portTICK_PERIOD_MS); // delay 10 ms

        // send PAIR command to disable GLL records
        ESP_ERROR_CHECK(gnssUart->writeString("$PAIR062,1,0*3F\r\n"));
        vTaskDelay(100 / portTICK_PERIOD_MS); // delay 10 ms

        // send PAIR command to disable GSA records
        ESP_ERROR_CHECK(gnssUart->writeString("$PAIR062,2,0*3C\r\n"));
        vTaskDelay(100 / portTICK_PERIOD_MS); // delay 10 ms

        // send PAIR command to disable GSV records
        ESP_ERROR_CHECK(gnssUart->writeString("$PAIR062,3,0*3D\r\n"));
        vTaskDelay(100 / portTICK_PERIOD_MS); // delay 10 ms

        // send PAIR command to set 5Hz update rate
        ESP_ERROR_CHECK(gnssUart->writeString("$PAIR050,200*21\r\n"));
        vTaskDelay(100 / portTICK_PERIOD_MS); // delay 10 ms

        // alternative: send PAIR command to set 1Hz update rate
        //ESP_ERROR_CHECK(gnssUart->writeString("$PAIR050,1000*12\r\n"));
        //vTaskDelay(100 / portTICK_PERIOD_MS); // delay 10 ms
    }
}
