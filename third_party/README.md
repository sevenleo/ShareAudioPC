# Third-Party Dependencies

This directory stores pinned third-party source dependencies.

Pinned dependencies:

- `miniaudio-src`: miniaudio `0.11.25`, commit `9634bedb5b5a2ca38c1ee7108a9358a4e233f14d`.
- `asio-src`: standalone Asio `1.38.1`, commit `bbecff21a23b97c34641f0f1f08b28c91b9c77cf`.

## Project Nayuki QR Code generator

ShareAudioPC vendors the C++ QR Code generator by Project Nayuki, version `1.8.0`, from the [official repository](https://github.com/nayuki/QR-Code-generator) and [project page](https://www.nayuki.io/page/qr-code-generator-library).

- Source files: `nayuki-qrcodegen/qrcodegen.hpp` and `nayuki-qrcodegen/qrcodegen.cpp`.
- License: MIT. The complete license text is included in `nayuki-qrcodegen/LICENSE.txt`, and the upstream copyright and license notice remain at the top of both source files.
- Changes: the vendored C++ sources are unmodified.
- Use: the optional Qt desktop GUI generates the QR matrix locally and renders it with Qt. No internet access or additional runtime DLL is required for QR generation.

The QR Code generator is Copyright (c) Project Nayuki and is provided under the MIT License. ShareAudioPC is not affiliated with Project Nayuki.

Optional/system dependency:

- `libopus` headers/libraries when `SHAREAUDIO_ENABLE_OPUS=ON`.

Current Opus status:

- CMake can try to discover and link libopus when `SHAREAUDIO_ENABLE_OPUS=ON`.
- The ShareAudioLite Opus encode/decode wrapper is still incomplete and returns `NotSupported` for actual encode/decode calls.
- The CLI intentionally rejects Quality Mode until the Opus network pipeline is implemented.

License notes:

- miniaudio is available under Public Domain/Unlicense or MIT-0.
- standalone Asio uses the Boost Software License 1.0.
- libopus uses its own BSD-style license when installed by the platform/package manager.
