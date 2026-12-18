// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      common.c
//      Purpose :   Common code
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdarg.h>
#include "common_module.h"
#include "common_module_local.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "esp_log.h"
#include "driver/i2c_master.h"
#include "driver/uart.h"

static COMUPDATEFUNCTION updateFunctions[MAX_UPDATE_FUNCS];                         // Update functions
static uint32_t updateFunctionCount = 0;
static i2c_master_bus_handle_t i2cBus = NULL;                                       // Created when first wanted.

/**
 * @brief      The ESP-IDF entry point : runs the application, in the main task (core 0).
 */
void app_main(void) {
    COMInitialise();
    MAINPROGRAM(0,NULL);                                                            // The board has no command line.
}

/**
 * @brief      Common initialise code.
 */
void COMInitialise(void) {
    static bool isInitialised = false;                                              // Only initialise once.
    if (isInitialised) return;
    isInitialised = true;
    updateFunctionCount = 0;                                                        // No defined update functions
    usb_serial_jtag_driver_config_t config = USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
    config.rx_buffer_size = 16384;config.tx_buffer_size = 8192;                     // Room for control.py's commands.
    usb_serial_jtag_driver_install(&config);                                        // Buffered USB Serial/JTAG : the log,
                                                                                    // and the control link.
    usb_serial_jtag_vfs_use_driver();
}

/**
 * @brief      This allows the runtime version to stop, when false it will exit.
 *             On the board, this is an infinite loop
 *
 * @return     true if running.
 */
bool COMAppRunning(void) {
    return true;                                                                    // So we are always running.
}

// *******************************************************************************************
//
//      The serial link (control.py) : the USB-C port the log uses. The log is turned off
//      while a program on the PC uses it, so the two don't mix.
//
// *******************************************************************************************

/**
 * @brief      Send a byte over the serial link, as it is (no CR added).
 */
void COMSerialWrite(uint8_t byte) {
    fflush(stdout);                                                                 // After anything logged before it.
    usb_serial_jtag_write_bytes(&byte,1,0);
}

/**
 * @brief      Send bytes over the serial link, waiting for room, but not more than a second
 *             (nothing may be reading them). They go in pieces : the driver takes no more
 *             than its buffer holds at once.
 */
void COMSerialWriteBlock(const uint8_t *data,int count) {
    fflush(stdout);
    uint32_t start = COMClock();
    while (count > 0 && COMClock() - start < 1000) {
        int sent = usb_serial_jtag_write_bytes(data,(count > 1024) ? 1024 : count,pdMS_TO_TICKS(20));
        if (sent > 0) { data += sent;count -= sent; }
    }
}

/**
 * @return     The next byte received on the serial link, or -1 if none has been.
 */
int COMSerialRead(void) {
    uint8_t byte;
    return (usb_serial_jtag_read_bytes(&byte,1,0) == 1) ? byte : -1;
}

static bool loggingOn = true;
static vprintf_like_t espLogger = NULL;

static int _NoLog(const char *format,va_list args) {
    return 0;
}

/**
 * @brief      Turn the log (LOG() and ESP-IDF's own) on or off.
 */
void COMSetLogging(bool on) {
    if (on == loggingOn) return;
    loggingOn = on;
    if (on) {
        esp_log_set_vprintf(espLogger);
    } else {
        fflush(stdout);
        espLogger = esp_log_set_vprintf(_NoLog);
    }
}

// *******************************************************************************************
//
//      The UART : UART0, on the UEXT connector (pin 3 TXD GPIO37, pin 4 RXD GPIO38,
//      3.3V levels), 115200 baud, 8 bits, no parity, one stop bit. Installed the first time
//      it is used. The log is not on it : that is on the USB-C port.
//
// *******************************************************************************************

static bool uartReady = false;

/**
 * @brief      Install the UART driver, if it has not been.
 *
 * @return     true if the UART can be used.
 */
static bool _COMUartStart(void) {
    if (uartReady) return true;
    uart_config_t config = {
        .baud_rate = SERIAL_BAUD_RATE,.data_bits = UART_DATA_8_BITS,.parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,.flow_ctrl = UART_HW_FLOWCTRL_DISABLE,.source_clk = UART_SCLK_DEFAULT
    };
    if (uart_driver_install(SERIAL_UART,SERIAL_BUFFER,SERIAL_BUFFER,0,NULL,0) != ESP_OK) return false;
    uart_param_config(SERIAL_UART,&config);
    uart_set_pin(SERIAL_UART,SERIAL_TXD_GPIO,SERIAL_RXD_GPIO,UART_PIN_NO_CHANGE,UART_PIN_NO_CHANGE);
    uartReady = true;
    return true;
}

