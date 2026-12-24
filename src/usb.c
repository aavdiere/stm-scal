#include "usb.h"
#include "analog.h"
#include "eeprom.h"
#include "led.h"
#include "status.h"
#include "switch.h"

#include <libopencm3/stm32/st_usbfs.h>
#include <libopencm3/usb/usbd.h>

/* Placeholder IDs (pid.codes test VID/PID, for private testing only).
 * Replace them with the IDs your host software expects, see README.md */
#define USB_VID (0x1209)
#define USB_PID (0x0001)

#define EP_BULK_IN (0x81)
#define EP_BULK_OUT (0x01)
#define EP_BULK_SIZE (64)

/* Vendor requests used by the VNA */
#define VENDOR_REQ_STATE (1)        /* OUT: set state, IN: get state */
#define VENDOR_REQ_SET_LENGTH (2)   /* Bytes to send on the bulk IN endpoint */
#define VENDOR_REQ_WRITE_LENGTH (3) /* Bytes that follow on the bulk OUT endpoint */
#define VENDOR_REQ_SET_ADDRESS (4)
#define VENDOR_REQ_ERASE_SECTOR (5)
#define VENDOR_REQ_FIRMWARE_REV (0x10)
#define VENDOR_REQ_LED (0x11)
#define VENDOR_REQ_TEMP_HUMIDITY (0x12)
/* SCal specific, not used by the VNA software */
#define VENDOR_REQ_SCAL_VDIFF (0x40)

/* wValue selectors for VENDOR_REQ_LED */
#define LED_SEL_RGB (1)
#define LED_SEL_BLINK (2)

#define FIRMWARE_REV_SIZE (26)

static const struct usb_device_descriptor device_desc = {
    .bLength            = USB_DT_DEVICE_SIZE,
    .bDescriptorType    = USB_DT_DEVICE,
    .bcdUSB             = 0x0200,
    .bDeviceClass       = 0,
    .bDeviceSubClass    = 0,
    .bDeviceProtocol    = 0,
    .bMaxPacketSize0    = 64,
    .idVendor           = USB_VID,
    .idProduct          = USB_PID,
    .bcdDevice          = 0x0000,
    .iManufacturer      = 1,
    .iProduct           = 2,
    .iSerialNumber      = 3,
    .bNumConfigurations = 1,
};

static const struct usb_endpoint_descriptor endpoints[] = {
    {
        .bLength          = USB_DT_ENDPOINT_SIZE,
        .bDescriptorType  = USB_DT_ENDPOINT,
        .bEndpointAddress = EP_BULK_IN,
        .bmAttributes     = USB_ENDPOINT_ATTR_BULK,
        .wMaxPacketSize   = EP_BULK_SIZE,
        .bInterval        = 0,
    },
    {
        .bLength          = USB_DT_ENDPOINT_SIZE,
        .bDescriptorType  = USB_DT_ENDPOINT,
        .bEndpointAddress = EP_BULK_OUT,
        .bmAttributes     = USB_ENDPOINT_ATTR_BULK,
        .wMaxPacketSize   = EP_BULK_SIZE,
        .bInterval        = 0,
    },
};

static const struct usb_interface_descriptor iface = {
    .bLength            = USB_DT_INTERFACE_SIZE,
    .bDescriptorType    = USB_DT_INTERFACE,
    .bInterfaceNumber   = 0,
    .bAlternateSetting  = 0,
    .bNumEndpoints      = 2,
    .bInterfaceClass    = 0,
    .bInterfaceSubClass = 0,
    .bInterfaceProtocol = 0,
    .iInterface         = 0,
    .endpoint           = endpoints,
};

static const struct usb_interface interfaces[] = {
    {
        .num_altsetting = 1,
        .altsetting     = &iface,
    },
};

static const struct usb_config_descriptor config_desc = {
    .bLength             = USB_DT_CONFIGURATION_SIZE,
    .bDescriptorType     = USB_DT_CONFIGURATION,
    .wTotalLength        = 0,
    .bNumInterfaces      = 1,
    .bConfigurationValue = 1,
    .iConfiguration      = 0,
    .bmAttributes        = USB_CONFIG_ATTR_DEFAULT | USB_CONFIG_ATTR_SELF_POWERED,
    .bMaxPower           = 250, /* 500 mA */
    .interface           = interfaces,
};

static const char *usb_strings[] = {
    "Achim Technologies, Uninc.",
    "SCal Module",
    "S/N AV42069",
};

static usbd_device *usbd_dev;
static uint8_t      usbd_control_buffer[128];

/* Transfer state, set by the vendor requests and consumed by the bulk
 * endpoints. The address is shared by reads and writes and auto-increments. */
static uint32_t read_address    = 0;
static uint16_t read_remaining  = 0;
static uint16_t write_remaining = 0;
/* Length of the packet sitting in the EP1 IN buffer, 0 if none */
static uint16_t in_pending = 0;

static uint8_t in_packet[EP_BULK_SIZE];

uint32_t usb_get_config(void) {
    return switch_get();
}

