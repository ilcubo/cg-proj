# Third-party licenses

ckmpm itself has no license yet (see [README.md](README.md)). It is built from
the third-party components below. Versions are the exact tags pinned in
`cmake/Dependencies.cmake` (vendored files: the version copied). The license texts are reproduced after the table;
each component's own license file is in its source repository at that tag.

## Linked into the `ckmpm` executable

| Component | Version | License | Copyright |
|---|---|---|---|
| [Vulkan-Headers](https://github.com/KhronosGroup/Vulkan-Headers) | vulkan-sdk-1.4.363.0 | Apache-2.0 OR MIT (we use MIT) | 2015-2026 The Khronos Group Inc. |
| [volk](https://github.com/zeux/volk) | vulkan-sdk-1.4.363.0 | MIT | 2018-2026 Arseny Kapoulkine |
| [Vulkan Memory Allocator](https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator) | v3.5.0 | MIT | 2017-2026 Advanced Micro Devices, Inc. |
| [vk-bootstrap](https://github.com/charles-lunarg/vk-bootstrap) | v1.4.363 | MIT | 2020 Charles Giessen |
| [SDL3](https://github.com/libsdl-org/SDL) (static) | release-3.4.22 | zlib | 1997-2026 Sam Lantinga |
| [GLM](https://github.com/g-truc/glm) | 1.0.3 | MIT or Happy Bunny (we use MIT) | 2005 G-Truc Creation |
| [Dear ImGui](https://github.com/ocornut/imgui) | v1.93.1 | MIT | 2014-2026 Omar Cornut |
| Roboto Medium (bundled via Dear ImGui `misc/fonts/Roboto-Medium.ttf`) | 2.001152 | Apache-2.0 | 2011 Google Inc. All Rights Reserved. |
| [RenderDoc in-app API header](https://github.com/baldurk/renderdoc) (`third_party/renderdoc/renderdoc_app.h`, vendored, header only) | v1.46 | MIT | 2015-2026 Baldur Karlsson |

Notes:

- Dear ImGui bundles `imstb_*.h` (Sean Barrett's stb libraries, public domain
  or MIT).
- SDL3 bundles small permissive components in its source tree (for example
  `stb_image` under public domain or MIT, the `libm` sources from Sun
  Microsystems' FreeBSD msun under its permissive notice, `yuv_rgb` under
  BSD-3-Clause, and hidapi under its BSD-style license). They are covered by
  SDL3's own `LICENSE.txt` and per-file notices.
- The Vulkan loader is not linked or shipped; volk loads the system's loader at
  run time.
- The GPU driver and Vulkan loader on the user's machine keep their own
  licenses.

## Build and test only (not shipped)

| Component | Version | License |
|---|---|---|
| [doctest](https://github.com/doctest/doctest) (unit tests) | v2.5.3 | MIT, copyright 2016-2023 Viktor Kirilov |
| [glslang](https://github.com/KhronosGroup/glslang) (GLSL to SPIR-V, only if `glslc` / `glslangValidator` are not installed) | vulkan-sdk-1.4.363.0 | BSD-3-Clause, BSD-2-Clause, MIT and Apache-2.0 (per file; see its `LICENSE.txt`) |

The SPIR-V compiled from our own GLSL and embedded in the executable is our
output, not part of glslang.

## License texts

### MIT License

Applies to Vulkan-Headers, volk, Vulkan Memory Allocator, vk-bootstrap, GLM,
Dear ImGui and the RenderDoc in-app API header, each with the copyright line
given in the table above.

```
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

### zlib License (SDL3)

```
Copyright (C) 1997-2026 Sam Lantinga <slouken@libsdl.org>

This software is provided 'as-is', without any express or implied
warranty.  In no event will the authors be held liable for any damages
arising from the use of this software.

Permission is granted to anyone to use this software for any purpose,
including commercial applications, and to alter it and redistribute it
freely, subject to the following restrictions:

1. The origin of this software must not be misrepresented; you must not
   claim that you wrote the original software. If you use this software
   in a product, an acknowledgment in the product documentation would be
   appreciated but is not required.
2. Altered source versions must be plainly marked as such, and must not be
   misrepresented as being the original software.
3. This notice may not be removed or altered from any source distribution.
```

### Apache License, Version 2.0 (Roboto Medium)

```
Copyright 2011 Google Inc. All Rights Reserved.

Licensed under the Apache License, Version 2.0 (the "License");
you may not use this file except in compliance with the License.
You may obtain a copy of the License at

    http://www.apache.org/licenses/LICENSE-2.0

Unless required by applicable law or agreed to in writing, software
distributed under the License is distributed on an "AS IS" BASIS,
WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
See the License for the specific language governing permissions and
limitations under the License.
```