/**
 * @brief      Send a byte over the serial link (UEXT), as it is. If there is no room for
 *             it, it is lost.
 *
 * @param[in]  byte  The byte.
 */
bool COMUartWrite(uint8_t byte) {
    if (!_COMUartStart()) return true;                                              // (Lost, as on an open wire.)
    return uart_write_bytes(SERIAL_UART,&byte,1) == 1;
}

/**
 * @return     The next byte received on the serial link (UEXT), or -1 if none has been.
 */
int COMUartRead(void) {
    if (!_COMUartStart()) return -1;
    uint8_t byte;
    return (uart_read_bytes(SERIAL_UART,&byte,1,0) == 1) ? byte : -1;
}

/**
 * @brief      Print string on debug log.
 *
 * @param      format     Format string
 * @param[in]  <unnamed>  Data for format string.
 */
void COMPrint(char *format,...) {
    char buf[128];
    va_list args;
    va_start(args, format);
    vsnprintf(buf, 128, format, args);
    COMWrite(buf);COMWrite("\n");
    va_end(args);
}

/**
 * @brief      Write a string to the log.
 *
 * @param      s     string to write.
 */
void COMWrite(char *s) {
    if (!loggingOn) return;
    printf("%s",s);
    fflush(stdout);
}

/**
 * @brief      Report an error
 *
 * @param      msg       Error message
 * @param[in]  line      Line number
 * @param      fileName  Source file
 */
void COMError(char *msg,int line,char *fileName) {
    COMPrint("[ERROR] %s (%s:%d)",msg,fileName,line);
}

/**
 * @brief      Return the system clock
 *
 * @return     Elapsed time in milliseconds
 */
uint32_t COMClock(void) {
    return (uint32_t)(esp_timer_get_time() / 1000);
}

/**
 * @brief      Get elapsed time since start, in microseconds
 *
 * @return     time in 1MHz ticks
 */
uint64_t COMClockMicroseconds(void) {
    return (uint64_t)esp_timer_get_time();
}

/**
 * @brief      Delay for a given time period, updating in the background.
 *
 * @param[in]  ms    The milliseconds
 */
void COMWait(uint32_t ms) {
    uint32_t endTime = COMClock() + ms;
    while (COMClock() < endTime && COMAppRunning()) {
        COMUpdate();
    }
}

/**
 * @brief      Register an update function
 *
 * @param[in]  updateFunc  Update function to register
 */
void COMAddUpdateFunction(COMUPDATEFUNCTION updateFunc) {
    if (updateFunctionCount < MAX_UPDATE_FUNCS) {
        updateFunctions[updateFunctionCount++] = updateFunc;
    }
}

/**
 * @brief      Update all registered updateable modules.
 */
void COMUpdate(void) {
    for (int i = 0;i < updateFunctionCount;i++) {
        (*updateFunctions[i])();
    }
}

/**
 * @brief      Get an approximation of the amount of free system memory.
 *
 * @return     Free internal (on chip) memory in bytes.
 */
uint32_t COMGetFreeSystemMemory(void) {
    return heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
}

/**
 * @brief      Get Platform Name
 *
 * @return     Platform Name
 */
char *COMPlatformName(void) {
    return "ESP32-P4";
}

/**
 * @brief      Get the board's I2C bus, creating it the first time.
 *
 * @return     The bus, an i2c_master_bus_handle_t.
 */
void *COMGetI2CBus(void) {
    if (i2cBus == NULL) {
        i2c_master_bus_config_t config = {
            .clk_source = I2C_CLK_SRC_DEFAULT,
            .i2c_port = I2C_PORT,
            .sda_io_num = I2C_SDA_GPIO,
            .scl_io_num = I2C_SCL_GPIO,
            .flags.enable_internal_pullup = true,
        };
        if (i2c_new_master_bus(&config,&i2cBus) != ESP_OK) ERROR("I2C bus");
    }
    return i2cBus;
}
