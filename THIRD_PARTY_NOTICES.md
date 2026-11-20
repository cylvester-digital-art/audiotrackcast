# Third-party notices

AudioTrackCast's plugin binaries include the following components, linked
statically. Their source code is fetched at build time (see
`plugin/cmake/Dependencies.cmake`); each project's full licence text ships in
its source tree.

| Component | Version | Licence | Used for |
|---|---|---|---|
| [JUCE](https://juce.com) | 8.0.15 | AGPL-3.0 (or commercial) | Plugin framework |
| [VST3 SDK](https://github.com/steinbergmedia/vst3sdk) (bundled with JUCE) | 3.8 | MIT, © Steinberg Media Technologies GmbH | VST3 format |
| [Audio Unit SDK](https://github.com/apple/AudioUnitSDK) (bundled with JUCE) | bundled | Apache-2.0, © Apple Inc. | Audio Unit format (macOS) |
| [libdatachannel](https://github.com/paullouisageneau/libdatachannel) | 0.24.6 | MPL-2.0 | WebRTC |
| [libjuice](https://github.com/paullouisageneau/libjuice) (via libdatachannel) | bundled | MPL-2.0 | ICE (NAT traversal) |
| [usrsctp](https://github.com/sctplab/usrsctp) (via libdatachannel) | bundled | BSD-3-Clause | SCTP |
| [libSRTP](https://github.com/cisco/libsrtp) (via libdatachannel) | bundled | BSD-3-Clause | Encrypted media (SRTP) |
| [plog](https://github.com/SergiusTheBest/plog) (via libdatachannel) | bundled | MIT | Logging |
| [nlohmann/json](https://github.com/nlohmann/json) (via libdatachannel) | bundled | MIT | JSON |
| [Opus](https://opus-codec.org) | 1.5.2 | BSD-3-Clause, royalty-free patent licences | Audio codec |
| [Mbed TLS](https://github.com/Mbed-TLS/mbedtls) | 3.6.7 | Apache-2.0 | TLS / DTLS |
| [cpp-httplib](https://github.com/yhirose/cpp-httplib) | 0.64.0 | MIT, © Yuji Hirose | Local mode web server |
| [QR Code generator](https://www.nayuki.io/page/qr-code-generator-library) | 1.8.0 | MIT, © Project Nayuki | QR code in the plugin window |

## Fonts

Built into the plugin (`plugin/resources/`) and served with the listener page
(`relay/public/assets/`). Licence texts are next to the font files.

| Font | Licence | Used for |
|---|---|---|
| [Zalando Sans Expanded](https://github.com/zalando/sans) Black | SIL Open Font License 1.1, © The Zalando Sans Project Authors, Reserved Font Name "Zalando" | Headings. Used unmodified (TTF; WOFF2 is a lossless repackaging) |
| [Atkinson Hyperlegible Next](https://github.com/googlefonts/atkinson-hyperlegible-next) Regular | SIL Open Font License 1.1, © The Atkinson Hyperlegible Next Project Authors | All other text. Subset to Latin characters |

## Logo

The CYLVESTER name and logo are not third-party components but are also not
covered by the project's open-source licences; see [TRADEMARKS.md](TRADEMARKS.md).

## Development tools

The relay uses [Wrangler](https://github.com/cloudflare/workers-sdk)
(MIT OR Apache-2.0) as a development tool only; nothing from it is deployed.

MPL-2.0 components (libdatachannel, libjuice) are used unmodified. Their source
is available at the links above.