/* Drop a packet that is still waiting in the EP1 IN buffer, so a new
 * address/length from the host is not answered with stale data */
static void bulk_in_abort(void) {
    const uint8_t ep = EP_BULK_IN & 0x7f;

    if ((*USB_EP_REG(ep) & USB_EP_TX_STAT) == USB_EP_TX_STAT_VALID) {
        USB_SET_EP_TX_STAT(ep, USB_EP_TX_STAT_NAK);
    }

    if (*USB_EP_REG(ep) & USB_EP_TX_CTR) {
        /* The packet went out, swallow its completion so it does not trigger
         * another send. NAK again in case the toggle raced the hardware. */
        USB_CLR_EP_TX_CTR(ep);
        USB_SET_EP_TX_STAT(ep, USB_EP_TX_STAT_NAK);
    } else {
        /* Undo the dropped packet, the host never saw it */
        read_address -= in_pending;
        read_remaining += in_pending;
    }
    in_pending = 0;
}

/* Queue the next packet of the current read, if any is left */
static void bulk_in_send(void) {
    if (read_remaining == 0) {
        return;
    }

    uint16_t len = read_remaining < EP_BULK_SIZE ? read_remaining : EP_BULK_SIZE;
    eeprom_read(read_address, in_packet, len);

    if (usbd_ep_write_packet(usbd_dev, EP_BULK_IN, in_packet, len) == len) {
        read_address += len;
        read_remaining -= len;
        in_pending = len;
    }
}

static void bulk_in_cb(usbd_device *dev, uint8_t ep) {
    (void)dev;
    (void)ep;

    in_pending = 0;
    bulk_in_send();
}

static void bulk_out_cb(usbd_device *dev, uint8_t ep) {
    uint8_t  buf[EP_BULK_SIZE];
    uint16_t len = usbd_ep_read_packet(dev, ep, buf, sizeof(buf));

    /* Only data announced by VENDOR_REQ_WRITE_LENGTH is accepted */
    if (len > write_remaining) {
        len = write_remaining;
    }

    /* The host erased the target sectors with VENDOR_REQ_ERASE_SECTOR. The
     * endpoint NAKs further packets until this callback returns. */
    if (!eeprom_write(read_address, buf, len)) {
        /* Make the host's bulk write fail instead of silently losing data */
        write_remaining = 0;
        usbd_ep_stall_set(dev, EP_BULK_OUT, 1);
        return;
    }

    read_address += len;
    write_remaining -= len;
}

static void put_be_float(uint8_t *dst, float value) {
    union {
        float    f;
        uint32_t u;
    } v = {.f = value};

    dst[0] = (uint8_t)(v.u >> 24);
    dst[1] = (uint8_t)(v.u >> 16);
    dst[2] = (uint8_t)(v.u >> 8);
    dst[3] = (uint8_t)v.u;
}

/* Answer an IN request with len bytes already placed in *buf, never more
 * than the host asked for */
static enum usbd_request_return_codes reply(uint16_t *len, uint16_t size) {
    if (size < *len) {
        *len = size;
    }
    return USBD_REQ_HANDLED;
}

static enum usbd_request_return_codes vendor_request_in(struct usb_setup_data *req,
                                                        uint8_t               *buf,
                                                        uint16_t              *len) {
    switch (req->bRequest) {
        case VENDOR_REQ_STATE:
            buf[0] = switch_get();
            buf[1] = 0;
            return reply(len, 2);

        case VENDOR_REQ_FIRMWARE_REV:
            /* TODO: real revision fields */
            for (uint16_t i = 0; i < FIRMWARE_REV_SIZE; i++) {
                buf[i] = 0;
            }
            buf[1] = '0';
            buf[2] = '1';
            buf[3] = '0';
            buf[4] = '0';
            return reply(len, FIRMWARE_REV_SIZE);

        case VENDOR_REQ_LED:
            if (req->wValue == LED_SEL_RGB) {
                if (!led_get_rgb(req->wIndex, buf)) {
                    return USBD_REQ_NOTSUPP;
                }
                return reply(len, 3);
            }
            if (req->wValue == LED_SEL_BLINK) {
                bool     enabled;
                uint16_t period_ms;
                if (!led_get_blink(req->wIndex, &enabled, &period_ms)) {
                    return USBD_REQ_NOTSUPP;
                }
                buf[0] = enabled;
                buf[1] = (uint8_t)period_ms;
                buf[2] = (uint8_t)(period_ms >> 8);
                return reply(len, 3);
            }
            return USBD_REQ_NOTSUPP;

        case VENDOR_REQ_TEMP_HUMIDITY:
            /* TODO: humidity sensor */
            put_be_float(&buf[0], analog_read_temperature());
            put_be_float(&buf[4], 40.0f);
            return reply(len, 8);

        case VENDOR_REQ_SCAL_VDIFF: {
            struct analog_vdiff vdiff;
            analog_read_vdiff(&vdiff);
            buf[0] = (uint8_t)vdiff.raw;
            buf[1] = (uint8_t)(vdiff.raw >> 8);
            buf[2] = (uint8_t)vdiff.mv;
            buf[3] = (uint8_t)(vdiff.mv >> 8);
            buf[4] = (uint8_t)vdiff.vdda_mv;
            buf[5] = (uint8_t)(vdiff.vdda_mv >> 8);
            return reply(len, 6);
        }

        default:
            return USBD_REQ_NOTSUPP;
    }
}

