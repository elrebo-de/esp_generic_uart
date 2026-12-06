/*
 * generic_uart.cpp
 *
 *  Created on: 11.08.2026
 *      Author: christophoberle
 */

#include "generic_uart.hpp"
#include "esp_log.h"

#include "esp_idf_version.h"
#include "driver/gpio.h"

extern "C" void rx_task_for_read_until_timeout(void *arg);
extern "C" void rx_task_for_pattern_detection(void *arg);

GenericUart::GenericUart( std::string tag,
                          uart_port_t uart_num,
                          uart_config_t *uart_config,
                          int uart_tx_pin,
                          int uart_rx_pin,
                          uint32_t uart_buffer_size
                        ) : tag(tag),
                            uart_num(uart_num),
                            uart_buffer_size(uart_buffer_size),
                            uart_config(uart_config),
                            uart_tx_pin(uart_tx_pin),
                            uart_rx_pin(uart_rx_pin),
                            rx_task(NULL),
                            pattern(""),
                            readCb(NULL),
                            rx_task_handle(NULL),
                            uart_initialized(false),
                            data(NULL) {
    ESP_LOGI(this->tag.c_str(), "constructor without rx_task and without pattern detection");
    //ESP_LOGI(this->tag.c_str(), "UART_HW_FIFO_LEN(%i): %i", uart_num, UART_HW_FIFO_LEN(uart_num));
    this->uart_initialized = this->initialize();
}

GenericUart::GenericUart( std::string tag,
                          uart_port_t uart_num,
                          uart_config_t *uart_config,
                          int uart_tx_pin,
                          int uart_rx_pin,
                          uint32_t uart_buffer_size,
                          std::function<void(std::string)> readCb
                        ) : tag(tag),
                            uart_num(uart_num),
                            uart_buffer_size(uart_buffer_size),
                            uart_config(uart_config),
                            uart_tx_pin(uart_tx_pin),
                            uart_rx_pin(uart_rx_pin),
                            rx_task(NULL),
                            pattern(""),
                            readCb(std::move(readCb)),
                            rx_task_handle(NULL),
                            uart_initialized(false),
                            data(NULL) {
    ESP_LOGI(this->tag.c_str(), "constructor with readCb, internal rx_task and without pattern detection");
    //ESP_LOGI(this->tag.c_str(), "UART_HW_FIFO_LEN(%i): %i", uart_num, UART_HW_FIFO_LEN(uart_num));
    this->uart_initialized = this->initialize();
}

GenericUart::GenericUart( std::string tag,
                          uart_port_t uart_num,
                          uart_config_t *uart_config,
                          int uart_tx_pin,
                          int uart_rx_pin,
                          uint32_t uart_buffer_size,
                          std::function<void(std::string)> readCb,
                          std::string pattern
                        ) : tag(tag),
                            uart_num(uart_num),
                            uart_buffer_size(uart_buffer_size),
                            uart_config(uart_config),
                            uart_tx_pin(uart_tx_pin),
                            uart_rx_pin(uart_rx_pin),
                            rx_task(NULL),
                            pattern(pattern),
                            readCb(std::move(readCb)),
                            rx_task_handle(NULL),
                            uart_initialized(false),
                            data(NULL) {

    ESP_LOGI(this->tag.c_str(), "constructor with readCb, internal rx_task_for_pattern_detection and pattern detection");
    //ESP_LOGI(this->tag.c_str(), "UART_HW_FIFO_LEN(%i): %i", uart_num, UART_HW_FIFO_LEN(uart_num));
    this->uart_initialized = this->initialize();
}

