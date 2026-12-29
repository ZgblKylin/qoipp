#!/usr/bin/env python3
"""Run the clang-generated qn_left_prefix16 PTX via WSL libcuda driver API."""
import ctypes, os, sys
libcuda = ctypes.CDLL('libcuda.so.1')
def ck(res, what):
    if res != 0: raise RuntimeError(f'{what} failed: CUresult={res}')
    return res
def main():
    ptx_path = sys.argv[1]
    ck(libcuda.cuInit(0), 'cuInit')
    dev = ctypes.c_int(); ck(libcuda.cuDeviceGet(ctypes.byref(dev), 0), 'cuDeviceGet')
    ctx = ctypes.c_void_p(); ck(libcuda.cuDevicePrimaryCtxRetain(ctypes.byref(ctx), dev), 'cuDevicePrimaryCtxRetain')
    ck(libcuda.cuCtxSetCurrent(ctx), 'cuCtxSetCurrent')
    name = ctypes.create_string_buffer(256); ck(libcuda.cuDeviceGetName(name, 256, dev), 'cuDeviceGetName')
    ver = ctypes.c_int(); ck(libcuda.cuDriverGetVersion(ctypes.byref(ver)), 'cuDriverGetVersion')
    data = open(ptx_path, 'rb').read()
    mod = ctypes.c_void_p(); ck(libcuda.cuModuleLoadData(ctypes.byref(mod), ctypes.c_char_p(data)), 'cuModuleLoadData')
    fn = ctypes.c_void_p(); ck(libcuda.cuModuleGetFunction(ctypes.byref(fn), mod, b'qn_left_prefix16'), 'cuModuleGetFunction')
    n = 32; prev = 0x7f
    inp = [((i * 37 + 11) & 0xFF) for i in range(n)]
    h_in = (ctypes.c_ubyte * n)(*inp); h_out = (ctypes.c_ubyte * n)()
    d_in = ctypes.c_uint64(); d_out = ctypes.c_uint64()
    ck(libcuda.cuMemAlloc_v2(ctypes.byref(d_in), ctypes.c_size_t(n)), 'cuMemAlloc in')
    ck(libcuda.cuMemAlloc_v2(ctypes.byref(d_out), ctypes.c_size_t(n)), 'cuMemAlloc out')
    ck(libcuda.cuMemcpyHtoD_v2(d_in, h_in, ctypes.c_size_t(n)), 'HtoD')
    p_prev = ctypes.c_ubyte(prev)
    args = (ctypes.c_void_p * 3)(ctypes.cast(ctypes.byref(d_out), ctypes.c_void_p), ctypes.cast(ctypes.byref(d_in), ctypes.c_void_p), ctypes.cast(ctypes.byref(p_prev), ctypes.c_void_p))
    ck(libcuda.cuLaunchKernel(fn, 1, 1, 1, n, 1, 1, 0, None, args, None), 'cuLaunchKernel')
    ck(libcuda.cuCtxSynchronize(), 'cuCtxSynchronize')
    ck(libcuda.cuMemcpyDtoH_v2(h_out, d_out, ctypes.c_size_t(n)), 'DtoH')
    expected = []
    for g in range(2):
        acc = prev
        for i in range(16):
            acc = (acc + inp[g * 16 + i]) & 0xFF
            expected.append(acc)
    bad = sum(1 for i in range(n) if h_out[i] != expected[i])
    print(f'GPU={name.value.decode()} driver={ver.value} PTX={os.path.basename(ptx_path)} ({len(data)} B)')
    print('kernel qn_left_prefix16: out=' + ' '.join(f'{h_out[i]:02x}' for i in range(n)))
    print('expected:                ' + ' '.join(f'{expected[i]:02x}' for i in range(n)))
    print(f'qn_left_prefix16 mismatches={bad} -> ' + ('PASS' if bad == 0 else 'FAIL'))
    libcuda.cuMemFree_v2(d_in); libcuda.cuMemFree_v2(d_out); libcuda.cuModuleUnload(mod)
    return 0 if bad == 0 else 1
if __name__ == '__main__': sys.exit(main())