/* Start sending once the status stage of the vendor request is done */
static void vendor_request_complete(usbd_device *dev, struct usb_setup_data *req) {
    (void)dev;
    (void)req;

    bulk_in_send();
}

static enum usbd_request_return_codes vendor_request(usbd_device                    *dev,
                                                     struct usb_setup_data          *req,
                                                     uint8_t                       **buf,
                                                     uint16_t                       *len,
                                                     usbd_control_complete_callback *complete) {
    (void)dev;

    if (req->bmRequestType & USB_REQ_TYPE_IN) {
        return vendor_request_in(req, *buf, len);
    }

    switch (req->bRequest) {
        case VENDOR_REQ_STATE: {
            /* The state comes either in the data stage (little endian) or in wValue */
            uint32_t state = 0;
            if (*len > 0) {
                for (uint16_t i = 0; i < *len && i < sizeof(state); i++) {
                    state |= (uint32_t)(*buf)[i] << (8 * i);
                }
            } else {
                state = req->wValue;
            }
            if (state > SWITCH_STATE_MAX) {
                return USBD_REQ_NOTSUPP;
            }
            switch_set((uint8_t)state);

            /* Hold off the status stage so the host only sweeps once the RF
             * path has settled. The SysTick keeps running meanwhile. */
            const uint32_t start = ticks;
            while ((uint32_t)(ticks - start) <= SWITCH_SETTLE_MS) {
            }
            return USBD_REQ_HANDLED;
        }

        case VENDOR_REQ_SET_LENGTH:
            bulk_in_abort();
            write_remaining = 0;
            read_remaining  = req->wValue;
            *complete       = vendor_request_complete;
            return USBD_REQ_HANDLED;

        case VENDOR_REQ_SET_ADDRESS:
            bulk_in_abort();
            write_remaining = 0;
            read_address    = ((uint32_t)req->wValue << 16) | req->wIndex;
            *complete       = vendor_request_complete;
            return USBD_REQ_HANDLED;

        case VENDOR_REQ_WRITE_LENGTH:
            bulk_in_abort();
            read_remaining  = 0;
            write_remaining = req->wValue;
            return USBD_REQ_HANDLED;

        case VENDOR_REQ_ERASE_SECTOR:
            /* Blocks until the erase is done, so the status stage only
             * completes once the sector is blank */
            if (!eeprom_erase_sector(req->wValue & 0xff)) {
                return USBD_REQ_NOTSUPP;
            }
            return USBD_REQ_HANDLED;

        case VENDOR_REQ_LED:
            if (*len < 3) {
                return USBD_REQ_NOTSUPP;
            }
            status_release_leds();
            if (req->wValue == LED_SEL_RGB) {
                if (!led_set_rgb(req->wIndex, (*buf)[0], (*buf)[1], (*buf)[2])) {
                    return USBD_REQ_NOTSUPP;
                }
                return USBD_REQ_HANDLED;
            }
            if (req->wValue == LED_SEL_BLINK) {
                const uint16_t period_ms = (uint16_t)((*buf)[1] | ((*buf)[2] << 8));
                if (!led_set_blink(req->wIndex, (*buf)[0] != 0, period_ms)) {
                    return USBD_REQ_NOTSUPP;
                }
                return USBD_REQ_HANDLED;
            }
            return USBD_REQ_NOTSUPP;

        default:
            return USBD_REQ_NOTSUPP;
    }
}

static void set_config_cb(usbd_device *dev, uint16_t wValue) {
    (void)wValue;

    read_address    = 0;
    read_remaining  = 0;
    write_remaining = 0;
    in_pending      = 0;

    usbd_ep_setup(dev, EP_BULK_IN, USB_ENDPOINT_ATTR_BULK, EP_BULK_SIZE, bulk_in_cb);
    usbd_ep_setup(dev, EP_BULK_OUT, USB_ENDPOINT_ATTR_BULK, EP_BULK_SIZE, bulk_out_cb);

    usbd_register_control_callback(dev, USB_REQ_TYPE_VENDOR, USB_REQ_TYPE_TYPE, vendor_request);
}

void usb_setup(void) {
    /* USB FS on PA11 (DM) and PA12 (DP), connected as soon as the peripheral
     * is enabled, no AF setup needed. Internal DP pull-up. */
    usbd_dev = usbd_init(&st_usbfs_v2_usb_driver,
                         &device_desc,
                         &config_desc,
                         usb_strings,
                         sizeof(usb_strings) / sizeof(usb_strings[0]),
                         usbd_control_buffer,
                         sizeof(usbd_control_buffer));

    usbd_register_set_config_callback(usbd_dev, set_config_cb);
}

void usb_poll(void) {
    usbd_poll(usbd_dev);
}
