# Third-party notices

## AMD FidelityFX Super Resolution

FSR 3.1 / 4.1 runs through AMD's signed `amd_fidelityfx_loader_dx12.dll` and `amd_fidelityfx_upscaler_dx12.dll` from the
[FSR SDK](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK). They are not in this repository: a build copies them from an SDK
unpacked beside it, under the SDK's own licence.

## ps3recomp

`port/main.cpp` and `port/diag.cpp` started as copies of files
in `templates/project/` from [ps3recomp](https://github.com/sp00nznet/ps3recomp),
and `tools/hle_coverage.py` imports ps3recomp's `tools/`. The runtime itself is
the `ps3recomp/` submodule (fork: [rigaz29/ps3recomp](https://github.com/rigaz29/ps3recomp)).

```
MIT License

Copyright (c) 2026 Ned Heller / sp00nznet

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```
