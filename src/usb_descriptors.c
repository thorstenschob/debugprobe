/*
 * The MIT License (MIT)
 *
 * Copyright (c) 2019 Ha Thach (tinyusb.org)
 * Copyright (c) 2021 Peter Lawrence
 * Copyright (c) 2022 Raspberry Pi Ltd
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

#include "tusb.h"
#include "get_serial.h"
#include "probe_config.h"
#include "pico/usb_reset.h"

//--------------------------------------------------------------------+
// Device Descriptors
//--------------------------------------------------------------------+
tusb_desc_device_t const desc_device =
{
    .bLength            = sizeof(tusb_desc_device_t),
    .bDescriptorType    = TUSB_DESC_DEVICE,
    .bcdUSB             = 0x0210, // USB Specification version 2.1, for BOS (always used: the Reset interface's MS OS 2.0 descriptor needs it)
    .bDeviceClass       = 0x00, // Each interface specifies its own
    .bDeviceSubClass    = 0x00, // Each interface specifies its own
    .bDeviceProtocol    = 0x00,
    .bMaxPacketSize0    = CFG_TUD_ENDPOINT0_SIZE,

    .idVendor           = 0x2E8A, // Pi
#if USB_DAP_ENABLE
    .idProduct          = 0x000c, // CMSIS-DAP Debug Probe
#else
    .idProduct          = 0x0015, // CDC-only profile (distinct PID for Windows re-enumeration)
#endif
    .bcdDevice          = 0x0231, // Version 02.31
    .iManufacturer      = 0x01,
    .iProduct           = 0x02,
    .iSerialNumber      = 0x03,
    .bNumConfigurations = 0x01
};

// Invoked when received GET DEVICE DESCRIPTOR
// Application return pointer to descriptor
uint8_t const * tud_descriptor_device_cb(void)
{
  return (uint8_t const *) &desc_device;
}

//--------------------------------------------------------------------+
// Configuration Descriptor
//--------------------------------------------------------------------+

enum
{
#if USB_DAP_ENABLE
  ITF_NUM_PROBE, // Old versions of Keil MDK only look at interface 0
#endif
  ITF_NUM_CDC_DUT_COM,
  ITF_NUM_CDC_DUT_DATA,
  ITF_NUM_CDC_I2C_COM,
  ITF_NUM_CDC_I2C_DATA,
  ITF_NUM_CDC_ATE_COM,
  ITF_NUM_CDC_ATE_DATA,
#if PROBE_RESET_INTERFACE_ENABLE
  ITF_NUM_RESET,
#endif
  ITF_NUM_TOTAL
};

#define CDC_DUT_NOTIFICATION_EP_NUM 0x81
#define CDC_DUT_DATA_OUT_EP_NUM 0x02
#define CDC_DUT_DATA_IN_EP_NUM 0x82
#define CDC_I2C_NOTIFICATION_EP_NUM 0x83
#define CDC_I2C_DATA_OUT_EP_NUM 0x04
#define CDC_I2C_DATA_IN_EP_NUM 0x84
#define CDC_ATE_NOTIFICATION_EP_NUM 0x85
#define CDC_ATE_DATA_OUT_EP_NUM 0x06
#define CDC_ATE_DATA_IN_EP_NUM 0x86

#if USB_DAP_ENABLE
#define DAP_OUT_EP_NUM 0x08
#define DAP_IN_EP_NUM 0x87

// CFG_TUD_HID is disabled for this build (see tusb_config.h): the DAP
// transport is always a Vendor (Bulk) interface, never HID.
#if (PROBE_DEBUG_PROTOCOL != PROTO_DAP_V2) && (PROBE_DEBUG_PROTOCOL != PROTO_OPENOCD_CUSTOM)
#error PROBE_DEBUG_PROTOCOL must be PROTO_DAP_V2 or PROTO_OPENOCD_CUSTOM (PROTO_DAP_V1/HID is not supported in the multi-CDC environment)
#endif
#define CONFIG_VENDOR_LEN TUD_VENDOR_DESC_LEN
#else
#define CONFIG_VENDOR_LEN 0
#endif

#if PROBE_RESET_INTERFACE_ENABLE
#define CONFIG_RESET_LEN TUD_RPI_RESET_DESC_LEN
#else
#define CONFIG_RESET_LEN 0
#endif

#define CONFIG_TOTAL_LEN  (TUD_CONFIG_DESC_LEN + (3 * TUD_CDC_DESC_LEN) + CONFIG_VENDOR_LEN + CONFIG_RESET_LEN)

uint8_t desc_configuration[] =
{
  TUD_CONFIG_DESCRIPTOR(1, ITF_NUM_TOTAL, 0, CONFIG_TOTAL_LEN, 0, 100),
#if USB_DAP_ENABLE
  // Interface 0
#if (PROBE_DEBUG_PROTOCOL == PROTO_DAP_V2)
  // Bulk (named interface)
  TUD_VENDOR_DESCRIPTOR(ITF_NUM_PROBE, 4, DAP_OUT_EP_NUM, DAP_IN_EP_NUM, 64),
#elif (PROBE_DEBUG_PROTOCOL == PROTO_OPENOCD_CUSTOM)
  // Bulk
  TUD_VENDOR_DESCRIPTOR(ITF_NUM_PROBE, 0, DAP_OUT_EP_NUM, DAP_IN_EP_NUM, 64),
#endif
#endif
  // DUT UART CDC bridge
  TUD_CDC_DESCRIPTOR(ITF_NUM_CDC_DUT_COM, 5, CDC_DUT_NOTIFICATION_EP_NUM, 64, CDC_DUT_DATA_OUT_EP_NUM, CDC_DUT_DATA_IN_EP_NUM, 64),
  // I2C bridge
  TUD_CDC_DESCRIPTOR(ITF_NUM_CDC_I2C_COM, 6, CDC_I2C_NOTIFICATION_EP_NUM, 64, CDC_I2C_DATA_OUT_EP_NUM, CDC_I2C_DATA_IN_EP_NUM, 64),
  // ATE UART CDC bridge
  TUD_CDC_DESCRIPTOR(ITF_NUM_CDC_ATE_COM, 7, CDC_ATE_NOTIFICATION_EP_NUM, 64, CDC_ATE_DATA_OUT_EP_NUM, CDC_ATE_DATA_IN_EP_NUM, 64),
#if PROBE_RESET_INTERFACE_ENABLE
  // Reset interface (see pico_usb_reset)
  TUD_RPI_RESET_DESCRIPTOR(ITF_NUM_RESET, 8),
#endif
};

// Invoked when received GET CONFIGURATION DESCRIPTOR
// Application return pointer to descriptor
// Descriptor contents must exist long enough for transfer to complete
uint8_t const * tud_descriptor_configuration_cb(uint8_t index)
{
  (void) index; // for multiple configurations
  return desc_configuration;
}

//--------------------------------------------------------------------+
// String Descriptors
//--------------------------------------------------------------------+

// array of pointer to string descriptors
char const* string_desc_arr [] =
{
  (const char[]) { 0x09, 0x04 }, // 0: is supported language is English (0x0409)
  "Raspberry Pi", // 1: Manufacturer
  PROBE_PRODUCT_STRING, // 2: Product
  usb_serial,     // 3: Serial, uses flash unique ID
  "CMSIS-DAP v2 Interface", // 4: Interface descriptor for Bulk (DAP) transport
  "CDC-ACM UART DUT", // 5: Interface descriptor for the DUT UART CDC bridge
  "CDC-ACM I2C Bridge", // 6: Interface descriptor for the I2C bridge
  "CDC-ACM UART ATE", // 7: Interface descriptor for the ATE UART CDC bridge
  "Reset", // 8: Interface descriptor for Reset
};

static uint16_t _desc_str[32];

// Invoked when received GET STRING DESCRIPTOR request
// Application return pointer to descriptor, whose contents must exist long enough for transfer to complete
uint16_t const* tud_descriptor_string_cb(uint8_t index, uint16_t langid)
{
  (void) langid;

  uint8_t chr_count;

  if ( index == 0)
  {
    memcpy(&_desc_str[1], string_desc_arr[0], 2);
    chr_count = 1;
  }else
  {
    // Convert ASCII string into UTF-16

    if ( !(index < sizeof(string_desc_arr)/sizeof(string_desc_arr[0])) ) return NULL;

    const char* str = string_desc_arr[index];

    // Cap at max char
    chr_count = strlen(str);
    if ( chr_count > 31 ) chr_count = 31;

    for(uint8_t i=0; i<chr_count; i++)
    {
      _desc_str[1+i] = str[i];
    }
  }

  // first byte is length (including header), second byte is string type
  _desc_str[0] = (TUSB_DESC_STRING << 8 ) | (2*chr_count + 2);

  return _desc_str;
}

/* [incoherent gibbering to make Windows happy] */

