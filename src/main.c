/*
 * The MIT License (MIT)
 *
 * Copyright (c) 2021 Raspberry Pi (Trading) Ltd.
 * Copyright (c) 2021 Peter Lawrence
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 *
 */

#include "FreeRTOS.h"
#include "task.h"

#include <pico/stdlib.h>
#include <stdio.h>
#include <string.h>

#if PICO_SDK_VERSION_MAJOR >= 2
#include "bsp/board_api.h"
#else
#include "bsp/board.h"
#endif
#include "tusb.h"

#include "probe_config.h"
#include "probe.h"
#include "cdc_uart_dut.h"
#include "cdc_uart_ate.h"
#include "i2c_bridge.h"
#include "get_serial.h"
#include "device/usbd_pvt.h"
#include "pico/usb_reset.h"
#if USB_DAP_ENABLE
#include "tusb_edpt_handler.h"
#include "DAP.h"
#endif
#include "hardware/structs/usb.h"

// UART0 for the ATE-side CDC bridge (cdc_uart_ate)
// UART1 for the DUT-side CDC bridge (cdc_uart_dut)

#if USB_DAP_ENABLE
// DAP command/response buffers, sized to the DAP packet size (CFG_TUD_HID
// is disabled in this build - see tusb_config.h - so CFG_TUD_HID_EP_BUFSIZE
// is not available here).
static uint8_t TxDataBuffer[DAP_PACKET_SIZE];
static uint8_t RxDataBuffer[DAP_PACKET_SIZE];
#endif

#define THREADED 1

#define UART_DUT_TASK_PRIO (tskIDLE_PRIORITY + 3)
#define UART_ATE_TASK_PRIO (tskIDLE_PRIORITY + 3)
#define I2C_TASK_PRIO      (tskIDLE_PRIORITY + 2)
#define TUD_TASK_PRIO      (tskIDLE_PRIORITY + 2)
#define DAP_TASK_PRIO      (tskIDLE_PRIORITY + 1)

TaskHandle_t dap_taskhandle, tud_taskhandle, mon_taskhandle;
// uart_dut_taskhandle / uart_ate_taskhandle are defined in cdc_uart_dut.c /
// cdc_uart_ate.c respectively (declared extern via their headers above).
extern TaskHandle_t i2c_taskhandle; // defined in i2c_bridge.c

static int was_configured;

void dev_mon(void *ptr)
{
    uint32_t sof[3];
    int i = 0;
    TickType_t wake;
    wake = xTaskGetTickCount();
    do {
        /* ~5 SOF events per tick */
        xTaskDelayUntil(&wake, 100);
        if (tud_connected() && !tud_suspended()) {
            sof[i++] = usb_hw->sof_rd & USB_SOF_RD_BITS;
            i = i % 3;
        } else {
            for (i = 0; i < 3; i++)
                sof[i] = 0;
        }
        if ((sof[0] | sof[1] | sof[2]) != 0) {
            if ((sof[0] == sof[1]) && (sof[1] == sof[2])) {
                probe_info("Watchdog timeout! Resetting USBD\n");
                /* uh oh, signal disconnect (implicitly resets the controller) */
                tud_deinit(0);
                /* Make sure the port got the message */
                xTaskDelayUntil(&wake, 1);
                tud_init(0);
            }
        }
    } while (1);
}

void tud_event_hook_cb(uint8_t rhport, uint32_t eventid, bool in_isr)
{
  (void) rhport;
  (void) eventid;
  BaseType_t blah;
  if (in_isr) {
    xTaskNotifyFromISR(tud_taskhandle, 0, 0, &blah);
  } else {
    xTaskNotify(tud_taskhandle, 0, 0);
  }
}

void tud_unmount_cb(void);

