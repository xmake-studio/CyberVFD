// display_driver_esp32.cpp
//
// ESP32 transport for the GP1247AI driver: hardware SPI master (LSB-first, mode 3,
// DMA), a FreeRTOS sender task woken by the INT (vsync) GPIO interrupt.
#if defined(ESP32)

#include "display_driver.h"
#include "driver/gpio.h"
#include "esp_heap_caps.h"
#include "esp_err.h"
#include "freertos/task.h"

#define LCD_HOST    SPI2_HOST

uint8_t* DisplayDriver::halAllocDma(size_t bytes) {
    return (uint8_t*)heap_caps_malloc(bytes, MALLOC_CAP_DMA);
}

void DisplayDriver::halInitSpi() {
    spi_bus_config_t buscfg = {};
    buscfg.mosi_io_num = PIN_VFD_DIO;
    buscfg.miso_io_num = -1;
    buscfg.sclk_io_num = PIN_VFD_CLK;
    buscfg.quadwp_io_num = -1;
    buscfg.quadhd_io_num = -1;
    buscfg.max_transfer_sz = GRAM_DATA_BYTES + 16;

    spi_device_interface_config_t devcfg = {};
    devcfg.mode = 3;                              // CPOL=1, CPHA=1 (as in the u8g2 driver)
    devcfg.clock_speed_hz = 4 * 1000 * 1000;     // max 4.167 MHz
    devcfg.spics_io_num = PIN_VFD_CS;
    devcfg.queue_size = 3;
    devcfg.flags = SPI_DEVICE_BIT_LSBFIRST;      // panel is LSB-first
    devcfg.cs_ena_pretrans = 1;                  // satisfy tCS-CLK (240ns @ 4MHz = 1 cyc)
    devcfg.cs_ena_posttrans = 1;                 // satisfy tCLK-CS

    ESP_ERROR_CHECK(spi_bus_initialize(LCD_HOST, &buscfg, SPI_DMA_CH_AUTO));
    ESP_ERROR_CHECK(spi_bus_add_device(LCD_HOST, &devcfg, &spi_));
}

void DisplayDriver::sendCmd(const uint8_t* bytes, size_t len) {
    spi_transaction_t t = {};
    t.length = len * 8;
    t.tx_buffer = bytes;
    ESP_ERROR_CHECK(spi_device_polling_transmit(spi_, &t));
}

void DisplayDriver::halQueueData(const uint8_t* bytes, size_t len) {
    dataTr_.length = len * 8;
    dataTr_.tx_buffer = bytes;
    spi_device_queue_trans(spi_, &dataTr_, portMAX_DELAY);
}

void DisplayDriver::halWaitData() {
    spi_transaction_t* r;
    spi_device_get_trans_result(spi_, &r, portMAX_DELAY);
}

void DisplayDriver::halWaitVsync(uint32_t timeoutMs) {
    xSemaphoreTake(frameSem_, pdMS_TO_TICKS(timeoutMs));
}

void DisplayDriver::halLockFrame()   { portENTER_CRITICAL(&frameMux_); }
void DisplayDriver::halUnlockFrame() { portEXIT_CRITICAL(&frameMux_); }

void IRAM_ATTR DisplayDriver::intIsr(void* arg) {
    DisplayDriver* self = (DisplayDriver*)arg;
    self->intCount_++;
    BaseType_t hpw = pdFALSE;
    xSemaphoreGiveFromISR(self->frameSem_, &hpw);
    if (hpw) portYIELD_FROM_ISR();
}

void DisplayDriver::senderTaskEntry(void* arg) {
    ((DisplayDriver*)arg)->senderTask();
}

void DisplayDriver::halStart() {
    frameSem_ = xSemaphoreCreateBinary();

    // High priority so the page flip happens with minimal, consistent latency
    // right at each INT (vsync). Safe now that SPI is interrupt-based (the task
    // blocks in spi_device_transmit instead of busy-waiting), so it yields the
    // CPU during transfers and cannot starve the rest of the system.
    xTaskCreatePinnedToCore(senderTaskEntry, "vfd_send", 4096, this,
                            18, nullptr, 0);

    gpio_config_t io = {};
    io.pin_bit_mask = (1ULL << PIN_VFD_INT);
    io.mode = GPIO_MODE_INPUT;
    io.pull_down_en = GPIO_PULLDOWN_ENABLE;      // INT is HIGH-active, idle low
    io.intr_type = GPIO_INTR_POSEDGE;            // pulse at start of each frame (scan to G1)
    gpio_config(&io);

    gpio_install_isr_service(0);
    gpio_isr_handler_add((gpio_num_t)PIN_VFD_INT, intIsr, this);
}

#endif // ESP32
