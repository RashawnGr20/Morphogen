# Third-party code

## Vendored (checked into this directory)

| Library | File | Version | Upstream | License | SHA256 of the file |
|---|---|---|---|---|---|
| stb_image_write | `stb/stb_image_write.h` | v1.19 | https://github.com/nothings/stb, commit `6b5799bae8a1fe3792691ef4b72ae26434c3e799` | MIT or public domain (your choice, see end of file) | `5d89edc8bffd848f3e138b2a1dbec67aadbed591894bde16ade7c83dc233af9b` |

The file is unmodified. Use it through the CMake target `morphogen::stb`. Exactly one `.cpp` defines `STB_IMAGE_WRITE_IMPLEMENTATION` before including it. That `.cpp` arrives with the PNG writer in P1.2.

## Fetched at configure time (cmake/Dependencies.cmake)

| Library | Version | Archive | SHA256 | License |
|---|---|---|---|---|
| GLFW | 3.4 | `glfw-3.4.zip` release asset | `b5ec004b2712fd08e8861dc271428f048775200a2df719ccf575143ba749a3e9` | zlib |
| doctest | 2.4.11 | `v2.4.11.tar.gz` tag archive | `632ed2c05a7f53fa961381497bf8069093f0d6628c5f26286161fbd32a560186` | MIT |
| nlohmann_json | 3.11.3 | `json.tar.xz` release asset | `d6c65aca6b1ed68e7a182f4757257b107ae403032760ed6ef121c9d55e81757d` | MIT |

FetchContent downloads these into `build/<preset>/_deps/`.
