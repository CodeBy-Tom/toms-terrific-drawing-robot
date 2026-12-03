#define INITGUID
#define WINVER 0x0A00
#define _WIN32_WINNT 0x0A00

#include "ble.h"

#include <roapi.h>
#include <winstring.h>
#include <windows.foundation.h>
#include <windows.foundation.collections.h>
#include <windows.devices.bluetooth.advertisement.h>
#include <windows.devices.bluetooth.h>
#include <windows.devices.bluetooth.genericattributeprofile.h>
#include <windows.storage.streams.h>
#include <robuffer.h>

#include <cwchar>
#include <cstdint>
#include <cstring>
#include <new>
#include <string>

namespace {

// Same service the robot advertises in Displaycode.ino
const GUID kRobotService = {
    0x77cc70e5, 0x5896, 0x4319,
    {0x8f, 0x5f, 0x8e, 0x9c, 0xfc, 0x38, 0x7a, 0x91}};

const GUID kRobotChar = {
    0x77cc70e5, 0x5896, 0x4319,
    {0x8f, 0x5f, 0x8e, 0x9c, 0xfc, 0x38, 0x7a, 0x92}};

const GUID kAgileObject = {
    0x94ea2b94, 0xe9cc, 0x49e0,
    {0xc0, 0xff, 0xee, 0x64, 0xca, 0x8f, 0x5b, 0x90}};

const wchar_t kScanText[] = L"Scanning for Robot";

using Watcher = ABI::Windows::Devices::Bluetooth::Advertisement::IBluetoothLEAdvertisementWatcher;
using ReceivedArgs = ABI::Windows::Devices::Bluetooth::Advertisement::IBluetoothLEAdvertisementReceivedEventArgs;
using StoppedArgs = ABI::Windows::Devices::Bluetooth::Advertisement::IBluetoothLEAdvertisementWatcherStoppedEventArgs;
using ReceivedHandler = ABI::Windows::Foundation::ITypedEventHandler<
    ABI::Windows::Devices::Bluetooth::Advertisement::BluetoothLEAdvertisementWatcher*,
    ABI::Windows::Devices::Bluetooth::Advertisement::BluetoothLEAdvertisementReceivedEventArgs*>;
using StoppedHandler = ABI::Windows::Foundation::ITypedEventHandler<
    ABI::Windows::Devices::Bluetooth::Advertisement::BluetoothLEAdvertisementWatcher*,
    ABI::Windows::Devices::Bluetooth::Advertisement::BluetoothLEAdvertisementWatcherStoppedEventArgs*>;
using LeDevice = ABI::Windows::Devices::Bluetooth::IBluetoothLEDevice;
using LeStatics = ABI::Windows::Devices::Bluetooth::IBluetoothLEDeviceStatics;
using DeviceAsync = ABI::Windows::Foundation::IAsyncOperation<
    ABI::Windows::Devices::Bluetooth::BluetoothLEDevice*>;
using DeviceAsyncHandler = ABI::Windows::Foundation::IAsyncOperationCompletedHandler<
    ABI::Windows::Devices::Bluetooth::BluetoothLEDevice*>;
using LinkHandler = ABI::Windows::Foundation::ITypedEventHandler<
    ABI::Windows::Devices::Bluetooth::BluetoothLEDevice*, IInspectable*>;

enum class Phase {
    Idle,
    Scanning,
    Connecting,
    Connected,
};

struct State {
    CRITICAL_SECTION lock{};
    bool lockReady = false;
    bool winrtReady = false;
    HWND hwnd = nullptr;
    Phase phase = Phase::Idle;
    unsigned generation = 1;
    bool expectStop = false;
    int triesLeft = 0;
    Watcher* watcher = nullptr;
    EventRegistrationToken receivedToken{};
    EventRegistrationToken stoppedToken{};
    LeDevice* device = nullptr;
    IUnknown* service = nullptr;
    IUnknown* session = nullptr;
    EventRegistrationToken linkToken{};
    std::string plot;
    size_t plotAt = 0;
    size_t plotChunk = 0;
    int plotPosted = -1;
    bool plotting = false;
    bool plotCancel = false;
    EventRegistrationToken plotNotifyToken{};
    ABI::Windows::Devices::Bluetooth::GenericAttributeProfile::IGattCharacteristic* plotChar = nullptr;
};

State g;

void CopyText(wchar_t* dest, size_t count, const wchar_t* src) {
    if (count == 0) {
        return;
    }
    size_t i = 0;
    if (src) {
        for (; i + 1 < count && src[i] != 0; ++i) {
            dest[i] = src[i];
        }
    }
    dest[i] = 0;
}

void PostUi(int kind, unsigned generation, const wchar_t* text) {
    HWND hwnd = nullptr;
    EnterCriticalSection(&g.lock);
    hwnd = g.hwnd;
    LeaveCriticalSection(&g.lock);
    if (!hwnd) {
        return;
    }

    auto* msg = new (std::nothrow) BleMsg;
    if (!msg) {
        return;
    }
    msg->generation = generation;
    msg->kind = kind;
    CopyText(msg->text, 180, text);
    if (!PostMessageW(hwnd, WM_BLE, 0, reinterpret_cast<LPARAM>(msg))) {
        delete msg;
    }
}

const wchar_t* ScanErrorText(ABI::Windows::Devices::Bluetooth::BluetoothError error) {
    using ABI::Windows::Devices::Bluetooth::BluetoothError;
    using ABI::Windows::Devices::Bluetooth::BluetoothError_RadioNotAvailable;
    using ABI::Windows::Devices::Bluetooth::BluetoothError_DisabledByUser;
    using ABI::Windows::Devices::Bluetooth::BluetoothError_DisabledByPolicy;
    using ABI::Windows::Devices::Bluetooth::BluetoothError_NotSupported;
    using ABI::Windows::Devices::Bluetooth::BluetoothError_ConsentRequired;
    switch (error) {
    case BluetoothError_RadioNotAvailable:
        return L"No Bluetooth radio";
    case BluetoothError_DisabledByUser:
        return L"Bluetooth is turned off";
    case BluetoothError_DisabledByPolicy:
        return L"Bluetooth is disabled by policy";
    case BluetoothError_NotSupported:
        return L"Bluetooth LE is not supported";
    case BluetoothError_ConsentRequired:
        return L"Bluetooth permission is required";
    default:
        return L"Bluetooth scan stopped";
    }
}

template <typename Interface>
class Handler : public Interface {
public:
    virtual ~Handler() = default;

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** object) override {
        if (!object) {
            return E_POINTER;
        }
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, HandlerIid())) {
            *object = static_cast<Interface*>(this);
            AddRef();
            return S_OK;
        }
        if (IsEqualIID(riid, kAgileObject)) {
            *object = static_cast<IUnknown*>(static_cast<Interface*>(this));
            AddRef();
            return S_OK;
        }
        *object = nullptr;
        return E_NOINTERFACE;
    }

    ULONG STDMETHODCALLTYPE AddRef() override {
        return static_cast<ULONG>(InterlockedIncrement(&ref_));
    }

    ULONG STDMETHODCALLTYPE Release() override {
        ULONG left = static_cast<ULONG>(InterlockedDecrement(&ref_));
        if (left == 0) {
            delete this;
        }
        return left;
    }