void usb_thread(void *ptr)
{
  uint32_t cmd;
#ifdef PROBE_USB_CONNECTED_LED
    gpio_init(PROBE_USB_CONNECTED_LED);
    gpio_set_dir(PROBE_USB_CONNECTED_LED, GPIO_OUT);
#endif
    TickType_t wake;
    wake = xTaskGetTickCount();
    do {
#ifdef PROBE_TUSB_HW_Trigger
        gpio_put(PROBE_TUSB_HW_Trigger, 1);
#endif
        tud_task();
#ifdef PROBE_TUSB_HW_Trigger
        gpio_put(PROBE_TUSB_HW_Trigger, 0);
#endif
#ifdef PROBE_USB_CONNECTED_LED
        if (!gpio_get(PROBE_USB_CONNECTED_LED) && tud_ready())
            gpio_put(PROBE_USB_CONNECTED_LED, 1);
        else
            gpio_put(PROBE_USB_CONNECTED_LED, 0);
#endif
        // implied bus-reset detection
        if (!tud_connected() && was_configured)
            tud_unmount_cb();

        // If suspended or disconnected, unconditional delay for 1ms (20 ticks)
        if (tud_suspended() || !tud_connected())
            xTaskDelayUntil(&wake, 20);
        // Go to sleep if nothing to do
        else if (!tud_task_event_ready())
          xTaskNotifyWait(0, 0xFFFFFFFFu, &cmd, 1);

    } while (1);
}

// Workaround API change in 0.13
#if (TUSB_VERSION_MAJOR == 0) && (TUSB_VERSION_MINOR <= 12)
#define tud_vendor_flush(x) ((void)0)
#endif

int main(void) {
    // Declare pins in binary information
    bi_decl_config();

    board_init();
#ifdef PROBE_TUSB_HW_Trigger
    gpio_init(PROBE_TUSB_HW_Trigger);
    gpio_set_dir(PROBE_TUSB_HW_Trigger, GPIO_OUT);
#endif
    usb_serial_init();
    cdc_uart_dut_init();
    cdc_uart_ate_init();
    i2c_bridge_init();
    tusb_init();
    stdio_uart_init();

#if USB_DAP_ENABLE
    DAP_Setup();
#endif

    probe_info("Welcome to debugprobe!\n");

    if (THREADED) {
        xTaskCreate(usb_thread, "TUD", configMINIMAL_STACK_SIZE, NULL, TUD_TASK_PRIO, &tud_taskhandle);
#if (configNUMBER_OF_CORES > 1)
        vTaskCoreAffinitySet(tud_taskhandle, (1 << 0));
#endif
#if PICO_RP2040
        xTaskCreate(dev_mon, "WDOG", configMINIMAL_STACK_SIZE, NULL, TUD_TASK_PRIO, &mon_taskhandle);
#if (configNUMBER_OF_CORES > 1)
        vTaskCoreAffinitySet(mon_taskhandle, (1 << 0));
#endif
#endif
        vTaskStartScheduler();
    }

    while (!THREADED) {
        tud_task();
        cdc_uart_dut_task();
        cdc_uart_ate_task();
        i2c_bridge_task();

#if USB_DAP_ENABLE && (PROBE_DEBUG_PROTOCOL == PROTO_DAP_V2)
        if (tud_vendor_available()) {
            uint32_t resp_len;
            tud_vendor_read(RxDataBuffer, sizeof(RxDataBuffer));
            resp_len = DAP_ProcessCommand(RxDataBuffer, TxDataBuffer);
            tud_vendor_write(TxDataBuffer, resp_len);
        }
#endif
    }

    return 0;
}

// Note: this build always disables CFG_TUD_HID (see tusb_config.h) since the
// DAP transport is the Vendor/Bulk interface (PROTO_DAP_V2), not HID
// (PROTO_DAP_V1) - so no tud_hid_*_report_cb() definitions are needed here.

// tud_vendor_control_xfer_cb() is unconditional (not gated on USB_DAP_ENABLE):
// TinyUSB's usbd.c routes ALL vendor-type control requests here directly,
// independent of CFG_TUD_VENDOR/whether a Vendor interface exists. Windows'
// MS OS 2.0 "get descriptor set" request (bRequest=1, wIndex=7) is such a
// request, and must be served here whenever our BOS descriptor advertises
// MS OS 2.0 support (USB_DAP_ENABLE and/or PROBE_RESET_INTERFACE_ENABLE -
// see usb_descriptors.c's NEED_MS_OS_20). Advertising it without serving it
// here stalls the request and breaks Windows' whole enumeration of the
// device. desc_ms_os_20 only exists in usb_descriptors.c under that same
// condition, so the reference here must be gated identically.
#if USB_DAP_ENABLE || PROBE_RESET_INTERFACE_ENABLE
extern uint8_t const desc_ms_os_20[];
#endif

