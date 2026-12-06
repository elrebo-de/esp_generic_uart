# GenericUart component

This repository contains an ESP-IDF component for UART communications. It runs on
any ESP32 processor and is built using the ESP-IDF build system in version 5.5.0+.

The component is implemented as C++ class `GenericUart`.

## Connecting the component and Usage

You need to include ```generic_uart.hpp```.

In your program you have to set the configuration for the UART and create an instance of class `GenericUart`.

This snippet shows how to use the GenericUart class to read the NMEA records from a GNSS positioning system. 

It uses method `writeString()` to set the configuration of the GNSS receiver and method `readString()` to read the NMEA records from the GNSS receiver.

See example 02.uart_without_event_queue for details.

```C++
extern "C" void app_main(void)
{
    vTaskDelay(500 / portTICK_PERIOD_MS); // delay 0.5 seconds

    ESP_LOGI(tag.c_str(), "Basic LC76G GNSS receiver Example Program using GenericUart without rx_task and event queue");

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

    bsp_i2c_init();
    bsp_display_start();

    // M5ATOM LITE
    // const int uart_tx_pin = 26;
    // const int uart_rx_pin = 32;

    {
        ESP_LOGI(tag.c_str(), "GenericUart without rx_task");

        GenericUart gnssUart(
                     "LC76G GNSS UART",
                     uart_num,
                     &uart_config,
                     uart_tx_pin,
                     uart_rx_pin,
                     uart_buffer_size);

        std::string command;
        esp_err_t ret;
        // send PAIR command cold start
        command = "$PAIR006*3C\r\n";
        ret = gnssUart.writeString(command);
        ESP_LOGI(tag.c_str(), "Pair-Command: %s ret: %s", command.c_str(), esp_err_to_name(ret));
        vTaskDelay(10 / portTICK_PERIOD_MS); // delay 10 ms

        // send PAIR command to set 1Hz update rate
        command = "$PAIR050,1000*12\r\n";
        ret = gnssUart.writeString(command);
        ESP_LOGI(tag.c_str(), "Pair-Command: %s ret: %s", command.c_str(), esp_err_to_name(ret));
        vTaskDelay(10 / portTICK_PERIOD_MS); // delay 10 ms

        // check for data with a timeout of 500 ms for 5 minutes
        for(int i =0; i < 600; i++) {
            std::string data = gnssUart.readString(500); // read received data
            ESP_LOGI(tag.c_str(), "Received Data (%i): \n%s", i, data.c_str());
        }
    }
}
...
```

In the example method `readString` is called repeatedly to read the NMEA data.
If no data is available after the rx_timeout of 500 ms, the function returns an empty string.

Example 01.gnss_example uses the same approach, but interprets the $GNGAA $GNRMC and $GNVTG records.

There is another possibility to use `GenericUart`. You can listen to the UART event queue. This approach is shown in example 03.uart_with_event_queue.

The receive task, which listens to the event queue is completely hidden from the user.

You have to supply a readCb callback function that will be called whenever a timeout after a receive operation occurs.

This callback function is given to class `GenericUart` in the constructor.

Code for `readCb` function:

```C++
void readCb(std::string stringBuffer)
{
    ESP_LOGI(tag.c_str(), "Buffer(length=%i): \n%s", stringBuffer.length(), stringBuffer.c_str());
}
```
Code snippet from app_main:

```C++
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
```

There is a third possibility to use `GenericUart`. Here you are using pattern detection to interpret the stream of received data even before a timeout occurs. By looking for '\n' you can separate the records in the data stream. Now your readCb callback function is called for each single record. This approach is shown in example 04.uart_with_event_queue_and_pattern_detection.

Again, the receive task, which listens to the event queue is completely hidden from the user.

You only have to supply a readCb callback function that will be called whenever the pattern is detected during the receive operation.

This callback function is given to class `GenericUart` in the constructor.

Code for `readCb` function is nearly the same as above, but now we can be more specific:

```C++
void readCb(std::string stringBuffer)
{
    // remove line end characters
    std::string sentence = stringBuffer.substr(0, stringBuffer.find_first_of("\r\n"));
    //  print NMEA sentences to LOG
    ESP_LOGI(tag.c_str(), "Buffer(length=%i): %s", stringBuffer.length(), sentence.c_str());
}
```
Code snippet from app_main:

```C++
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
```

The component is tested on ESP-IDF versions 5.5.5 and 6.1.

# License

This component is provided under the Apache 2.0 license.