protected:
    virtual REFIID HandlerIid() const = 0;

private:
    LONG ref_ = 1;
};

class OnReceived : public Handler<ReceivedHandler> {
public:
    HRESULT STDMETHODCALLTYPE Invoke(Watcher* sender, ReceivedArgs* args) override;

protected:
    REFIID HandlerIid() const override {
        return IID___FITypedEventHandler_2_Windows__CDevices__CBluetooth__CAdvertisement__CBluetoothLEAdvertisementWatcher_Windows__CDevices__CBluetooth__CAdvertisement__CBluetoothLEAdvertisementReceivedEventArgs;
    }
};

class OnStopped : public Handler<StoppedHandler> {
public:
    HRESULT STDMETHODCALLTYPE Invoke(Watcher* sender, StoppedArgs* args) override;

protected:
    REFIID HandlerIid() const override {
        return IID___FITypedEventHandler_2_Windows__CDevices__CBluetooth__CAdvertisement__CBluetoothLEAdvertisementWatcher_Windows__CDevices__CBluetooth__CAdvertisement__CBluetoothLEAdvertisementWatcherStoppedEventArgs;
    }
};

class OnConnectDone : public Handler<DeviceAsyncHandler> {
public:
    explicit OnConnectDone(unsigned generation) : generation_(generation) {}

    HRESULT STDMETHODCALLTYPE Invoke(DeviceAsync* operation, AsyncStatus status) override;

protected:
    REFIID HandlerIid() const override {
        return IID___FIAsyncOperationCompletedHandler_1_Windows__CDevices__CBluetooth__CBluetoothLEDevice;
    }

private:
    unsigned generation_;
};

class OnLink : public Handler<LinkHandler> {
public:
    HRESULT STDMETHODCALLTYPE Invoke(LeDevice* sender, IInspectable* args) override;

protected:
    REFIID HandlerIid() const override {
        return IID___FITypedEventHandler_2_Windows__CDevices__CBluetooth__CBluetoothLEDevice_IInspectable;
    }
};

using ServicesAsync = ABI::Windows::Foundation::IAsyncOperation<
    ABI::Windows::Devices::Bluetooth::GenericAttributeProfile::GattDeviceServicesResult*>;
using ServicesHandler = ABI::Windows::Foundation::IAsyncOperationCompletedHandler<
    ABI::Windows::Devices::Bluetooth::GenericAttributeProfile::GattDeviceServicesResult*>;

// MinGW only forward-declares IBluetoothLEDevice3, so call the Windows vtable directly
struct LeDevice3;

struct LeDevice3Vtbl {
    HRESULT (STDMETHODCALLTYPE* QueryInterface)(LeDevice3* self, REFIID riid, void** object);
    ULONG (STDMETHODCALLTYPE* AddRef)(LeDevice3* self);
    ULONG (STDMETHODCALLTYPE* Release)(LeDevice3* self);
    HRESULT (STDMETHODCALLTYPE* GetIids)(LeDevice3* self, ULONG* iidCount, IID** iids);
    HRESULT (STDMETHODCALLTYPE* GetRuntimeClassName)(LeDevice3* self, HSTRING* className);
    HRESULT (STDMETHODCALLTYPE* GetTrustLevel)(LeDevice3* self, TrustLevel* trustLevel);
    HRESULT (STDMETHODCALLTYPE* get_DeviceAccessInformation)(LeDevice3* self, void** value);
    HRESULT (STDMETHODCALLTYPE* RequestAccessAsync)(LeDevice3* self, void** operation);
    HRESULT (STDMETHODCALLTYPE* GetGattServicesAsync)(LeDevice3* self, ServicesAsync** operation);
    HRESULT (STDMETHODCALLTYPE* GetGattServicesWithCacheModeAsync)(
        LeDevice3* self,
        ABI::Windows::Devices::Bluetooth::BluetoothCacheMode cacheMode,
        ServicesAsync** operation);
    HRESULT (STDMETHODCALLTYPE* GetGattServicesForUuidAsync)(
        LeDevice3* self,
        GUID serviceUuid,
        ServicesAsync** operation);
    HRESULT (STDMETHODCALLTYPE* GetGattServicesForUuidWithCacheModeAsync)(
        LeDevice3* self,
        GUID serviceUuid,
        ABI::Windows::Devices::Bluetooth::BluetoothCacheMode cacheMode,
        ServicesAsync** operation);
};

struct LeDevice3 {
    const LeDevice3Vtbl* lpVtbl;
};

const GUID kLeDevice3 = {
    0xaee9e493, 0x44ac, 0x40dc,
    {0xaf, 0x33, 0xb2, 0xc1, 0x3c, 0x01, 0xca, 0x46}};

class OnServicesDone : public Handler<ServicesHandler> {
public:
    explicit OnServicesDone(unsigned generation) : generation_(generation) {}

    HRESULT STDMETHODCALLTYPE Invoke(ServicesAsync* operation, AsyncStatus status) override;

protected:
    REFIID HandlerIid() const override {
        return IID___FIAsyncOperationCompletedHandler_1_Windows__CDevices__CBluetooth__CGenericAttributeProfile__CGattDeviceServicesResult;
    }

private:
    unsigned generation_;
};

bool EnsureWinrt() {
    if (g.winrtReady) {
        return true;
    }
    HRESULT hr = RoInitialize(RO_INIT_MULTITHREADED);
    if (SUCCEEDED(hr) || hr == RPC_E_CHANGED_MODE) {
        g.winrtReady = true;
        return true;
    }
    return false;
}

HRESULT Activate(const wchar_t* className, REFIID iid, void** object) {
    HSTRING name = nullptr;
    HRESULT hr = WindowsCreateString(className, static_cast<UINT32>(wcslen(className)), &name);
    if (FAILED(hr)) {
        return hr;
    }
    hr = RoGetActivationFactory(name, iid, object);
    if (hr == REGDB_E_CLASSNOTREG || hr == E_NOINTERFACE) {
        IInspectable* instance = nullptr;
        HRESULT activated = RoActivateInstance(name, &instance);
        if (SUCCEEDED(activated) && instance) {
            hr = instance->QueryInterface(iid, object);
            instance->Release();
        } else if (FAILED(activated)) {
            hr = activated;
        }
    }
    WindowsDeleteString(name);
    return hr;
}

