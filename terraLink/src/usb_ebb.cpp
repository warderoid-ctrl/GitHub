#include "usb_ebb.h"
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/stream_buffer.h>
#include <freertos/task.h>
#include <usb/usb_host.h>

namespace
{
    usb_host_client_handle_t client = nullptr;
    usb_device_handle_t dev = nullptr;
    usb_transfer_t *xIn = nullptr, *xOut = nullptr, *xCtrl = nullptr;
    StreamBufferHandle_t rxBuf = nullptr;
    SemaphoreHandle_t outDone = nullptr, writeMutex = nullptr;

    volatile bool ready = false;
    volatile uint8_t newAddr = 0;
    volatile bool gone = false;
    volatile bool inPending = false, outPending = false, ctrlPending = false;
    volatile bool outOk = false, ctrlOk = false;
    uint8_t dataIntf = 0xFF, commIntf = 0;
    uint8_t epIn = 0, epOut = 0;
    uint16_t mpsIn = 64;
    char idText[12] = "";

    void inCb(usb_transfer_t *t)
    {
        inPending = false;
        if (t->status == USB_TRANSFER_STATUS_COMPLETED)
        {
            if (t->actual_num_bytes > 0) xStreamBufferSend(rxBuf, t->data_buffer, t->actual_num_bytes, 0);
            if (ready && usb_host_transfer_submit(t) == ESP_OK) inPending = true;
        }
        else if (ready && t->status != USB_TRANSFER_STATUS_NO_DEVICE && t->status != USB_TRANSFER_STATUS_CANCELED)
        {
            // A stall or bus error: clear it and listen again.
            usb_host_endpoint_halt(dev, epIn);
            usb_host_endpoint_flush(dev, epIn);
            usb_host_endpoint_clear(dev, epIn);
            if (usb_host_transfer_submit(t) == ESP_OK) inPending = true;
        }
    }

    void outCb(usb_transfer_t *t)
    {
        outOk = t->status == USB_TRANSFER_STATUS_COMPLETED;
        outPending = false;
        xSemaphoreGive(outDone);
    }

    void ctrlCb(usb_transfer_t *t)
    {
        ctrlOk = t->status == USB_TRANSFER_STATUS_COMPLETED;
        ctrlPending = false;
    }

    void clientEvent(const usb_host_client_event_msg_t *msg, void *)
    {
        if (msg->event == USB_HOST_CLIENT_EVENT_NEW_DEV) newAddr = msg->new_dev.address;
        else if (msg->event == USB_HOST_CLIENT_EVENT_DEV_GONE) gone = true;
    }

    // Callbacks run from usb_host_client_handle_events(), i.e. on this same
    // task, so waiting for one means keeping the events turning over.
    void pumpUntil(volatile bool &pending, uint32_t ms)
    {
        uint32_t start = millis();
        while (pending && millis() - start < ms) usb_host_client_handle_events(client, pdMS_TO_TICKS(10));
    }

    bool control(uint8_t request, uint16_t value, const uint8_t *data, uint16_t len)
    {
        usb_setup_packet_t *s = (usb_setup_packet_t *)xCtrl->data_buffer;
        s->bmRequestType = 0x21; // host to device, class, interface
        s->bRequest = request;
        s->wValue = value;
        s->wIndex = commIntf;
        s->wLength = len;
        if (len) memcpy(xCtrl->data_buffer + sizeof(usb_setup_packet_t), data, len);
        xCtrl->num_bytes = sizeof(usb_setup_packet_t) + len;
        xCtrl->device_handle = dev;
        xCtrl->bEndpointAddress = 0;
        xCtrl->callback = ctrlCb;
        ctrlPending = true;
        if (usb_host_transfer_submit_control(client, xCtrl) != ESP_OK)
        {
            ctrlPending = false;
            return false;
        }
        pumpUntil(ctrlPending, 1000);
        return !ctrlPending && ctrlOk;
    }

