#include "tusb_option.h"
#if (CFG_TUH_ENABLED)

#include <cstring>

#include "USBHost/HostDriver/BluetoothDongle/tuh_btd.h"

namespace {

constexpr uint16_t MAX_PKT = 64;    //Full speed max packet size

struct Dongle
{
    uint8_t  dev_addr{0};           //0 = free
    uint8_t  itf_num{0};
    uint8_t  ep_evt{0};             //interrupt IN: HCI events
    uint8_t  ep_acl_in{0};          //bulk IN: ACL
    uint8_t  ep_acl_out{0};         //bulk OUT: ACL
    uint16_t evt_size{0};
    uint16_t acl_in_size{0};
    uint16_t acl_out_size{0};
    bool     mounted{false};
    bool     rx_enabled{false};
    bool     evt_queued{false};
    bool     acl_queued{false};
    bool     cmd_busy{false};       //command accepted, not yet completed
    bool     cmd_submitted{false};  //control transfer is on the wire
    bool     acl_busy{false};
    bool     acl_zlp_pending{false};
    uint16_t cmd_len{0};
    uint16_t evt_len{0};            //bytes assembled so far
    uint16_t acl_len{0};
    uint8_t  halt_ep{0};            //IN endpoint waiting for CLEAR_FEATURE(ENDPOINT_HALT)
    bool     halt_submitted{false};
};

Dongle dongle_;
tuh_btd_callbacks_t cb_{};
void (*on_mount_)(void) = nullptr;
void (*on_unmount_)(void) = nullptr;

CFG_TUH_MEM_SECTION CFG_TUH_MEM_ALIGN uint8_t evt_pkt_[MAX_PKT];
CFG_TUH_MEM_SECTION CFG_TUH_MEM_ALIGN uint8_t acl_pkt_[MAX_PKT];
CFG_TUH_MEM_SECTION CFG_TUH_MEM_ALIGN uint8_t cmd_buf_[TUH_BTD_CMD_MAX];
CFG_TUH_MEM_SECTION CFG_TUH_MEM_ALIGN uint8_t acl_out_buf_[TUH_BTD_ACL_MAX];
CFG_TUH_MEM_SECTION CFG_TUH_MEM_ALIGN tusb_control_request_t cmd_req_;
CFG_TUH_MEM_SECTION CFG_TUH_MEM_ALIGN tusb_control_request_t halt_req_;

//Reassembly buffers; packets are handed to BTstack with PRE_BUFFER spare bytes in front
uint8_t evt_asm_[TUH_BTD_PRE_BUFFER + TUH_BTD_EVT_MAX];
uint8_t acl_asm_[TUH_BTD_PRE_BUFFER + TUH_BTD_ACL_MAX];

bool submit_in(uint8_t ep, uint8_t* buf, uint16_t size)
{
    if (!usbh_edpt_claim(dongle_.dev_addr, ep)) {
        return false;
    }
    if (!usbh_edpt_xfer(dongle_.dev_addr, ep, buf, size)) {
        usbh_edpt_release(dongle_.dev_addr, ep);
        return false;
    }
    return true;
}

void halt_complete_cb(tuh_xfer_t* xfer);

//A stalled IN endpoint keeps failing until the halt feature is cleared; without this
//the pipe stays dead and the host never sees the dongle's events again.
bool submit_clear_halt()
{
    Dongle& d = dongle_;
    halt_req_ = {};
    halt_req_.bmRequestType = 0x02;     //host to device, standard, endpoint
    halt_req_.bRequest = 0x01;          //CLEAR_FEATURE
    halt_req_.wValue = 0;               //ENDPOINT_HALT
    halt_req_.wIndex = tu_htole16(d.halt_ep);

    tuh_xfer_t xfer = {};
    xfer.daddr = d.dev_addr;
    xfer.ep_addr = 0;
    xfer.setup = &halt_req_;
    xfer.buffer = nullptr;
    xfer.complete_cb = halt_complete_cb;
    return tuh_control_xfer(&xfer);
}

void start_rx()
{
    if (!dongle_.mounted || !dongle_.rx_enabled || dongle_.halt_ep != 0) {
        return;
    }
    if (!dongle_.evt_queued) {
        dongle_.evt_queued = submit_in(dongle_.ep_evt, evt_pkt_, dongle_.evt_size);
    }
    if (!dongle_.acl_queued) {
        dongle_.acl_queued = submit_in(dongle_.ep_acl_in, acl_pkt_, dongle_.acl_in_size);
    }
}

//USB packets are smaller than HCI packets, so rebuild them using the length fields.
void rx_event(const uint8_t* data, uint32_t n)
{
    Dongle& d = dongle_;
    if (n == 0) {
        return;
    }
    if (d.evt_len + n > TUH_BTD_EVT_MAX) {
        d.evt_len = 0;
        return;
    }
    memcpy(&evt_asm_[TUH_BTD_PRE_BUFFER + d.evt_len], data, n);
    d.evt_len += n;

    if (d.evt_len >= 2) {
        const uint16_t total = 2 + evt_asm_[TUH_BTD_PRE_BUFFER + 1];
        if (d.evt_len >= total) {
            d.evt_len = 0;
            if (cb_.on_event) {
                cb_.on_event(&evt_asm_[TUH_BTD_PRE_BUFFER], total);
            }
            return;
        }
    }
    if (n < d.evt_size) {
        d.evt_len = 0;  //short packet but still incomplete: resync
    }
}

void rx_acl(const uint8_t* data, uint32_t n)
{
    Dongle& d = dongle_;
    if (n == 0) {
        return;     //zero length packet terminating a transfer
    }
    if (d.acl_len + n > TUH_BTD_ACL_MAX) {
        d.acl_len = 0;
        return;
    }
    memcpy(&acl_asm_[TUH_BTD_PRE_BUFFER + d.acl_len], data, n);
    d.acl_len += n;

    if (d.acl_len >= 4) {
        const uint16_t dlen = static_cast<uint16_t>(acl_asm_[TUH_BTD_PRE_BUFFER + 2] | (acl_asm_[TUH_BTD_PRE_BUFFER + 3] << 8));
        const uint16_t total = 4 + dlen;
        if (total > TUH_BTD_ACL_MAX) {
            d.acl_len = 0;
            return;
        }
        if (d.acl_len >= total) {
            d.acl_len = 0;
            if (cb_.on_acl) {
                cb_.on_acl(&acl_asm_[TUH_BTD_PRE_BUFFER], total);
            }
            return;
        }
    }
    if (n < d.acl_in_size) {
        d.acl_len = 0;
    }
}

void halt_complete_cb(tuh_xfer_t* xfer)
{
    (void)xfer;
    dongle_.halt_ep = 0;
    dongle_.halt_submitted = false;
    start_rx();
}

void cmd_complete_cb(tuh_xfer_t* xfer)
{
    (void)xfer;
    dongle_.cmd_busy = false;
    dongle_.cmd_submitted = false;
    if (cb_.on_cmd_sent) {
        cb_.on_cmd_sent();
    }
}

bool submit_cmd()
{
    Dongle& d = dongle_;

    //Bluetooth HCI over USB: class specific request to the device, wIndex = interface
    cmd_req_ = {};
    cmd_req_.bmRequestType = 0x20;
    cmd_req_.bRequest = 0x00;
    cmd_req_.wValue = 0;
    cmd_req_.wIndex = tu_htole16(d.itf_num);
    cmd_req_.wLength = tu_htole16(d.cmd_len);

    tuh_xfer_t xfer = {};
    xfer.daddr = d.dev_addr;
    xfer.ep_addr = 0;
    xfer.setup = &cmd_req_;
    xfer.buffer = cmd_buf_;
    xfer.complete_cb = cmd_complete_cb;
    return tuh_control_xfer(&xfer);
}

//Driver callbacks

bool init()
{
    dongle_ = Dongle();
    return true;
}

bool deinit()
{
    return init();
}

bool open(uint8_t rhport, uint8_t dev_addr, tusb_desc_interface_t const* desc_itf, uint16_t max_len)
{
    (void)rhport;

    TU_VERIFY(desc_itf->bInterfaceClass == 0xE0 &&
              desc_itf->bInterfaceSubClass == 0x01 &&
              desc_itf->bInterfaceProtocol == 0x01);
    //Only the first interface (HCI); interface 1 is SCO/ISO
    TU_VERIFY(dongle_.dev_addr == 0 && desc_itf->bNumEndpoints >= 3);

    Dongle d = Dongle();
    const uint8_t* p = reinterpret_cast<const uint8_t*>(desc_itf);
    const uint8_t* end = p + max_len;
    p = tu_desc_next(p);

    while (p < end && tu_desc_len(p) > 0 && tu_desc_type(p) != TUSB_DESC_INTERFACE)
    {
        if (tu_desc_type(p) == TUSB_DESC_ENDPOINT)
        {
            const tusb_desc_endpoint_t* ep = reinterpret_cast<const tusb_desc_endpoint_t*>(p);
            const uint16_t size = tu_min16(tu_edpt_packet_size(ep), MAX_PKT);
            const bool in = (tu_edpt_dir(ep->bEndpointAddress) == TUSB_DIR_IN);

            if (ep->bmAttributes.xfer == TUSB_XFER_INTERRUPT && in && d.ep_evt == 0) {
                d.ep_evt = ep->bEndpointAddress;
                d.evt_size = size;
            } else if (ep->bmAttributes.xfer == TUSB_XFER_BULK && in && d.ep_acl_in == 0) {
                d.ep_acl_in = ep->bEndpointAddress;
                d.acl_in_size = size;
            } else if (ep->bmAttributes.xfer == TUSB_XFER_BULK && !in && d.ep_acl_out == 0) {
                d.ep_acl_out = ep->bEndpointAddress;
                d.acl_out_size = size;
            } else {
                p = tu_desc_next(p);
                continue;
            }
            TU_ASSERT(tuh_edpt_open(dev_addr, ep));
        }
        p = tu_desc_next(p);
    }

    TU_VERIFY(d.ep_evt && d.ep_acl_in && d.ep_acl_out);

    d.dev_addr = dev_addr;
    d.itf_num = desc_itf->bInterfaceNumber;
    dongle_ = d;
    return true;
}

bool set_config(uint8_t dev_addr, uint8_t itf_num)
{
    TU_VERIFY(dongle_.dev_addr == dev_addr && dongle_.itf_num == itf_num);

    dongle_.mounted = true;
    usbh_driver_set_config_complete(dev_addr, itf_num);

    if (on_mount_) {
        on_mount_();
    }
    return true;
}

bool xfer_cb(uint8_t dev_addr, uint8_t ep_addr, xfer_result_t result, uint32_t xferred_bytes)
{
    Dongle& d = dongle_;
    TU_VERIFY(d.dev_addr == dev_addr);

    if (ep_addr == d.ep_evt) {
        d.evt_queued = false;
        if (result == XFER_RESULT_SUCCESS) {
            rx_event(evt_pkt_, xferred_bytes);
        } else if (result == XFER_RESULT_STALLED && d.halt_ep == 0) {
            d.halt_ep = ep_addr;
            d.halt_submitted = submit_clear_halt();
        }
        start_rx();
    } else if (ep_addr == d.ep_acl_in) {
        d.acl_queued = false;
        if (result == XFER_RESULT_SUCCESS) {
            rx_acl(acl_pkt_, xferred_bytes);
        } else if (result == XFER_RESULT_STALLED && d.halt_ep == 0) {
            d.halt_ep = ep_addr;
            d.halt_submitted = submit_clear_halt();
        }
        start_rx();
    } else if (ep_addr == d.ep_acl_out) {
        if (d.acl_zlp_pending && result == XFER_RESULT_SUCCESS) {
            //Transfer was a multiple of the packet size, terminate it
            d.acl_zlp_pending = false;
            if (usbh_edpt_claim(dev_addr, ep_addr)) {
                if (usbh_edpt_xfer(dev_addr, ep_addr, acl_out_buf_, 0)) {
                    return true;
                }
                usbh_edpt_release(dev_addr, ep_addr);
            }
        }
        d.acl_zlp_pending = false;
        d.acl_busy = false;
        if (cb_.on_acl_sent) {
            cb_.on_acl_sent();
        }
    }
    return true;
}

void close(uint8_t dev_addr)
{
    if (dongle_.dev_addr != dev_addr) {
        return;
    }
    const bool was_mounted = dongle_.mounted;
    dongle_ = Dongle();
    if (was_mounted && on_unmount_) {
        on_unmount_();
    }
}

} // namespace