void CloseAndRelease(IUnknown*& object) {
    if (!object) {
        return;
    }
    ABI::Windows::Foundation::IClosable* closable = nullptr;
    if (SUCCEEDED(object->QueryInterface(IID___x_ABI_CWindows_CFoundation_CIClosable,
                                         reinterpret_cast<void**>(&closable)))) {
        closable->Close();
        closable->Release();
    }
    object->Release();
    object = nullptr;
}

void DetachSession(LeDevice** device, IUnknown** service, IUnknown** session, EventRegistrationToken* token) {
    *device = g.device;
    *service = g.service;
    *session = g.session;
    *token = g.linkToken;
    g.device = nullptr;
    g.service = nullptr;
    g.session = nullptr;
    g.linkToken.value = 0;
    g.plotting = false;
    g.plotCancel = false;
    g.plot.clear();
    g.plotAt = 0;
    g.plotChunk = 0;
    g.plotPosted = -1;
    if (g.plotChar) {
        if (g.plotNotifyToken.value != 0) {
            g.plotChar->remove_ValueChanged(g.plotNotifyToken);
            g.plotNotifyToken.value = 0;
        }
        g.plotChar->Release();
        g.plotChar = nullptr;
    }
}

void DestroySession(LeDevice* device, IUnknown* service, IUnknown* session, EventRegistrationToken token) {
    if (device && token.value != 0) {
        device->remove_ConnectionStatusChanged(token);
    }
    // Turn MaintainConnection off before closing, or the robot sees the disconnect late
    if (session) {
        using GattSession = ABI::Windows::Devices::Bluetooth::GenericAttributeProfile::IGattSession;
        GattSession* gatt = nullptr;
        if (SUCCEEDED(session->QueryInterface(
                IID___x_ABI_CWindows_CDevices_CBluetooth_CGenericAttributeProfile_CIGattSession,
                reinterpret_cast<void**>(&gatt))) && gatt) {
            gatt->put_MaintainConnection(FALSE);
            gatt->Release();
        }
    }
    CloseAndRelease(service);
    if (device) {
        IUnknown* deviceUnknown = device;
        CloseAndRelease(deviceUnknown);
    }
    CloseAndRelease(session);
}

bool NameIsRobot(HSTRING name) {
    if (!name) {
        return false;
    }
    UINT32 length = 0;
    const wchar_t* raw = WindowsGetStringRawBuffer(name, &length);
    if (!raw || length == 0) {
        return false;
    }
    return wcscmp(raw, L"Robot") == 0 || wcscmp(raw, L"Drawing Robot") == 0;
}

bool AdvertisementHasRobot(ReceivedArgs* args) {
    ABI::Windows::Devices::Bluetooth::Advertisement::IBluetoothLEAdvertisement* ad = nullptr;
    if (FAILED(args->get_Advertisement(&ad)) || !ad) {
        return false;
    }
    ABI::Windows::Foundation::Collections::IVector<GUID>* uuids = nullptr;
    HRESULT hr = ad->get_ServiceUuids(&uuids);
    bool found = false;
    if (SUCCEEDED(hr) && uuids) {
        UINT32 count = 0;
        uuids->get_Size(&count);
        for (UINT32 i = 0; i < count; ++i) {
            GUID id{};
            if (SUCCEEDED(uuids->GetAt(i, &id)) && IsEqualGUID(id, kRobotService)) {
                found = true;
                break;
            }
        }
        uuids->Release();
    }
    if (!found) {
        HSTRING name = nullptr;
        if (SUCCEEDED(ad->get_LocalName(&name)) && name) {
            found = NameIsRobot(name);
            WindowsDeleteString(name);
        }
    }
    ad->Release();
    return found;
}

void BeginConnect(UINT64 address, unsigned generation) {
    LeStatics* statics = nullptr;
    HRESULT hr = Activate(L"Windows.Devices.Bluetooth.BluetoothLEDevice",
                          IID___x_ABI_CWindows_CDevices_CBluetooth_CIBluetoothLEDeviceStatics,
                          reinterpret_cast<void**>(&statics));
    if (FAILED(hr) || !statics) {
        EnterCriticalSection(&g.lock);
        if (g.generation == generation && g.phase == Phase::Connecting) {
            g.phase = Phase::Idle;
        }
        LeaveCriticalSection(&g.lock);
        PostUi(kBleUiIdle, generation, L"Could not open Bluetooth");
        return;
    }

    DeviceAsync* operation = nullptr;
    hr = statics->FromBluetoothAddressAsync(address, &operation);
    statics->Release();
    if (FAILED(hr) || !operation) {
        EnterCriticalSection(&g.lock);
        if (g.generation == generation && g.phase == Phase::Connecting) {
            g.phase = Phase::Idle;
        }
        LeaveCriticalSection(&g.lock);
        PostUi(kBleUiIdle, generation, L"Could not connect");
        return;
    }

    auto* done = new (std::nothrow) OnConnectDone(generation);
    if (!done) {
        operation->Release();
        PostUi(kBleUiIdle, generation, L"Could not connect");
        return;
    }
    hr = operation->put_Completed(done);
    done->Release();
    operation->Release();
    if (FAILED(hr)) {
        EnterCriticalSection(&g.lock);
        if (g.generation == generation && g.phase == Phase::Connecting) {
            g.phase = Phase::Idle;
        }
        LeaveCriticalSection(&g.lock);
        PostUi(kBleUiIdle, generation, L"Could not connect");
    }
}

void DescribeDevice(LeDevice* device, wchar_t* text, size_t count, bool connected) {
    HSTRING name = nullptr;
    wchar_t label[120] = L"Drawing Robot";
    if (SUCCEEDED(device->get_Name(&name)) && name) {
        UINT32 length = 0;
        const wchar_t* raw = WindowsGetStringRawBuffer(name, &length);
        if (raw && length > 0) {
            CopyText(label, 120, raw);
        }
        WindowsDeleteString(name);
    }
    const wchar_t* prefix = connected ? L"Connected: " : L"Found: ";
    wchar_t combined[180] = {};
    CopyText(combined, 180, prefix);
    size_t used = 0;
    while (combined[used] != 0) {
        ++used;
    }
    CopyText(combined + used, 180 - used, label);
    CopyText(text, count, combined);
}

HRESULT OnReceived::Invoke(Watcher*, ReceivedArgs* args) {
    if (!args || !AdvertisementHasRobot(args)) {
        return S_OK;
    }

    UINT64 address = 0;
    if (FAILED(args->get_BluetoothAddress(&address)) || address == 0) {
        return S_OK;
    }

    unsigned generation = 0;
    bool take = false;
    EnterCriticalSection(&g.lock);
    if (g.phase == Phase::Scanning) {
        g.phase = Phase::Connecting;
        g.expectStop = true;
        generation = g.generation;
        take = true;
    }
    LeaveCriticalSection(&g.lock);

    if (!take) {
        return S_OK;
    }
    PostUi(kBleUiConnecting, generation, L"Connecting");
    BeginConnect(address, generation);
    return S_OK;
}

