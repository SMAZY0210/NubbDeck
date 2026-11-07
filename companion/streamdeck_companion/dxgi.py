"""Windows' list of graphics adapters (DXGI): each one's name, video memory and LUID.

The LUID is how Windows' GPU performance counters name an adapter ("luid_0x00000000_0x0000D1A3"),
so this is what ties a load figure to a GPU's name, whoever made it.
"""
import ctypes
from ctypes import wintypes


class LUID(ctypes.Structure):
    _fields_ = [("LowPart", wintypes.DWORD), ("HighPart", wintypes.LONG)]


class DXGI_ADAPTER_DESC1(ctypes.Structure):
    _fields_ = [("Description", wintypes.WCHAR * 128), ("VendorId", wintypes.UINT), ("DeviceId", wintypes.UINT),
                ("SubSysId", wintypes.UINT), ("Revision", wintypes.UINT), ("DedicatedVideoMemory", ctypes.c_size_t),
                ("DedicatedSystemMemory", ctypes.c_size_t), ("SharedSystemMemory", ctypes.c_size_t),
                ("AdapterLuid", LUID), ("Flags", wintypes.UINT)]


DXGI_ADAPTER_FLAG_SOFTWARE = 2
VENDORS = {0x10DE: "nvidia", 0x1002: "amd", 0x1022: "amd", 0x8086: "intel", 0x5143: "qualcomm", 0x4D4F4351: "qualcomm"}


def adapters():
    """[{name, vendor, vram_gb, luid}] for each real (not software) adapter; [] if DXGI isn't there."""
    try:
        dxgi = ctypes.WinDLL("dxgi")
    except OSError:
        return []
    # IID_IDXGIFactory1 = {770aae78-f26f-4dba-a829-253c83d1b387}
    iid = (ctypes.c_byte * 16).from_buffer_copy(bytes.fromhex("78ae0a776ff2ba4da829253c83d1b387"))
    factory = ctypes.c_void_p()
    if dxgi.CreateDXGIFactory1(ctypes.byref(iid), ctypes.byref(factory)) != 0:
        return []

    def vcall(obj, index, restype, *args):
        vtable = ctypes.cast(ctypes.cast(obj, ctypes.POINTER(ctypes.c_void_p))[0], ctypes.POINTER(ctypes.c_void_p))
        fn = ctypes.WINFUNCTYPE(restype, ctypes.c_void_p, *[type(a) for a in args])(vtable[index])
        return fn(obj, *args)

    out = []
    i = 0
    while True:
        adapter = ctypes.c_void_p()
        # IDXGIFactory1::EnumAdapters1 is method 12 (IUnknown 3 + IDXGIObject 4 + IDXGIFactory 5)
        if vcall(factory, 12, ctypes.c_long, ctypes.c_uint(i), ctypes.c_void_p(ctypes.addressof(adapter))) != 0:
            break
        desc = DXGI_ADAPTER_DESC1()
        # IDXGIAdapter1::GetDesc1 is method 10 (IUnknown 3 + IDXGIObject 4 + IDXGIAdapter 3)
        if vcall(adapter, 10, ctypes.c_long, ctypes.c_void_p(ctypes.addressof(desc))) == 0 and not desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE:
            luid = f"0x{desc.AdapterLuid.HighPart & 0xFFFFFFFF:08X}_0x{desc.AdapterLuid.LowPart:08X}"
            out.append({"name": desc.Description.strip(), "vendor": VENDORS.get(desc.VendorId, "other"),
                        "vram_gb": desc.DedicatedVideoMemory / 1024 ** 3, "luid": luid})
        vcall(adapter, 2, ctypes.c_ulong)   # Release
        i += 1
    vcall(factory, 2, ctypes.c_ulong)
    return out
