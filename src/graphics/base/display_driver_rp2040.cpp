// display_driver_rp2040.cpp
//
// RP2040 transport for the GP1247AI driver.
//
// SPI: a tiny PIO program (TX-only, mode 3, LSB-first) fed by DMA. PIO is used
// instead of the hardware SPI block because the board's CLK/DIO pins (GP12/GP10)
// aren't a valid SCK/TX pair for SPI0/SPI1; PIO works on any pins. CS is a plain
// GPIO framed around each transfer.
//
// Sender: runs on core 1 (arduino-pico's setup1/loop1), which is otherwise idle,
// so it can simply spin waiting for the INT (vsync) interrupt.
#if defined(ARDUINO_ARCH_RP2040)

#include <Arduino.h>
#include "display_driver.h"
#include "hardware/dma.h"
#include "hardware/gpio.h"
#include "hardware/clocks.h"

#define VFD_SPI_HZ  (4 * 1000 * 1000)   // panel max 4.167 MHz

// PIO SPI, CPOL=1 / CPHA=1 (SCK output is inverted at the pad, so side 0 = idle
// high). 4 PIO cycles per bit: data changes on the falling edge, the panel samples
// on the rising edge. Autopull 8 bits, OSR shifts right -> LSB first.
//   0: out x, 1     side 0       ; stall here when empty (SCK idles high)
//   1: mov pins, x  side 1 [1]   ; drive data, SCK falling
//   2: nop          side 0       ; SCK rising -> panel samples
static const uint16_t kVfdSpiProgram[] = { 0x6021, 0xb101, 0xa042 };

uint8_t* DisplayDriver::halAllocDma(size_t bytes) {
    return (uint8_t*)malloc(bytes);   // any SRAM is DMA-capable on RP2040
}

void DisplayDriver::halInitSpi() {
    pinMode(PIN_VFD_CS, OUTPUT);
    digitalWrite(PIN_VFD_CS, HIGH);

    pio_program_t prog = {};
    prog.instructions = kVfdSpiProgram;
    prog.length = sizeof(kVfdSpiProgram) / sizeof(kVfdSpiProgram[0]);
    prog.origin = -1;

    pio_ = pio0;
    int sm = pio_claim_unused_sm(pio_, false);
    if (sm < 0 || !pio_can_add_program(pio_, &prog)) {
        pio_ = pio1;
        sm = pio_claim_unused_sm(pio_, true);
    }
    sm_ = (uint)sm;
    uint offset = pio_add_program(pio_, &prog);

    pio_sm_config c = pio_get_default_sm_config();
    sm_config_set_wrap(&c, offset, offset + prog.length - 1);
    sm_config_set_sideset(&c, 1, false, false);
    sm_config_set_sideset_pins(&c, PIN_VFD_CLK);
    sm_config_set_out_pins(&c, PIN_VFD_DIO, 1);
    sm_config_set_out_shift(&c, true, true, 8);   // shift right (LSB first), autopull 8
    sm_config_set_fifo_join(&c, PIO_FIFO_JOIN_TX);
    sm_config_set_clkdiv(&c, (float)clock_get_hz(clk_sys) / (4.0f * VFD_SPI_HZ));

    const uint32_t pinMask = (1u << PIN_VFD_CLK) | (1u << PIN_VFD_DIO);
    pio_sm_set_pins_with_mask(pio_, sm_, 0, pinMask);
    pio_sm_set_pindirs_with_mask(pio_, sm_, pinMask, pinMask);
    pio_gpio_init(pio_, PIN_VFD_CLK);
    pio_gpio_init(pio_, PIN_VFD_DIO);
    gpio_set_outover(PIN_VFD_CLK, GPIO_OVERRIDE_INVERT);   // CPOL=1

    pio_sm_init(pio_, sm_, offset, &c);
    pio_sm_set_enabled(pio_, sm_, true);

    // Byte-wide DMA into the TX FIFO (a byte write is replicated across the word,
    // and with right-shift + 8-bit autopull only the low byte is shifted out).
    dmaChan_ = dma_claim_unused_channel(true);
    dma_channel_config dc = dma_channel_get_default_config(dmaChan_);
    channel_config_set_transfer_data_size(&dc, DMA_SIZE_8);
    channel_config_set_read_increment(&dc, true);
    channel_config_set_write_increment(&dc, false);
    channel_config_set_dreq(&dc, pio_get_dreq(pio_, sm_, true));
    dma_channel_configure(dmaChan_, &dc, &pio_->txf[sm_], nullptr, 0, false);
}

// Block until the state machine has shifted out every queued bit (it is stalled
// on an empty FIFO, i.e. parked at `out` with SCK idle high).
static void waitPioIdle(PIO pio, uint sm) {
    const uint32_t mask = 1u << (PIO_FDEBUG_TXSTALL_LSB + sm);
    pio->fdebug = mask;
    while (!(pio->fdebug & mask)) tight_loop_contents();
}

void DisplayDriver::sendCmd(const uint8_t* bytes, size_t len) {
    gpio_put(PIN_VFD_CS, 0);
    busy_wait_us_32(1);                          // tCS-CLK
    for (size_t i = 0; i < len; i++) pio_sm_put_blocking(pio_, sm_, bytes[i]);
    waitPioIdle(pio_, sm_);
    busy_wait_us_32(1);                          // tCLK-CS
    gpio_put(PIN_VFD_CS, 1);
}

void DisplayDriver::halQueueData(const uint8_t* bytes, size_t len) {
    gpio_put(PIN_VFD_CS, 0);
    busy_wait_us_32(1);
    dma_channel_transfer_from_buffer_now(dmaChan_, bytes, len);
}

void DisplayDriver::halWaitData() {
    dma_channel_wait_for_finish_blocking(dmaChan_);
    waitPioIdle(pio_, sm_);
    busy_wait_us_32(1);
    gpio_put(PIN_VFD_CS, 1);
}

void DisplayDriver::halWaitVsync(uint32_t timeoutMs) {
    const uint32_t t0 = time_us_32();
    while (!vsyncFlag_ && (time_us_32() - t0) < timeoutMs * 1000u) tight_loop_contents();
    vsyncFlag_ = false;
}

void DisplayDriver::halLockFrame()   { critical_section_enter_blocking(&frameLock_); }
void DisplayDriver::halUnlockFrame() { critical_section_exit(&frameLock_); }

void VFD_FAST_FUNC DisplayDriver::intIsr() {
    DisplayDriver& self = getInstance();
    self.intCount_++;
    self.vsyncFlag_ = true;
}

void DisplayDriver::halStart() {
    critical_section_init(&frameLock_);
    senderStart_ = true;   // core 1 picks this up in loop1()
}

// Runs on core 1. The INT handler is attached from here so the GPIO IRQ is
// serviced by core 1, keeping vsync latency independent of core 0's work.
void runVfdSenderOnCore1() {
    DisplayDriver& d = DisplayDriver::getInstance();
    if (!d.senderStart_) return;
    pinMode(PIN_VFD_INT, INPUT_PULLDOWN);       // INT is HIGH-active, idle low
    attachInterrupt(digitalPinToInterrupt(PIN_VFD_INT), DisplayDriver::intIsr, RISING);
    d.senderTask();                              // never returns
}

// arduino-pico starts core 1 only when setup1/loop1 are defined.
void setup1() {}
void loop1() { runVfdSenderOnCore1(); }

#endif // ARDUINO_ARCH_RP2040