HRESULT OnStopped::Invoke(Watcher*, StoppedArgs* args) {
    bool report = false;
    unsigned generation = 0;
    ABI::Windows::Devices::Bluetooth::BluetoothError error =
        ABI::Windows::Devices::Bluetooth::BluetoothError_Success;
    if (args) {
        args->get_Error(&error);
    }

    EnterCriticalSection(&g.lock);
    if (g.phase == Phase::Scanning && !g.expectStop) {
        g.phase = Phase::Idle;
        generation = g.generation;
        report = true;
    }
    g.expectStop = false;
    LeaveCriticalSection(&g.lock);

    if (report) {
        PostUi(kBleUiIdle, generation, ScanErrorText(error));
    }
    return S_OK;
}

bool StartScanAgain(unsigned generation) {
    EnterCriticalSection(&g.lock);
    if (g.generation != generation || g.triesLeft <= 0 || !g.watcher ||
        (g.phase != Phase::Connecting && g.phase != Phase::Connected)) {
        LeaveCriticalSection(&g.lock);
        return false;
    }
    g.triesLeft -= 1;
    g.phase = Phase::Scanning;
    g.expectStop = false;
    Watcher* watcher = g.watcher;
    watcher->AddRef();
    LeaveCriticalSection(&g.lock);

    watcher->Stop();
    HRESULT hr = watcher->Start();
    watcher->Release();
    if (FAILED(hr)) {
        EnterCriticalSection(&g.lock);
        if (g.generation == generation && g.phase == Phase::Scanning) {
            g.phase = Phase::Idle;
        }
        LeaveCriticalSection(&g.lock);
        return false;
    }
    PostUi(kBleUiScanning, generation, L"Trying again");
    return true;
}

void FailConnect(unsigned generation, const wchar_t* text) {
    LeDevice* device = nullptr;
    IUnknown* service = nullptr;
    IUnknown* session = nullptr;
    EventRegistrationToken token{};
    bool report = false;
    EnterCriticalSection(&g.lock);
    if (g.generation == generation &&
        (g.phase == Phase::Connecting || g.phase == Phase::Connected)) {
        DetachSession(&device, &service, &session, &token);
        report = true;
    }
    LeaveCriticalSection(&g.lock);
    DestroySession(device, service, session, token);
    if (!report) {
        return;
    }
    if (StartScanAgain(generation)) {
        return;
    }
    EnterCriticalSection(&g.lock);
    if (g.generation == generation &&
        (g.phase == Phase::Connecting || g.phase == Phase::Connected)) {
        g.phase = Phase::Idle;
    }
    LeaveCriticalSection(&g.lock);
    PostUi(kBleUiIdle, generation, text);
}

void KeepService(
    unsigned generation,
    ABI::Windows::Devices::Bluetooth::GenericAttributeProfile::IGattDeviceService* service) {
    using GattService3 = ABI::Windows::Devices::Bluetooth::GenericAttributeProfile::IGattDeviceService3;
    using GattSession = ABI::Windows::Devices::Bluetooth::GenericAttributeProfile::IGattSession;

    IUnknown* keptSession = nullptr;
    GattService3* service3 = nullptr;
    if (SUCCEEDED(service->QueryInterface(
            IID___x_ABI_CWindows_CDevices_CBluetooth_CGenericAttributeProfile_CIGattDeviceService3,
            reinterpret_cast<void**>(&service3))) && service3) {
        GattSession* session = nullptr;
        if (SUCCEEDED(service3->get_Session(&session)) && session) {
            session->put_MaintainConnection(TRUE);
            keptSession = session;
        }
        service3->Release();
    }

    bool stored = false;
    LeDevice* device = nullptr;
    EnterCriticalSection(&g.lock);
    if (g.generation == generation && g.phase == Phase::Connecting && g.device) {
        g.service = service;
        service->AddRef();
        g.session = keptSession;
        keptSession = nullptr;
        g.phase = Phase::Connected;
        device = g.device;
        device->AddRef();
        stored = true;
    }
    LeaveCriticalSection(&g.lock);

    if (keptSession) {
        keptSession->Release();
    }
    if (!stored) {
        FailConnect(generation, L"Could not connect");
        return;
    }

    wchar_t text[180] = {};
    DescribeDevice(device, text, 180, true);
    device->Release();
    PostUi(kBleUiConnected, generation, text);
}

void BeginServiceConnect(unsigned generation) {
    LeDevice* device = nullptr;
    EnterCriticalSection(&g.lock);
    if (g.generation == generation && g.phase == Phase::Connecting && g.device) {
        device = g.device;
        device->AddRef();
    }
    LeaveCriticalSection(&g.lock);
    if (!device) {
        return;
    }

    PostUi(kBleUiConnecting, generation, L"Allow the connection on the robot");

    LeDevice3* device3 = nullptr;
    HRESULT hr = device->QueryInterface(kLeDevice3, reinterpret_cast<void**>(&device3));
    device->Release();
    if (FAILED(hr) || !device3) {
        FailConnect(generation, L"Could not open the robot service");
        return;
    }

    ServicesAsync* operation = nullptr;
    hr = device3->lpVtbl->GetGattServicesForUuidWithCacheModeAsync(
        device3,
        kRobotService,
        ABI::Windows::Devices::Bluetooth::BluetoothCacheMode_Uncached,
        &operation);
    device3->lpVtbl->Release(device3);
    if (FAILED(hr) || !operation) {
        FailConnect(generation, L"Could not connect");
        return;
    }

    auto* done = new (std::nothrow) OnServicesDone(generation);
    if (!done) {
        operation->Release();
        FailConnect(generation, L"Could not connect");
        return;
    }
    hr = operation->put_Completed(done);
    done->Release();
    operation->Release();
    if (FAILED(hr)) {
        FailConnect(generation, L"Could not connect");
    }
}