namespace tuh_btd {

const usbh_class_driver_t* class_driver()
{
    static const usbh_class_driver_t driver =
    {
    #if CFG_TUSB_DEBUG >= 2
        .name       = "BTD",
    #else
        .name       = nullptr,
    #endif
        .init       = init,
        .deinit     = deinit,
        .open       = open,
        .set_config = set_config,
        .xfer_cb    = xfer_cb,
        .close      = close
    };
    return &driver;
}

} // namespace tuh_btd

extern "C" {

void tuh_btd_set_callbacks(const tuh_btd_callbacks_t* callbacks)
{
    cb_ = *callbacks;
}

void tuh_btd_set_mount_callbacks(void (*on_mount)(void), void (*on_unmount)(void))
{
    on_mount_ = on_mount;
    on_unmount_ = on_unmount;
}

bool tuh_btd_mounted(void)
{
    return dongle_.mounted;
}

void tuh_btd_rx_enable(bool enable)
{
    dongle_.rx_enabled = enable;
    if (enable) {
        dongle_.evt_len = 0;
        dongle_.acl_len = 0;
        tuh_btd_rx_restart();
    }
}

void tuh_btd_rx_restart(void)
{
    Dongle& d = dongle_;
    if (!d.mounted) {
        return;
    }
    //Drop whatever may be stuck in the pipes and queue fresh transfers
    tuh_edpt_abort_xfer(d.dev_addr, d.ep_evt);
    tuh_edpt_abort_xfer(d.dev_addr, d.ep_acl_in);
    d.evt_queued = false;
    d.acl_queued = false;
    d.evt_len = 0;
    d.acl_len = 0;
    d.halt_ep = 0;
    d.halt_submitted = false;
    start_rx();
}

bool tuh_btd_can_send_cmd(void)
{
    return dongle_.mounted && !dongle_.cmd_busy;
}

bool tuh_btd_can_send_acl(void)
{
    return dongle_.mounted && !dongle_.acl_busy;
}

bool tuh_btd_send_cmd(const uint8_t* data, uint16_t len)
{
    Dongle& d = dongle_;
    if (!tuh_btd_can_send_cmd() || len < 3 || len > TUH_BTD_CMD_MAX) {
        return false;
    }
    memcpy(cmd_buf_, data, len);
    d.cmd_len = len;
    d.cmd_busy = true;
    //If the control pipe is busy, tuh_btd_task() retries
    d.cmd_submitted = submit_cmd();
    return true;
}

bool tuh_btd_send_acl(const uint8_t* data, uint16_t len)
{
    Dongle& d = dongle_;
    if (!tuh_btd_can_send_acl() || len < 4 || len > TUH_BTD_ACL_MAX) {
        return false;
    }
    memcpy(acl_out_buf_, data, len);
    d.acl_busy = true;
    d.acl_zlp_pending = (d.acl_out_size != 0) && (len % d.acl_out_size == 0);

    if (!usbh_edpt_claim(d.dev_addr, d.ep_acl_out) ||
        !usbh_edpt_xfer(d.dev_addr, d.ep_acl_out, acl_out_buf_, len)) {
        usbh_edpt_release(d.dev_addr, d.ep_acl_out);
        d.acl_busy = false;
        d.acl_zlp_pending = false;
        return false;
    }
    return true;
}

void tuh_btd_task(void)
{
    Dongle& d = dongle_;
    if (d.mounted && d.cmd_busy && !d.cmd_submitted) {
        d.cmd_submitted = submit_cmd();
    }
    if (d.mounted && d.halt_ep != 0 && !d.halt_submitted) {
        d.halt_submitted = submit_clear_halt();
    }
    if (d.mounted && d.rx_enabled && (!d.evt_queued || !d.acl_queued)) {
        start_rx();
    }
}

} // extern "C"

#endif // CFG_TUH_ENABLED