bool tud_vendor_control_xfer_cb(uint8_t rhport, uint8_t stage, tusb_control_request_t const * request)
{
  // nothing to with DATA & ACK stage
  if (stage != CONTROL_STAGE_SETUP) return true;

  switch (request->bmRequestType_bit.type)
  {
    case TUSB_REQ_TYPE_VENDOR:
      switch (request->bRequest)
      {
        case 1:
#if USB_DAP_ENABLE || PROBE_RESET_INTERFACE_ENABLE
          if ( request->wIndex == 7 )
          {
            // Get Microsoft OS 2.0 compatible descriptor
            uint16_t total_len;
            memcpy(&total_len, desc_ms_os_20+8, 2);

            return tud_control_xfer(rhport, request, (void*) desc_ms_os_20, total_len);
          }else
          {
            return false;
          }
#else
          return false;
#endif

        default: break;
      }
    break;
    default: break;
  }

  // stall unknown request
  return false;
}

// --- Application class driver registration -----------------------------
//
// usbd_app_driver_get_cb() registers TinyUSB "application" class drivers -
// i.e. drivers for interfaces not covered by a built-in CFG_TUD_* class.
// This must be unconditional (not gated on USB_DAP_ENABLE): the Reset
// interface (usb_reset_interface_driver, for pico_usb_reset), when present,
// is present regardless of USB_DAP_ENABLE (see usb_descriptors.c), so it
// must always be claimed here if PROBE_RESET_INTERFACE_ENABLE, or TinyUSB's
// process_set_config() fails to find a driver for it and the whole device
// fails SET_CONFIGURATION (confirmed on real hardware: USB_DAP_ENABLE=OFF
// builds were not recognized by Windows at all before this fix, because
// this registration used to live in tusb_edpt_handler.c, which is only
// compiled when USB_DAP_ENABLE is ON). _dap_edpt_driver (claims the DAP
// Vendor interface) is only added when that interface actually exists.
//
// PROBE_RESET_INTERFACE_ENABLE independently toggles the Reset interface
// (pico_usb_reset) - added as a diagnostic/isolation knob while tracking
// down a real-hardware-only USB enumeration failure specific to the
// USB_DAP_ENABLE=ON + Reset-interface-present combination; see
// AI_AGENT_INFO.md "Known limitations" for the investigation.

#if USB_DAP_ENABLE && PROBE_RESET_INTERFACE_ENABLE
static usbd_class_driver_t const _app_drivers[] = {
  _dap_edpt_driver,
  usb_reset_interface_driver,
};
#elif USB_DAP_ENABLE && !PROBE_RESET_INTERFACE_ENABLE
static usbd_class_driver_t const _app_drivers[] = {
  _dap_edpt_driver,
};
#elif !USB_DAP_ENABLE && PROBE_RESET_INTERFACE_ENABLE
static usbd_class_driver_t const _app_drivers[] = {
  usb_reset_interface_driver,
};
#endif

#if USB_DAP_ENABLE || PROBE_RESET_INTERFACE_ENABLE
usbd_class_driver_t const *usbd_app_driver_get_cb(uint8_t *driver_count)
{
  *driver_count = sizeof(_app_drivers) / sizeof(_app_drivers[0]);
  return _app_drivers;
}
#endif

// --- CDC callback dispatchers -----------------------------------------
//
// TinyUSB's tud_cdc_line_coding_cb()/tud_cdc_line_state_cb()/
// tud_cdc_send_break_cb() are global (one weak symbol each, taking the CDC
// interface number as a parameter), not per-port callbacks. With three CDC
// bridges sharing the same CDC class driver, only one definition can exist;
// dispatch by itf to the per-port handlers in cdc_uart_dut.c/cdc_uart_ate.c.
// CDC_I2C (the I2C bridge) has no UART line settings and needs no handler.