HRESULT OnServicesDone::Invoke(ServicesAsync* operation, AsyncStatus status) {
    using GattResult = ABI::Windows::Devices::Bluetooth::GenericAttributeProfile::IGattDeviceServicesResult;
    using GattService = ABI::Windows::Devices::Bluetooth::GenericAttributeProfile::IGattDeviceService;
    using GattStatus = ABI::Windows::Devices::Bluetooth::GenericAttributeProfile::GattCommunicationStatus;
    using ServiceView = ABI::Windows::Foundation::Collections::IVectorView<
        ABI::Windows::Devices::Bluetooth::GenericAttributeProfile::GattDeviceService*>;

    GattResult* result = nullptr;
    if (status == ::Completed && operation) {
        operation->GetResults(&result);
    }

    GattService* service = nullptr;
    const wchar_t* failure = L"Could not reach the robot";
    if (result) {
        GattStatus comm = ABI::Windows::Devices::Bluetooth::GenericAttributeProfile::GattCommunicationStatus_Unreachable;
        result->get_Status(&comm);
        if (comm == ABI::Windows::Devices::Bluetooth::GenericAttributeProfile::GattCommunicationStatus_Success) {
            ServiceView* services = nullptr;
            if (SUCCEEDED(result->get_Services(&services)) && services) {
                UINT32 count = 0;
                services->get_Size(&count);
                if (count > 0) {
                    services->GetAt(0, &service);
                }
                services->Release();
            }
        } else if (comm == ABI::Windows::Devices::Bluetooth::GenericAttributeProfile::GattCommunicationStatus_AccessDenied) {
            failure = L"Windows blocked Bluetooth access";
        }
        result->Release();
    }

    if (!service) {
        FailConnect(generation_, failure);
        return S_OK;
    }
    KeepService(generation_, service);
    service->Release();
    return S_OK;
}

HRESULT OnConnectDone::Invoke(DeviceAsync* operation, AsyncStatus status) {
    LeDevice* device = nullptr;
    if (status == ::Completed && operation) {
        operation->GetResults(&device);
    }

    bool accept = false;
    bool failed = false;
    EnterCriticalSection(&g.lock);
    if (g.generation == generation_ && g.phase == Phase::Connecting && device) {
        g.device = device;
        accept = true;
        device = nullptr;
    } else if (g.generation == generation_ && g.phase == Phase::Connecting) {
        failed = true;
    }
    LeDevice* held = accept ? g.device : nullptr;
    if (held) {
        held->AddRef();
    }
    LeaveCriticalSection(&g.lock);

    if (device) {
        IUnknown* extra = device;
        CloseAndRelease(extra);
    }

    if (!accept) {
        if (held) {
            held->Release();
        }
        if (failed && !StartScanAgain(generation_)) {
            EnterCriticalSection(&g.lock);
            if (g.generation == generation_ && g.phase == Phase::Connecting) {
                g.phase = Phase::Idle;
            }
            LeaveCriticalSection(&g.lock);
            PostUi(kBleUiIdle, generation_, L"Could not connect");
        }
        return S_OK;
    }

    auto* link = new (std::nothrow) OnLink();
    if (link) {
        EventRegistrationToken token{};
        if (SUCCEEDED(held->add_ConnectionStatusChanged(link, &token))) {
            EnterCriticalSection(&g.lock);
            if (g.generation == generation_ && g.device == held) {
                g.linkToken = token;
            } else if (g.device) {
                g.device->remove_ConnectionStatusChanged(token);
            } else {
                held->remove_ConnectionStatusChanged(token);
            }
            LeaveCriticalSection(&g.lock);
        }
        link->Release();
    }

    held->Release();
    BeginServiceConnect(generation_);
    return S_OK;
}

HRESULT OnLink::Invoke(LeDevice* sender, IInspectable*) {
    if (!sender) {
        return S_OK;
    }
    ABI::Windows::Devices::Bluetooth::BluetoothConnectionStatus connection =
        ABI::Windows::Devices::Bluetooth::BluetoothConnectionStatus_Disconnected;
    sender->get_ConnectionStatus(&connection);

    unsigned generation = 0;
    bool live = false;
    EnterCriticalSection(&g.lock);
    live = g.phase == Phase::Connected && g.device == sender;
    generation = g.generation;
    if (live && connection == ABI::Windows::Devices::Bluetooth::BluetoothConnectionStatus_Disconnected) {
        g.phase = Phase::Idle;
    }
    LeaveCriticalSection(&g.lock);
    if (!live) {
        return S_OK;
    }

    if (connection == ABI::Windows::Devices::Bluetooth::BluetoothConnectionStatus_Connected) {
        wchar_t text[180] = {};
        DescribeDevice(sender, text, 180, true);
        PostUi(kBleUiConnected, generation, text);
    } else {
        PostUi(kBleUiIdle, generation, L"Disconnected");
    }
    return S_OK;
}

bool ConfigureWatcher(Watcher* watcher) {
    using ABI::Windows::Devices::Bluetooth::Advertisement::BluetoothLEScanningMode_Active;

    if (FAILED(watcher->put_ScanningMode(BluetoothLEScanningMode_Active))) {
        return false;
    }
    // No hardware filter, Windows would drop adverts it has not cached yet
    watcher->put_SignalStrengthFilter(nullptr);
    watcher->put_AdvertisementFilter(nullptr);

    auto* received = new (std::nothrow) OnReceived();
    auto* stopped = new (std::nothrow) OnStopped();
    if (!received || !stopped) {
        delete received;
        delete stopped;
        return false;
    }
    HRESULT hr = watcher->add_Received(received, &g.receivedToken);
    HRESULT stoppedHr = watcher->add_Stopped(stopped, &g.stoppedToken);
    received->Release();
    stopped->Release();
    return SUCCEEDED(hr) && SUCCEEDED(stoppedHr);
}

bool EnsureWatcher() {
    if (g.watcher) {
        return true;
    }
    IInspectable* instance = nullptr;
    HSTRING name = nullptr;
    const wchar_t* className = L"Windows.Devices.Bluetooth.Advertisement.BluetoothLEAdvertisementWatcher";
    HRESULT hr = WindowsCreateString(className, static_cast<UINT32>(wcslen(className)), &name);
    if (FAILED(hr)) {
        return false;
    }
    hr = RoActivateInstance(name, &instance);
    WindowsDeleteString(name);
    if (FAILED(hr) || !instance) {
        return false;
    }
    Watcher* watcher = nullptr;
    hr = instance->QueryInterface(
        IID___x_ABI_CWindows_CDevices_CBluetooth_CAdvertisement_CIBluetoothLEAdvertisementWatcher,
        reinterpret_cast<void**>(&watcher));
    instance->Release();
    if (FAILED(hr) || !watcher) {
        return false;
    }
    if (!ConfigureWatcher(watcher)) {
        watcher->Release();
        return false;
    }
    g.watcher = watcher;
    return true;
}

using GattChar = ABI::Windows::Devices::Bluetooth::GenericAttributeProfile::IGattCharacteristic;
using WriteAsync = ABI::Windows::Foundation::IAsyncOperation<
    ABI::Windows::Devices::Bluetooth::GenericAttributeProfile::GattCommunicationStatus>;
using WriteHandler = ABI::Windows::Foundation::IAsyncOperationCompletedHandler<
    ABI::Windows::Devices::Bluetooth::GenericAttributeProfile::GattCommunicationStatus>;
using CharsAsync = ABI::Windows::Foundation::IAsyncOperation<
    ABI::Windows::Devices::Bluetooth::GenericAttributeProfile::GattCharacteristicsResult*>;