bool GenericUart::initialize() {
    esp_err_t ret;

    // initialization of data buffer
    if(!this->data) {
        this->data = (uint8_t *)malloc(this->uart_buffer_size);
        if(!this->data) {
            ESP_LOGE(this->tag.c_str(), "Failed to allocate RX buffer");
            return false;
        }
    }

    // Install UART driver
    if(this->rx_task || this->readCb) {
        // if an rx_task function is defined, then install driver with an event queue
        ret = uart_driver_install(this->uart_num, this->uart_buffer_size * 2, this->uart_buffer_size * 2, 20, &this->uart_queue, 0 /*ESP_INTR_FLAG_IRAM*/);
    }
    else {
        // if no rx_task function is defined, then install driver without an event queue
        ret = uart_driver_install(this->uart_num, this->uart_buffer_size * 2, this->uart_buffer_size * 2, 0, NULL, 0);
    }

    if (ret != ESP_OK) {
        ESP_LOGE(tag.c_str(), "Failed to install UART driver");
        return false;
    }

    // Configure UART parameters
    ret = uart_param_config(this->uart_num, this->uart_config);
    if (ret != ESP_OK) {
        ESP_LOGE(tag.c_str(), "Failed to configure UART parameters");
        uart_driver_delete(this->uart_num);
        return false;
    }

    // Set UART pins(TX, RX, RTS, CTS, DTR, DSR)
    #if ESP_IDF_VERSION_MAJOR == 6
        ret = uart_set_pin(this->uart_num, this->uart_tx_pin, this->uart_rx_pin, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    #elif ESP_IDF_VERSION_MAJOR < 6
        ret = uart_set_pin(this->uart_num, this->uart_tx_pin, this->uart_rx_pin, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    #endif
    if (ret != ESP_OK) {
        ESP_LOGE(tag.c_str(), "Failed to set UART pins");
        uart_driver_delete(this->uart_num);
        return false;
    }

    // configure rx_timeout, so that UART_DATA event is triggered after every byte stream,
    // even when FIFO buffer is full
    // this feature does not work with pattern detection
    if(this->pattern.length() == 0) uart_set_always_rx_timeout(this->uart_num, true);

    // Create RX task, if function given
    if(rx_task != NULL) {
        ESP_LOGI(tag.c_str(), "Starting RX task...");
        xTaskCreate(rx_task, "uart_rx_task", 4096, (void *) this, 10, &this->rx_task_handle);
    }
    else if(this->readCb != NULL && this->pattern.length() == 0) {
        ESP_LOGI(tag.c_str(), "Starting RX task for read until timeout ...");
        xTaskCreate(rx_task_for_read_until_timeout, "uart_rx_task_for_read_until_timeout", 4096, (void *) this, 10, &this->rx_task_handle);
    }
    else if(this->readCb != NULL && this->pattern.length() > 0) {
        ESP_LOGI(tag.c_str(), "Starting RX task for pattern detection ...");
        xTaskCreate(rx_task_for_pattern_detection, "uart_rx_task_for_pattern_detection", 4096, (void *) this, 10, &this->rx_task_handle);
        // activate pattern detection
        ESP_ERROR_CHECK(uart_enable_pattern_det_baud_intr(this->uart_num, *pattern.c_str(), pattern.length(), 9, 0, 0));
        // stores up to 50 found pattern positions in an internal queue
        ESP_ERROR_CHECK(uart_pattern_queue_reset(this->uart_num, 50));
    }

    return true;
}

GenericUart::~GenericUart() {
    if (!this->uart_initialized) {
        return;
    }

    // Delete RX task
    if (rx_task_handle) {
        vTaskDelete(rx_task_handle);
        rx_task_handle = NULL;
    }

    // Delete UART driver
    uart_driver_delete(this->uart_num);

    if(this->data) {
        free(this->data);
    }
    // fix for "tx_pin is not usable, maybe used by others" when constructor is called after destructor for the second time
    gpio_reset_pin((gpio_num_t)this->uart_tx_pin);

    this->uart_initialized = false;

    ESP_LOGI(tag.c_str(), "deleted");
    return;
}

uart_port_t GenericUart::getUartNum() {
	return this->uart_num;
}

QueueHandle_t GenericUart::getUartQueue() {
	return this->uart_queue;
}

uint32_t GenericUart::getUartBufferSize() {
	return this->uart_buffer_size;
}

std::string GenericUart::getTag() {
	return this->tag;
}

uint8_t* GenericUart::getData() {
    return this->data;
}

std::function<void(std::string)> GenericUart::getReadCb() {
    return this->readCb;
}

std::string GenericUart::readString(int timeoutMs) {
    if (!this->uart_initialized) {
        ESP_LOGE(this->tag.c_str(), "invalid state for readString: uart_initialized == false");
        return std::string("");
    }

    int len = uart_read_bytes(this->uart_num, this->data, this->uart_buffer_size - 1, timeoutMs / portTICK_PERIOD_MS);
    if(len >= 0) {
        this->data[len] = '\0';
    }
    else {
        this->data[0] = '\0';
    }
    return std::string((char *)this->data);
}

esp_err_t GenericUart::writeString(std::string command) {
    if (!this->uart_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    if (command.length() == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    // Send command
    int len = uart_write_bytes(this->uart_num, command.c_str(), command.length());
    if (len < 0) {
        ESP_LOGE(tag.c_str(), "Failed to write command: %s", command.c_str());
        return ESP_FAIL;
    }

    ESP_LOGI(tag.c_str(), "Command written: %s", command.c_str());
    return ESP_OK;
}

extern "C" void rx_task_for_read_until_timeout(void *arg)
{
    GenericUart* uart = (GenericUart *) arg;
    uart_event_t event;

    if (uart->getData() == NULL) {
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
                case UART_DATA:
                {
                    if(event.timeout_flag) {
                        // call readCb with received data
                        if(uart->getReadCb()) uart->getReadCb()(uart->readString(100));
                    }
                    break;
                }

                case UART_FIFO_OVF:
                    ESP_LOGW(uart->getTag().c_str(), "UART FIFO overflow");
                    uart_flush_input(uart->getUartNum());
                    xQueueReset(uart->getUartQueue());
                    break;

                case UART_BUFFER_FULL:
                    ESP_LOGW(uart->getTag().c_str(), "UART ring buffer full");
                    uart_flush_input(uart->getUartNum());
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

extern "C" void rx_task_for_pattern_detection(void *arg)
{
    GenericUart* uart = (GenericUart *) arg;
    uart_event_t event;

    if (uart->getData() == NULL) {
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
                            ESP_LOGW(uart->getTag().c_str(), "record too long (%d Bytes) for uart_buffer_size, it is discarded", pos + 1);
                            uart_flush_input(uart->getUartNum());
                            ESP_ERROR_CHECK(uart_pattern_queue_reset(uart->getUartNum(), 50));
                            break;
                        }

                        uint8_t* data = uart->getData();
                        int read_len = uart_read_bytes(uart->getUartNum(), data, pos + 1, pdMS_TO_TICKS(100));
                        if (read_len >= 0) {
                            data[read_len] = '\0';
                            char *nmea_start = strchr((char *)data, '$');
                            if (nmea_start != NULL) {
                                if(uart->getReadCb()) uart->getReadCb()(std::string(nmea_start));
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