//--------------------------------------------------------------------+
// BOS Descriptor
//--------------------------------------------------------------------+

/* Microsoft OS 2.0 registry property descriptor
Per MS requirements https://msdn.microsoft.com/en-us/library/windows/hardware/hh450799(v=vs.85).aspx
device should create DeviceInterfaceGUIDs. It can be done by driver and
in case of real PnP solution device should expose MS "Microsoft OS 2.0
registry property descriptor". Such descriptor can insert any record
into Windows registry per device/configuration/interface. In our case it
will insert "DeviceInterfaceGUIDs" multistring property.


https://developers.google.com/web/fundamentals/native-hardware/build-for-webusb/
(Section Microsoft OS compatibility descriptors)
*/

// Only needed at all if something actually needs WinUSB auto-driver-install:
// the DAP Vendor interface, and/or the Reset interface (pico_usb_reset).
#define NEED_MS_OS_20 (USB_DAP_ENABLE || PROBE_RESET_INTERFACE_ENABLE)

#if NEED_MS_OS_20

#define MS_OS_FEATURE_DESC_LEN 0xA0
#if USB_DAP_ENABLE
#define MS_OS_PROBE_LEN MS_OS_FEATURE_DESC_LEN
#else
#define MS_OS_PROBE_LEN 0
#endif
#if PROBE_RESET_INTERFACE_ENABLE
#define MS_OS_RESET_LEN RPI_RESET_MS_OS_20_DESC_LEN
#else
#define MS_OS_RESET_LEN 0
#endif
#define MS_OS_20_DESC_LEN  (0x0A + 0x08 + MS_OS_PROBE_LEN + MS_OS_RESET_LEN)