using CharsHandler = ABI::Windows::Foundation::IAsyncOperationCompletedHandler<
    ABI::Windows::Devices::Bluetooth::GenericAttributeProfile::GattCharacteristicsResult*>;

class OnWriteDone : public Handler<WriteHandler> {
public:
    OnWriteDone(GattChar* characteristic, size_t at, size_t count)
        : characteristic_(characteristic), at_(at), count_(count) {
        characteristic_->AddRef();
    }

    ~OnWriteDone() override {
        if (characteristic_) {
            characteristic_->Release();
        }
    }

    HRESULT STDMETHODCALLTYPE Invoke(WriteAsync* operation, AsyncStatus status) override;

protected:
    REFIID HandlerIid() const override {
        return IID___FIAsyncOperationCompletedHandler_1_GattCommunicationStatus;
    }

private:
    GattChar* characteristic_;
    size_t at_;
    size_t count_;
};

class OnCharsDone : public Handler<CharsHandler> {
public:
    explicit OnCharsDone(unsigned generation) : generation_(generation) {}

    HRESULT STDMETHODCALLTYPE Invoke(CharsAsync* operation, AsyncStatus status) override;

protected:
    REFIID HandlerIid() const override {
        return IID___FIAsyncOperationCompletedHandler_1_Windows__CDevices__CBluetooth__CGenericAttributeProfile__CGattCharacteristicsResult;
    }

private:
    unsigned generation_;
};

void FinishPlot(bool ok, const wchar_t* text) {
    unsigned generation = 0;
    bool post = false;
    bool cancelled = false;
    EnterCriticalSection(&g.lock);
    if (g.plotting) {
        cancelled = g.plotCancel;
        g.plotting = false;
        g.plotCancel = false;
        g.plot.clear();
        g.plotAt = 0;
        g.plotChunk = 0;
        g.plotPosted = -1;
        if (g.plotChar) {
            if (g.plotNotifyToken.value != 0) {
                g.plotChar->remove_ValueChanged(g.plotNotifyToken);
                g.plotNotifyToken.value = 0;
            }
            g.plotChar->Release();
            g.plotChar = nullptr;
        }
        generation = g.generation;
        post = true;
    }
    LeaveCriticalSection(&g.lock);
    if (post) {
        const wchar_t* shown = ok && cancelled ? L"Cancelled" : text;
        PostUi(ok ? kBleUiSent : kBleUiSendFailed, generation, shown);
    }
}

void RequestPlotCancel() {
    unsigned generation = 0;
    bool post = false;
    EnterCriticalSection(&g.lock);
    if (g.plotting && !g.plotCancel) {
        size_t keep = g.plotAt + g.plotChunk;
        if (keep > g.plot.size()) {
            keep = g.plot.size();
        }
        g.plot.resize(keep);
        g.plot += "\nM2\n";
        g.plotCancel = true;
        generation = g.generation;
        post = true;
    }
    LeaveCriticalSection(&g.lock);
    if (post) {
        PostUi(kBleUiSending, generation, L"Cancelling");
    }
}

bool MakeBuffer(const uint8_t* data, size_t count, ABI::Windows::Storage::Streams::IBuffer** out) {
    *out = nullptr;
    using Factory = ABI::Windows::Storage::Streams::IBufferFactory;
    using Buffer = ABI::Windows::Storage::Streams::IBuffer;
    Factory* factory = nullptr;
    HRESULT hr = Activate(RuntimeClass_Windows_Storage_Streams_Buffer,
                          IID___x_ABI_CWindows_CStorage_CStreams_CIBufferFactory,
                          reinterpret_cast<void**>(&factory));
    if (FAILED(hr) || !factory) {
        return false;
    }
    Buffer* buffer = nullptr;
    hr = factory->Create(static_cast<UINT32>(count), &buffer);
    factory->Release();
    if (FAILED(hr) || !buffer) {
        return false;
    }
    Windows::Storage::Streams::IBufferByteAccess* bytes = nullptr;
    hr = buffer->QueryInterface(IID___x_Windows_CStorage_CStreams_CIBufferByteAccess,
                                reinterpret_cast<void**>(&bytes));
    if (FAILED(hr) || !bytes) {
        buffer->Release();
        return false;
    }
    byte* dest = nullptr;
    hr = bytes->Buffer(&dest);
    bytes->Release();
    if (FAILED(hr) || !dest) {
        buffer->Release();
        return false;
    }
    std::memcpy(dest, data, count);
    buffer->put_Length(static_cast<UINT32>(count));
    *out = buffer;
    return true;
}

void StartPlotWrite();

HRESULT OnWriteDone::Invoke(WriteAsync* operation, AsyncStatus status) {
    using GattStatus = ABI::Windows::Devices::Bluetooth::GenericAttributeProfile::GattCommunicationStatus;
    GattStatus result = ABI::Windows::Devices::Bluetooth::GenericAttributeProfile::GattCommunicationStatus_Unreachable;
    if (status == ::Completed && operation) {
        operation->GetResults(&result);
    }
    const bool wrote = result == ABI::Windows::Devices::Bluetooth::GenericAttributeProfile::GattCommunicationStatus_Success;
    bool cont = false;
    bool done = false;
    int percent = 0;
    unsigned generation = 0;
    EnterCriticalSection(&g.lock);
    if (wrote && g.plotting && g.plotAt == at_) {
        g.plotChunk = 0;
        g.plotAt += count_;
        if (g.plotAt >= g.plot.size()) {
            done = true;
        } else {
            cont = true;
            if (!g.plot.empty()) {
                percent = static_cast<int>((g.plotAt * 100) / g.plot.size());
            }
        }
    }
    generation = g.generation;
    const bool report = cont && percent >= g.plotPosted + 10;
    if (report) {
        g.plotPosted = percent;
    }
    LeaveCriticalSection(&g.lock);

    if (!wrote) {
        FinishPlot(false, L"The robot did not take the plot");
        return S_OK;
    }
    if (done) {
        FinishPlot(true, L"Sent");
        return S_OK;
    }
    if (report) {
        wchar_t text[64];
        swprintf(text, 64, L"Sending  %d%%", percent);
        PostUi(kBleUiSending, generation, text);
    }
    if (cont) {
        StartPlotWrite();
    }
    return S_OK;
}

