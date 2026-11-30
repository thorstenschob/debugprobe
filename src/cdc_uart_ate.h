/*
 * The MIT License (MIT)
 *
 * Copyright (c) 2021 Raspberry Pi (Trading) Ltd.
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

#ifndef CDC_UART_ATE_H
#define CDC_UART_ATE_H

#include <stdbool.h>
#include <stdint.h>

#include "FreeRTOS.h"
#include "task.h"
#include "tusb.h"

void cdc_uart_ate_thread(void *ptr);
void cdc_uart_ate_init(void);
bool cdc_uart_ate_task(void);

// Per-port handlers for the shared tud_cdc_*_cb() dispatchers in main.c
// (the global TinyUSB callbacks are weak and cannot be defined once per
// CDC-UART bridge file, since all bridges share the same CDC class driver).
void cdc_uart_ate_line_coding_cb(cdc_line_coding_t const *line_coding);
void cdc_uart_ate_line_state_cb(bool dtr, bool rts);
void cdc_uart_ate_send_break_cb(uint16_t wValue);

extern TaskHandle_t uart_ate_taskhandle;

#endif
