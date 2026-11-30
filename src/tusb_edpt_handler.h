/**
 * Copyright (c) 2023 Raspberry Pi (Trading) Ltd.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef TUSB_EDPT_HANDLER_H
#define TUSB_EDPT_HANDLER_H

#include "tusb.h"

#include "device/usbd_pvt.h"
#include "DAP_config.h"

#include "pico/usb_reset.h"

#define DAP_INTERFACE_SUBCLASS 0x00
#define DAP_INTERFACE_PROTOCOL 0x00

typedef struct {
	uint8_t data[DAP_PACKET_COUNT][DAP_PACKET_SIZE];
	uint16_t data_len[DAP_PACKET_COUNT];
	volatile uint32_t wptr;
	volatile uint32_t rptr;
	volatile bool wasEmpty;
	volatile bool wasFull;
} buffer_t;

extern TaskHandle_t dap_taskhandle, tud_taskhandle;

/* Main DAP loop */
void dap_thread(void *ptr);

/* Endpoint Handling */
void dap_edpt_init(void);
bool dap_edpt_deinit(void);
void dap_edpt_reset(uint8_t __unused rhport);
uint16_t dap_edpt_open(uint8_t __unused rhport, tusb_desc_interface_t const *itf_desc, uint16_t max_len);
bool dap_edpt_control_xfer_cb(uint8_t __unused rhport, uint8_t stage,  tusb_control_request_t const *request);
bool dap_edpt_xfer_cb(uint8_t __unused rhport, uint8_t ep_addr, xfer_result_t result, uint32_t xferred_bytes);

/* Helper Functions */
bool buffer_full(buffer_t *buffer);
bool buffer_empty(buffer_t *buffer);

// Registered with TinyUSB via usbd_app_driver_get_cb() in main.c (not there -
// that function must be unconditional, compiled regardless of
// USB_DAP_ENABLE). Defined here (header-static, like pico_usb_reset's own
// usb_reset_interface_driver) rather than in tusb_edpt_handler.c, since a
// plain `extern` struct *value* from another translation unit is not a
// compile-time constant and cannot be used in main.c's driver array
// initializer; a header-local literal of function pointers is.
static usbd_class_driver_t const _dap_edpt_driver =
{
		.init = dap_edpt_init,
		.deinit = dap_edpt_deinit,
		.reset = dap_edpt_reset,
		.open = dap_edpt_open,
		.control_xfer_cb = dap_edpt_control_xfer_cb,
		.xfer_cb = dap_edpt_xfer_cb,
		.sof = NULL,
#if CFG_TUSB_DEBUG >= 2
		.name = "DAP ENDPOINT"
#endif
};

#endif
