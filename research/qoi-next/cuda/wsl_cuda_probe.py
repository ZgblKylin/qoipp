#!/usr/bin/env python3
"""WSL CUDA driver-API probe (ctypes, no CUDA toolkit required).

Queries libcuda.so.1 under WSL and, when a PTX file is supplied, loads it with
cuModuleLoadData and runs one kernel through cuLaunchKernel to prove that
device execution works without nvcc/cudart inside WSL.
"""
import ctypes
import os
import sys

libcuda = ctypes.CDLL("libcuda.so.1")

def ck(res, what):
    if res != 0:
        raise RuntimeError(f"{what} failed: CUresult={res}")
    return res

def main():
    ck(libcuda.cuInit(0), "cuInit")
    ver = ctypes.c_int()
    ck(libcuda.cuDriverGetVersion(ctypes.byref(ver)), "cuDriverGetVersion")
    print(f"cuInit=0 driver_version={ver.value} (={ver.value // 1000}.{(ver.value % 100) // 10})")
    count = ctypes.c_int()
    ck(libcuda.cuDeviceGetCount(ctypes.byref(count)), "cuDeviceGetCount")
    print(f"device_count={count.value}")
    for i in range(count.value):
        dev = ctypes.c_int()
        ck(libcuda.cuDeviceGet(ctypes.byref(dev), i), "cuDeviceGet")
        name = ctypes.create_string_buffer(256)
        ck(libcuda.cuDeviceGetName(name, 256, dev), "cuDeviceGetName")
        total = ctypes.c_size_t()
        ck(libcuda.cuDeviceTotalMem_v2(ctypes.byref(total), dev), "cuDeviceTotalMem_v2")
        cc_major = ctypes.c_int(); cc_minor = ctypes.c_int()
        # CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MAJOR=75, MINOR=76
        ck(libcuda.cuDeviceGetAttribute(ctypes.byref(cc_major), 75, dev), "cc major")
        ck(libcuda.cuDeviceGetAttribute(ctypes.byref(cc_minor), 76, dev), "cc minor")
        sms = ctypes.c_int()
        ck(libcuda.cuDeviceGetAttribute(ctypes.byref(sms), 16, dev), "SM count")
        print(f"device {i}: name={name.value.decode()} cc={cc_major.value}.{cc_minor.value} SMs={sms.value} total_mem={total.value}")
    dev = ctypes.c_int()
    ck(libcuda.cuDeviceGet(ctypes.byref(dev), 0), "cuDeviceGet(0)")
    ctx = ctypes.c_void_p()
    ck(libcuda.cuDevicePrimaryCtxRetain(ctypes.byref(ctx), dev), "cuDevicePrimaryCtxRetain")
    ck(libcuda.cuCtxSetCurrent(ctx), "cuCtxSetCurrent")
    free_b = ctypes.c_size_t(); total_b = ctypes.c_size_t()
    ck(libcuda.cuMemGetInfo_v2(ctypes.byref(free_b), ctypes.byref(total_b)), "cuMemGetInfo_v2")
    print(f"primary_ctx retained, free_mem={free_b.value} total_mem={total_b.value}")
    ptx_path = sys.argv[1] if len(sys.argv) > 1 else None
    if ptx_path:
        data = open(ptx_path, "rb").read()
        mod = ctypes.c_void_p()
        ck(libcuda.cuModuleLoadData(ctypes.byref(mod), ctypes.c_char_p(data)), "cuModuleLoadData")
        print(f"cuModuleLoadData({os.path.basename(ptx_path)}, {len(data)} bytes): ok")
        fn = ctypes.c_void_p()
        ck(libcuda.cuModuleGetFunction(ctypes.byref(fn), mod, b"wsl_smoke_kernel"), "cuModuleGetFunction")
        n = 1024
        dptr = ctypes.c_uint64()
        ck(libcuda.cuMemAlloc_v2(ctypes.byref(dptr), ctypes.c_size_t(n * 4)), "cuMemAlloc_v2")
        host = (ctypes.c_int * n)(*range(n))
        ck(libcuda.cuMemcpyHtoD_v2(dptr, host, ctypes.c_size_t(n * 4)), "cuMemcpyHtoD_v2")
        n_arg = ctypes.c_int(n)
        args = (ctypes.c_void_p * 2)(ctypes.cast(ctypes.byref(dptr), ctypes.c_void_p), ctypes.cast(ctypes.byref(n_arg), ctypes.c_void_p))
        ck(libcuda.cuLaunchKernel(fn, 4, 1, 1, 256, 1, 1, 0, None, args, None), "cuLaunchKernel")
        ck(libcuda.cuCtxSynchronize(), "cuCtxSynchronize")
        out = (ctypes.c_int * n)()
        ck(libcuda.cuMemcpyDtoH_v2(out, dptr, ctypes.c_size_t(n * 4)), "cuMemcpyDtoH_v2")
        bad = sum(1 for i in range(n) if out[i] != i + 1)
        print(f"PTX kernel wsl_smoke_kernel(n={n}): mismatches={bad} -> {'PASS' if bad == 0 else 'FAIL'}")
        libcuda.cuMemFree_v2(dptr)
        libcuda.cuModuleUnload(mod)
    libcuda.cuDevicePrimaryCtxRelease_v2(dev) if hasattr(libcuda, "cuDevicePrimaryCtxRelease_v2") else None
    return 0

if __name__ == "__main__":
    sys.exit(main())