void StartPlotWrite() {
    uint8_t bytes[20];
    size_t count = 0;
    size_t at = 0;
    GattChar* characteristic = nullptr;
    bool finished = false;
    EnterCriticalSection(&g.lock);
    if (g.plotting && g.plotChar && g.plotAt < g.plot.size()) {
        count = g.plot.size() - g.plotAt;
        if (count > 20) {
            count = 20;
        }
        std::memcpy(bytes, g.plot.data() + g.plotAt, count);
        at = g.plotAt;
        g.plotChunk = count;
        characteristic = g.plotChar;
        characteristic->AddRef();
    } else {
        finished = g.plotting && g.plotAt >= g.plot.size();
    }
    LeaveCriticalSection(&g.lock);
    if (!characteristic) {
        if (finished) {
            FinishPlot(true, L"Sent");
        }
        return;
    }

    ABI::Windows::Storage::Streams::IBuffer* buffer = nullptr;
    if (!MakeBuffer(bytes, count, &buffer)) {
        characteristic->Release();
        FinishPlot(false, L"Could not send the plot");
        return;
    }

    WriteAsync* operation = nullptr;
    HRESULT hr = characteristic->WriteValueWithOptionAsync(
        buffer,
        ABI::Windows::Devices::Bluetooth::GenericAttributeProfile::GattWriteOption_WriteWithResponse,
        &operation);
    buffer->Release();
    if (FAILED(hr) || !operation) {
        characteristic->Release();
        FinishPlot(false, L"Could not send the plot");
        return;
    }

    auto* done = new (std::nothrow) OnWriteDone(characteristic, at, count);
    characteristic->Release();
    if (!done) {
        operation->Release();
        FinishPlot(false, L"Could not send the plot");
        return;
    }
    hr = operation->put_Completed(done);
    done->Release();
    operation->Release();
    if (FAILED(hr)) {
        FinishPlot(false, L"Could not send the plot");
    }
}

using PlotNoteHandler = ABI::Windows::Foundation::ITypedEventHandler<
    ABI::Windows::Devices::Bluetooth::GenericAttributeProfile::GattCharacteristic*,
    ABI::Windows::Devices::Bluetooth::GenericAttributeProfile::GattValueChangedEventArgs*>;
using PlotNoteArgs = ABI::Windows::Devices::Bluetooth::GenericAttributeProfile::IGattValueChangedEventArgs;

class OnCccdDone : public Handler<WriteHandler> {
public:
    HRESULT STDMETHODCALLTYPE Invoke(WriteAsync*, AsyncStatus) override {
        return S_OK;
    }

protected:
    REFIID HandlerIid() const override {
        return IID___FIAsyncOperationCompletedHandler_1_GattCommunicationStatus;
    }
};

class OnPlotNotify : public Handler<PlotNoteHandler> {
public:
    HRESULT STDMETHODCALLTYPE Invoke(GattChar*, PlotNoteArgs* args) override {
        if (!args) {
            return S_OK;
        }
        ABI::Windows::Storage::Streams::IBuffer* buffer = nullptr;
        if (FAILED(args->get_CharacteristicValue(&buffer)) || !buffer) {
            return S_OK;
        }
        UINT32 length = 0;
        buffer->get_Length(&length);
        Windows::Storage::Streams::IBufferByteAccess* bytes = nullptr;
        byte* data = nullptr;
        bool cancel = false;
        if (length > 0 &&
            SUCCEEDED(buffer->QueryInterface(IID___x_Windows_CStorage_CStreams_CIBufferByteAccess,
                                             reinterpret_cast<void**>(&bytes))) &&
            bytes && SUCCEEDED(bytes->Buffer(&data)) && data) {
            for (UINT32 i = 0; i + 1 < length; ++i) {
                if (data[i] == 'M' && data[i + 1] == '2') {
                    cancel = true;
                    break;
                }
            }
        }
        if (bytes) {
            bytes->Release();
        }
        buffer->Release();
        if (cancel) {
            RequestPlotCancel();
        }
        return S_OK;
    }

protected:
    REFIID HandlerIid() const override {
        return IID___FITypedEventHandler_2_Windows__CDevices__CBluetooth__CGenericAttributeProfile__CGattCharacteristic_Windows__CDevices__CBluetooth__CGenericAttributeProfile__CGattValueChangedEventArgs;
    }
};

void ArmPlotNotify(GattChar* characteristic) {
    auto* handler = new (std::nothrow) OnPlotNotify();
    if (!handler) {
        return;
    }
    EventRegistrationToken token{};
    HRESULT hr = characteristic->add_ValueChanged(handler, &token);
    handler->Release();
    if (SUCCEEDED(hr)) {
        EnterCriticalSection(&g.lock);
        if (g.plotChar == characteristic) {
            g.plotNotifyToken = token;
        }
        LeaveCriticalSection(&g.lock);
    }

    WriteAsync* operation = nullptr;
    hr = characteristic->WriteClientCharacteristicConfigurationDescriptorAsync(
        ABI::Windows::Devices::Bluetooth::GenericAttributeProfile::GattClientCharacteristicConfigurationDescriptorValue_Notify,
        &operation);
    if (FAILED(hr) || !operation) {
        return;
    }
    auto* done = new (std::nothrow) OnCccdDone();
    if (done) {
        operation->put_Completed(done);
        done->Release();
    }
    operation->Release();
}

HRESULT OnCharsDone::Invoke(CharsAsync* operation, AsyncStatus status) {
    using GattResult = ABI::Windows::Devices::Bluetooth::GenericAttributeProfile::IGattCharacteristicsResult;
    using GattStatus = ABI::Windows::Devices::Bluetooth::GenericAttributeProfile::GattCommunicationStatus;
    using CharView = ABI::Windows::Foundation::Collections::IVectorView<
        ABI::Windows::Devices::Bluetooth::GenericAttributeProfile::GattCharacteristic*>;

    GattResult* result = nullptr;
    if (status == ::Completed && operation) {
        operation->GetResults(&result);
    }
    GattChar* characteristic = nullptr;
    if (result) {
        GattStatus comm = ABI::Windows::Devices::Bluetooth::GenericAttributeProfile::GattCommunicationStatus_Unreachable;
        result->get_Status(&comm);
        if (comm == ABI::Windows::Devices::Bluetooth::GenericAttributeProfile::GattCommunicationStatus_Success) {
            CharView* chars = nullptr;
            if (SUCCEEDED(result->get_Characteristics(&chars)) && chars) {
                UINT32 count = 0;
                chars->get_Size(&count);
                if (count > 0) {
                    chars->GetAt(0, &characteristic);
                }
                chars->Release();
            }
        }
        result->Release();
    }

    bool start = false;
    EnterCriticalSection(&g.lock);
    if (characteristic && g.plotting && g.generation == generation_ && !g.plotChar) {
        g.plotChar = characteristic;
        characteristic = nullptr;
        start = true;
    }
    LeaveCriticalSection(&g.lock);
    if (characteristic) {
        characteristic->Release();
    }
    if (!start) {
        FinishPlot(false, L"Could not open the plot channel");
        return S_OK;
    }
    GattChar* armed = nullptr;
    EnterCriticalSection(&g.lock);
    if (g.plotChar) {
        armed = g.plotChar;
        armed->AddRef();
    }
    LeaveCriticalSection(&g.lock);
    if (armed) {
        ArmPlotNotify(armed);
        armed->Release();
    }
    StartPlotWrite();
    return S_OK;
}