void tud_cdc_line_coding_cb(uint8_t itf, cdc_line_coding_t const* line_coding)
{
  if (itf == CDC_UART_DUT)
    cdc_uart_dut_line_coding_cb(line_coding);
  else if (itf == CDC_UART_ATE)
    cdc_uart_ate_line_coding_cb(line_coding);
}

void tud_cdc_line_state_cb(uint8_t itf, bool dtr, bool rts)
{
  if (itf == CDC_UART_DUT)
    cdc_uart_dut_line_state_cb(dtr, rts);
  else if (itf == CDC_UART_ATE)
    cdc_uart_ate_line_state_cb(dtr, rts);
}

void tud_cdc_send_break_cb(uint8_t itf, uint16_t wValue)
{
  if (itf == CDC_UART_DUT)
    cdc_uart_dut_send_break_cb(wValue);
  else if (itf == CDC_UART_ATE)
    cdc_uart_ate_send_break_cb(wValue);
}

void tud_suspend_cb(bool remote_wakeup_en)
{
  probe_info("Suspended\n");
  /* Were we actually configured? If not, threads don't exist */
  if (was_configured) {
    vTaskSuspend(uart_dut_taskhandle);
    vTaskSuspend(uart_ate_taskhandle);
    vTaskSuspend(i2c_taskhandle);
#if USB_DAP_ENABLE
    vTaskSuspend(dap_taskhandle);
#endif
  }
  /* slow down clk_sys for power saving ? */
}

void tud_resume_cb(void)
{
  probe_info("Resumed\n");
  if (was_configured) {
    vTaskResume(uart_dut_taskhandle);
    vTaskResume(uart_ate_taskhandle);
    vTaskResume(i2c_taskhandle);
#if USB_DAP_ENABLE
    vTaskResume(dap_taskhandle);
#endif
  }
}

void tud_unmount_cb(void)
{
  probe_info("Disconnected/reset\n");
  vTaskSuspend(uart_dut_taskhandle);
  vTaskSuspend(uart_ate_taskhandle);
  vTaskSuspend(i2c_taskhandle);
  vTaskDelete(uart_dut_taskhandle);
  vTaskDelete(uart_ate_taskhandle);
  vTaskDelete(i2c_taskhandle);
#if USB_DAP_ENABLE
  vTaskSuspend(dap_taskhandle);
  vTaskDelete(dap_taskhandle);
#endif
  was_configured = 0;
}

void tud_mount_cb(void)
{
  probe_info("Connected, Configured: %d\n", !!was_configured);
  if (!was_configured) {
    /* UART bridges need to preempt USB as if we don't, characters get lost */
    xTaskCreate(cdc_uart_dut_thread, "UART_DUT", configMINIMAL_STACK_SIZE, NULL, UART_DUT_TASK_PRIO, &uart_dut_taskhandle);
    xTaskCreate(cdc_uart_ate_thread, "UART_ATE", configMINIMAL_STACK_SIZE, NULL, UART_ATE_TASK_PRIO, &uart_ate_taskhandle);
    xTaskCreate(i2c_bridge_thread, "I2C", configMINIMAL_STACK_SIZE, NULL, I2C_TASK_PRIO, &i2c_taskhandle);
#if USB_DAP_ENABLE
    /* Lowest priority thread is debug - need to shuffle buffers before we can toggle swd... */
    xTaskCreate(dap_thread, "DAP", configMINIMAL_STACK_SIZE, NULL, DAP_TASK_PRIO, &dap_taskhandle);
#endif
#if(configNUMBER_OF_CORES > 1)
#if USB_DAP_ENABLE
    vTaskCoreAffinitySet(dap_taskhandle, (1 << 1));
#endif
    vTaskCoreAffinitySet(uart_dut_taskhandle, (1 << 0));
    vTaskCoreAffinitySet(uart_ate_taskhandle, (1 << 0));
    vTaskCoreAffinitySet(i2c_taskhandle, (1 << 0));
#endif
    was_configured = 1;
  }
}

void vApplicationTickHook (void)
{
};

void vApplicationStackOverflowHook(TaskHandle_t Task, char *pcTaskName)
{
  panic("stack overflow (not the helpful kind) for %s\n", *pcTaskName);
}

void vApplicationMallocFailedHook(void)
{
  panic("Malloc Failed\n");
};