    // Walks the configuration descriptor for a serial data interface: the
    // CDC data class if there is one, else anything with a bulk pair.
    bool findEndpoints(const usb_config_desc_t *cfg)
    {
        const uint8_t *p = (const uint8_t *)cfg;
        const uint8_t *end = p + cfg->wTotalLength;
        int curIntf = -1, curClass = 0;
        uint8_t in = 0, out = 0;
        uint16_t mps = 64;
        int foundIntf = -1;
        bool foundIsCdc = false;
        auto close = [&]() {
            if (curIntf >= 0 && in && out)
            {
                bool cdc = curClass == 0x0A;
                if (foundIntf < 0 || (cdc && !foundIsCdc))
                {
                    foundIntf = curIntf;
                    foundIsCdc = cdc;
                    epIn = in;
                    epOut = out;
                    mpsIn = mps;
                }
            }
            in = out = 0;
        };
        while (p + 2 <= end && p[0] >= 2)
        {
            if (p[1] == 0x04 && p[0] >= 9) // interface
            {
                close();
                curIntf = p[2];
                curClass = p[5];
                if (curClass == 0x02) commIntf = p[2];
            }
            else if (p[1] == 0x05 && p[0] >= 7 && (p[3] & 0x03) == 0x02) // bulk endpoint
            {
                if (p[2] & 0x80)
                {
                    in = p[2];
                    mps = (uint16_t)(p[4] | (p[5] << 8)) & 0x7FF;
                }
                else out = p[2];
            }
            p += p[0];
        }
        close();
        if (foundIntf < 0) return false;
        dataIntf = (uint8_t)foundIntf;
        return true;
    }

    void closeDevice()
    {
        ready = false;
        idText[0] = '\0';
        if (!dev) return;
        // Transfers still out come back cancelled; they can't be freed first.
        pumpUntil(inPending, 500);
        pumpUntil(outPending, 500);
        pumpUntil(ctrlPending, 500);
        xSemaphoreTake(writeMutex, portMAX_DELAY);
        if (dataIntf != 0xFF) usb_host_interface_release(client, dev, dataIntf);
        dataIntf = 0xFF;
        if (xIn) usb_host_transfer_free(xIn);
        if (xOut) usb_host_transfer_free(xOut);
        if (xCtrl) usb_host_transfer_free(xCtrl);
        xIn = xOut = xCtrl = nullptr;
        usb_host_device_close(client, dev);
        dev = nullptr;
        xSemaphoreGive(writeMutex);
        Serial.println("[usb] plotter unplugged");
    }

    void openDevice(uint8_t addr)
    {
        if (dev) return; // one plotter at a time
        if (usb_host_device_open(client, addr, &dev) != ESP_OK)
        {
            dev = nullptr;
            return;
        }
        const usb_device_desc_t *dd;
        const usb_config_desc_t *cfg;
        if (usb_host_get_device_descriptor(dev, &dd) != ESP_OK || usb_host_get_active_config_descriptor(dev, &cfg) != ESP_OK)
        {
            usb_host_device_close(client, dev);
            dev = nullptr;
            return;
        }
        Serial.printf("[usb] device %04X:%04X\n", dd->idVendor, dd->idProduct);
        commIntf = 0;
        if (!findEndpoints(cfg) || usb_host_interface_claim(client, dev, dataIntf, 0) != ESP_OK)
        {
            Serial.println("[usb] not a serial device this bridge can use");
            dataIntf = 0xFF;
            usb_host_device_close(client, dev);
            dev = nullptr;
            return;
        }
        if (mpsIn == 0) mpsIn = 64;
        bool ok = usb_host_transfer_alloc(mpsIn, 0, &xIn) == ESP_OK;
        ok = ok && usb_host_transfer_alloc(128, 0, &xOut) == ESP_OK;
        ok = ok && usb_host_transfer_alloc(sizeof(usb_setup_packet_t) + 16, 0, &xCtrl) == ESP_OK;
        if (!ok)
        {
            closeDevice();
            return;
        }

        // 115200 8N1 and DTR+RTS raised: meaningless to the EBB's virtual
        // port, but some CDC firmware won't talk until told a terminal is
        // there. Failure is fine.
        static const uint8_t coding[7] = {0x00, 0xC2, 0x01, 0x00, 0, 0, 8};
        control(0x20, 0, coding, sizeof(coding));
        control(0x22, 0x0003, nullptr, 0);

        xStreamBufferReset(rxBuf);
        xIn->device_handle = dev;
        xIn->bEndpointAddress = epIn;
        xIn->callback = inCb;
        xIn->num_bytes = mpsIn;
        xOut->device_handle = dev;
        xOut->bEndpointAddress = epOut;
        xOut->callback = outCb;
        snprintf(idText, sizeof(idText), "%04X:%04X", dd->idVendor, dd->idProduct);
        ready = true;
        if (usb_host_transfer_submit(xIn) == ESP_OK) inPending = true;
        else closeDevice();
    }