void BeginPlot(unsigned generation) {
    IUnknown* serviceUnknown = nullptr;
    EnterCriticalSection(&g.lock);
    if (g.plotting && g.generation == generation && g.service) {
        serviceUnknown = g.service;
        serviceUnknown->AddRef();
    }
    LeaveCriticalSection(&g.lock);
    if (!serviceUnknown) {
        FinishPlot(false, L"The plotter is not connected");
        return;
    }

    using GattService3 = ABI::Windows::Devices::Bluetooth::GenericAttributeProfile::IGattDeviceService3;
    GattService3* service = nullptr;
    HRESULT hr = serviceUnknown->QueryInterface(
        IID___x_ABI_CWindows_CDevices_CBluetooth_CGenericAttributeProfile_CIGattDeviceService3,
        reinterpret_cast<void**>(&service));
    serviceUnknown->Release();
    if (FAILED(hr) || !service) {
        FinishPlot(false, L"Could not open the plot channel");
        return;
    }

    CharsAsync* operation = nullptr;
    hr = service->GetCharacteristicsForUuidWithCacheModeAsync(
        kRobotChar,
        ABI::Windows::Devices::Bluetooth::BluetoothCacheMode_Uncached,
        &operation);
    service->Release();
    if (FAILED(hr) || !operation) {
        FinishPlot(false, L"Could not open the plot channel");
        return;
    }
    auto* done = new (std::nothrow) OnCharsDone(generation);
    if (!done) {
        operation->Release();
        FinishPlot(false, L"Could not open the plot channel");
        return;
    }
    hr = operation->put_Completed(done);
    done->Release();
    operation->Release();
    if (FAILED(hr)) {
        FinishPlot(false, L"Could not open the plot channel");
    }
}

}  // namespace

void BleSendGcode(const char* text) {
    if (!g.lockReady || !text || text[0] == 0) {
        return;
    }
    unsigned generation = 0;
    bool start = false;
    EnterCriticalSection(&g.lock);
    generation = g.generation;
    if (g.phase == Phase::Connected && g.service && !g.plotting) {
        g.plot.assign(text);
        g.plotAt = 0;
        g.plotPosted = 0;
        g.plotting = true;
        start = true;
    }
    LeaveCriticalSection(&g.lock);
    if (!start) {
        PostUi(kBleUiSendFailed, generation, L"The plotter is not connected");
        return;
    }
    PostUi(kBleUiSending, generation, L"Sending");
    BeginPlot(generation);
}

void BleCancelPlot() {
    if (!g.lockReady) {
        return;
    }
    RequestPlotCancel();
}

bool BleOnMessage(int kind, unsigned generation) {
    if (!g.lockReady) {
        return false;
    }

    Watcher* watcher = nullptr;
    LeDevice* device = nullptr;
    IUnknown* service = nullptr;
    IUnknown* session = nullptr;
    EventRegistrationToken token{};
    EnterCriticalSection(&g.lock);
    if (g.generation != generation) {
        LeaveCriticalSection(&g.lock);
        return false;
    }
    if (kind == kBleUiConnecting && g.watcher) {
        g.expectStop = true;
        watcher = g.watcher;
        watcher->AddRef();
    } else if (kind == kBleUiIdle) {
        DetachSession(&device, &service, &session, &token);
    }
    LeaveCriticalSection(&g.lock);

    if (watcher) {
        watcher->Stop();
        watcher->Release();
    }
    DestroySession(device, service, session, token);
    return true;
}

void BleConnectClicked(HWND hwnd) {
    if (!g.lockReady) {
        InitializeCriticalSection(&g.lock);
        g.lockReady = true;
    }

    EnterCriticalSection(&g.lock);
    g.hwnd = hwnd;
    Phase phase = g.phase;
    LeaveCriticalSection(&g.lock);

    if (phase != Phase::Idle) {
        EnterCriticalSection(&g.lock);
        g.triesLeft = 0;
        LeaveCriticalSection(&g.lock);
        unsigned generation = 0;
        Watcher* watcher = nullptr;
        LeDevice* device = nullptr;
        IUnknown* service = nullptr;
        IUnknown* session = nullptr;
        EventRegistrationToken token{};
        EnterCriticalSection(&g.lock);
        g.expectStop = true;
        if (g.watcher) {
            watcher = g.watcher;
            watcher->AddRef();
        }
        DetachSession(&device, &service, &session, &token);
        g.phase = Phase::Idle;
        generation = ++g.generation;
        LeaveCriticalSection(&g.lock);
        if (watcher) {
            watcher->Stop();
            watcher->Release();
        }
        DestroySession(device, service, session, token);
        PostUi(kBleUiIdle, generation, L"");
        return;
    }

    if (!EnsureWinrt()) {
        unsigned generation = 0;
        EnterCriticalSection(&g.lock);
        generation = g.generation;
        LeaveCriticalSection(&g.lock);
        PostUi(kBleUiIdle, generation, L"Bluetooth LE is not available");
        return;
    }

    EnterCriticalSection(&g.lock);
    bool ready = EnsureWatcher();
    unsigned generation = ++g.generation;
    if (ready) {
        g.phase = Phase::Scanning;
        g.expectStop = false;
        g.triesLeft = 4;
    }
    Watcher* watcher = g.watcher;
    if (watcher) {
        watcher->AddRef();
    }
    LeaveCriticalSection(&g.lock);

    if (!ready || !watcher) {
        PostUi(kBleUiIdle, generation, L"Bluetooth LE is not available");
        return;
    }

    HRESULT hr = watcher->Start();
    watcher->Release();
    if (FAILED(hr)) {
        EnterCriticalSection(&g.lock);
        if (g.generation == generation) {
            g.phase = Phase::Idle;
        }
        LeaveCriticalSection(&g.lock);
        wchar_t text[180] = {};
        swprintf(text, 180, L"Scan failed (%08X)", static_cast<unsigned>(hr));
        PostUi(kBleUiIdle, generation, text);
        return;
    }
    PostUi(kBleUiScanning, generation, kScanText);
}

void BleShutdown() {
    if (!g.lockReady) {
        return;
    }
    Watcher* watcher = nullptr;
    LeDevice* device = nullptr;
    IUnknown* service = nullptr;
    IUnknown* session = nullptr;
    EventRegistrationToken token{};
    EnterCriticalSection(&g.lock);
    g.hwnd = nullptr;
    g.expectStop = true;
    g.phase = Phase::Idle;
    ++g.generation;
    watcher = g.watcher;
    g.watcher = nullptr;
    DetachSession(&device, &service, &session, &token);
    LeaveCriticalSection(&g.lock);
    if (watcher) {
        watcher->Stop();
        watcher->Release();
    }
    DestroySession(device, service, session, token);
    if (g.winrtReady) {
        RoUninitialize();
        g.winrtReady = false;
    }
}
