#include "tusb_option.h"
#if (CFG_TUH_ENABLED)

#include "USBHost/HostDriver/GunCon2/tuh_guncon2.h"

namespace tuh_guncon2 {

static constexpr uint8_t ENDPOINT_SIZE = 8;

struct Device
{
    uint8_t dev_addr{0};    //0 = free
    uint8_t itf_num{0};
    uint8_t ep_in{0};
    uint16_t ep_in_size{0};
    bool mounted{false};
};

static Device device_;
CFG_TUH_MEM_SECTION CFG_TUH_MEM_ALIGN static uint8_t ep_in_buffer_[ENDPOINT_SIZE];
CFG_TUH_MEM_SECTION CFG_TUH_MEM_ALIGN static uint8_t mode_buffer_[REPORT_LEN];
CFG_TUH_MEM_SECTION CFG_TUH_MEM_ALIGN static tusb_control_request_t mode_request_;

static bool init()
{
    device_ = Device();
    return true;
}

static bool deinit()
{
    return init();
}

static bool open(uint8_t rhport, uint8_t dev_addr, tusb_desc_interface_t const* desc_itf, uint16_t max_len)
{
    (void)rhport;

    uint16_t vid = 0, pid = 0;
    tuh_vid_pid_get(dev_addr, &vid, &pid);
    TU_VERIFY(vid == VID && pid == PID);
    TU_VERIFY(device_.dev_addr == 0 && desc_itf->bNumEndpoints > 0);

    const uint8_t* p_desc = reinterpret_cast<const uint8_t*>(desc_itf);
    const uint8_t* p_end = p_desc + max_len;

    while (p_desc < p_end && tu_desc_len(p_desc) > 0)
    {
        if (tu_desc_type(p_desc) == TUSB_DESC_ENDPOINT)
        {
            const tusb_desc_endpoint_t* desc_ep = reinterpret_cast<const tusb_desc_endpoint_t*>(p_desc);
            if (tu_edpt_dir(desc_ep->bEndpointAddress) == TUSB_DIR_IN)
            {
                TU_ASSERT(tuh_edpt_open(dev_addr, desc_ep));
                device_.dev_addr = dev_addr;
                device_.itf_num = desc_itf->bInterfaceNumber;
                device_.ep_in = desc_ep->bEndpointAddress;
                device_.ep_in_size = tu_edpt_packet_size(desc_ep);
                return true;
            }
        }
        p_desc = tu_desc_next(p_desc);
    }
    return false;
}

static void finish_mount(uint8_t dev_addr)
{
    device_.mounted = true;
    mount_cb(dev_addr);
    usbh_driver_set_config_complete(dev_addr, device_.itf_num);
}

static void mode_complete_cb(tuh_xfer_t* xfer)
{
    //Mount even if the command failed, so the buttons still work
    if (xfer->result != XFER_RESULT_SUCCESS)
    {
        TU_LOG1("GunCon2: mode command failed\r\n");
    }
    if (device_.dev_addr == xfer->daddr)
    {
        finish_mount(xfer->daddr);
    }
}

static bool set_config(uint8_t dev_addr, uint8_t itf_num)
{
    TU_VERIFY(device_.dev_addr == dev_addr && device_.itf_num == itf_num);

    //X offset (2 bytes), Y offset (2 bytes), mode (2 bytes), little endian
    tu_memclr(mode_buffer_, sizeof(mode_buffer_));
    mode_buffer_[4] = static_cast<uint8_t>(GUNCON2_MODE & 0xFF);
    mode_buffer_[5] = static_cast<uint8_t>((GUNCON2_MODE >> 8) & 0xFF);

    mode_request_ = {};
    mode_request_.bmRequestType = 0x21;     //Host to device, class, interface
    mode_request_.bRequest = 0x09;          //SET_REPORT
    mode_request_.wValue = tu_htole16(0x0200);
    mode_request_.wIndex = tu_htole16(itf_num);
    mode_request_.wLength = tu_htole16(REPORT_LEN);

    tuh_xfer_t xfer = {};
    xfer.daddr = dev_addr;
    xfer.ep_addr = 0;
    xfer.setup = &mode_request_;
    xfer.buffer = mode_buffer_;
    xfer.complete_cb = mode_complete_cb;

    if (!tuh_control_xfer(&xfer))
    {
        TU_LOG1("GunCon2: could not queue mode command\r\n");
        finish_mount(dev_addr);
    }
    return true;
}

static bool xfer_cb(uint8_t dev_addr, uint8_t ep_addr, xfer_result_t result, uint32_t xferred_bytes)
{
    TU_VERIFY(device_.dev_addr == dev_addr && device_.ep_in == ep_addr);

    if (result != XFER_RESULT_SUCCESS)
    {
        return receive_report(dev_addr);
    }
    report_received_cb(dev_addr, ep_in_buffer_, static_cast<uint16_t>(xferred_bytes));
    return true;
}

static void close(uint8_t dev_addr)
{
    if (device_.dev_addr != dev_addr)
    {
        return;
    }
    const bool was_mounted = device_.mounted;
    device_ = Device();
    if (was_mounted)
    {
        unmount_cb(dev_addr);
    }
}

const usbh_class_driver_t* class_driver()
{
    static const usbh_class_driver_t driver =
    {
    #if CFG_TUSB_DEBUG >= 2
        .name       = "GunCon2",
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

bool receive_report(uint8_t dev_addr)
{
    TU_VERIFY(device_.dev_addr == dev_addr && device_.ep_in != 0);
    TU_VERIFY(usbh_edpt_claim(dev_addr, device_.ep_in));

    const uint16_t len = tu_min16(device_.ep_in_size, ENDPOINT_SIZE);
    if (!usbh_edpt_xfer(dev_addr, device_.ep_in, ep_in_buffer_, len))
    {
        usbh_edpt_release(dev_addr, device_.ep_in);
        return false;
    }
    return true;
}

} // namespace tuh_guncon2

#endif // CFG_TUH_ENABLED