#define BOS_TOTAL_LEN      (TUD_BOS_DESC_LEN + TUD_BOS_MICROSOFT_OS_DESC_LEN)

uint8_t const desc_bos[] =
{
  // total length, number of device caps
  TUD_BOS_DESCRIPTOR(BOS_TOTAL_LEN, 1),

  // Microsoft OS 2.0 descriptor
  TUD_BOS_MS_OS_20_DESCRIPTOR(MS_OS_20_DESC_LEN, 1)
};

uint8_t const desc_ms_os_20[] =
{
  // Set header: length, type, windows version, total length
  U16_TO_U8S_LE(0x000A), U16_TO_U8S_LE(MS_OS_20_SET_HEADER_DESCRIPTOR), U32_TO_U8S_LE(0x06030000), U16_TO_U8S_LE(MS_OS_20_DESC_LEN),

  // Configuration subset header: length, type, configuration index, reserved, configuration total length
  U16_TO_U8S_LE(0x0008), U16_TO_U8S_LE(MS_OS_20_SUBSET_HEADER_CONFIGURATION), 0, 0, U16_TO_U8S_LE(MS_OS_20_DESC_LEN-0x0A),

#if USB_DAP_ENABLE
  // Function Subset header: length, type, first interface, reserved, subset length
  U16_TO_U8S_LE(0x0008), U16_TO_U8S_LE(MS_OS_20_SUBSET_HEADER_FUNCTION), ITF_NUM_PROBE, 0, U16_TO_U8S_LE(MS_OS_FEATURE_DESC_LEN),

  // MS OS 2.0 Compatible ID descriptor: length, type, compatible ID, sub compatible ID
  U16_TO_U8S_LE(0x0014), U16_TO_U8S_LE(MS_OS_20_FEATURE_COMPATBLE_ID), 'W', 'I', 'N', 'U', 'S', 'B', 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, // sub-compatible

  // MS OS 2.0 Registry property descriptor: length, type
  U16_TO_U8S_LE(MS_OS_FEATURE_DESC_LEN-0x08-0x14), U16_TO_U8S_LE(MS_OS_20_FEATURE_REG_PROPERTY),
  U16_TO_U8S_LE(0x0007), U16_TO_U8S_LE(0x002A), // wPropertyDataType, wPropertyNameLength and PropertyName "DeviceInterfaceGUIDs\0" in UTF-16
  'D', 0x00, 'e', 0x00, 'v', 0x00, 'i', 0x00, 'c', 0x00, 'e', 0x00, 'I', 0x00, 'n', 0x00, 't', 0x00, 'e', 0x00,
  'r', 0x00, 'f', 0x00, 'a', 0x00, 'c', 0x00, 'e', 0x00, 'G', 0x00, 'U', 0x00, 'I', 0x00, 'D', 0x00, 's', 0x00, 0x00, 0x00,
  U16_TO_U8S_LE(0x0050), // wPropertyDataLength
  // bPropertyData "{CDB3B5AD-293B-4663-AA36-1AAE46463776}" as a UTF-16 string (b doesn't mean bytes)
  '{', 0x00, 'C', 0x00, 'D', 0x00, 'B', 0x00, '3', 0x00, 'B', 0x00, '5', 0x00, 'A', 0x00, 'D', 0x00, '-', 0x00,
  '2', 0x00, '9', 0x00, '3', 0x00, 'B', 0x00, '-', 0x00, '4', 0x00, '6', 0x00, '6', 0x00, '3', 0x00, '-', 0x00,
  'A', 0x00, 'A', 0x00, '3', 0x00, '6', 0x00, '-', 0x00, '1', 0x00, 'A', 0x00, 'A', 0x00, 'E', 0x00, '4', 0x00,
  '6', 0x00, '4', 0x00, '6', 0x00, '3', 0x00, '7', 0x00, '7', 0x00, '6', 0x00, '}', 0x00, 0x00, 0x00, 0x00, 0x00,
#endif

#if PROBE_RESET_INTERFACE_ENABLE
  RPI_RESET_MS_OS_20_DESCRIPTOR(ITF_NUM_RESET)
#endif
};

TU_VERIFY_STATIC(sizeof(desc_ms_os_20) == MS_OS_20_DESC_LEN, "Incorrect size");

uint8_t const * tud_descriptor_bos_cb(void)
{
  return desc_bos;
}

#endif // NEED_MS_OS_20