    void libTask(void *)
    {
        for (;;)
        {
            uint32_t flags;
            usb_host_lib_handle_events(portMAX_DELAY, &flags);
        }
    }

    void clientTask(void *)
    {
        usb_host_client_config_t cc = {};
        cc.is_synchronous = false;
        cc.max_num_event_msg = 8;
        cc.async.client_event_callback = clientEvent;
        cc.async.callback_arg = nullptr;
        if (usb_host_client_register(&cc, &client) != ESP_OK)
        {
            Serial.println("[usb] client register failed");
            vTaskDelete(nullptr);
        }
        for (;;)
        {
            usb_host_client_handle_events(client, pdMS_TO_TICKS(50));
            if (gone)
            {
                gone = false;
                closeDevice();
            }
            if (newAddr)
            {
                uint8_t a = newAddr;
                newAddr = 0;
                openDevice(a);
            }
        }
    }
}

void UsbEbb::begin()
{
    rxBuf = xStreamBufferCreate(1024, 1);
    outDone = xSemaphoreCreateBinary();
    writeMutex = xSemaphoreCreateMutex();

    usb_host_config_t hc = {};
    hc.skip_phy_setup = false;
    hc.intr_flags = ESP_INTR_FLAG_LEVEL1;
    esp_err_t err = usb_host_install(&hc);
    if (err != ESP_OK)
    {
        Serial.printf("[usb] host install failed: %s\n", esp_err_to_name(err));
        return;
    }
    xTaskCreatePinnedToCore(libTask, "usb_lib", 4096, nullptr, 10, nullptr, 0);
    xTaskCreatePinnedToCore(clientTask, "usb_ebb", 6144, nullptr, 9, nullptr, 0);
}

bool UsbEbb::present() { return ready; }
const char *UsbEbb::deviceId() { return idText; }

bool UsbEbb::write(const char *data, size_t len)
{
    if (!ready || len > 128) return false;
    bool ok = false;
    xSemaphoreTake(writeMutex, portMAX_DELAY);
    if (ready && xOut)
    {
        memcpy(xOut->data_buffer, data, len);
        xOut->num_bytes = (int)len;
        xSemaphoreTake(outDone, 0);
        outPending = true;
        if (usb_host_transfer_submit(xOut) == ESP_OK)
        {
            if (xSemaphoreTake(outDone, pdMS_TO_TICKS(1000)) == pdTRUE) ok = outOk;
            else
            {
                // Never finished: don't let go of the buffer while the
                // host still has it.
                while (outPending && ready) vTaskDelay(pdMS_TO_TICKS(10));
            }
        }
        else outPending = false;
    }
    xSemaphoreGive(writeMutex);
    return ok;
}

int UsbEbb::read(char *buf, size_t max, uint32_t timeoutMs)
{
    if (!rxBuf) return 0;
    return (int)xStreamBufferReceive(rxBuf, buf, max, pdMS_TO_TICKS(timeoutMs));
}
