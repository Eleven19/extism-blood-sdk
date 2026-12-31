# Changelog

This file follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [Unreleased]

This will be version 0.1.0, the first one. It is for Blood 0.0.28, on Linux x86-64 and macOS arm64.

### Added

- Package `extism`: load a plug-in, and call it with bytes, text or JSON.
- Manifests in Blood and in Extism's JSON form, with config, variables, a hash, and limits for time and memory.
- Host functions as closures, which can use services and fail with an error type of your own.
- The log messages of plug-ins, through `std.Log`.
- Package `extism.http`: HTTP requests of plug-ins, with Blood's HTTP client or a client of your own. It is off until a
  program provides it.
- Three examples, and a documentation site.
