# Changelog

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project follows [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [6.0.0] - 2026-12-27

Written anew, with `cell_` for every name. It was gsm_v5, a library for the SIM800.
The [README](README.md) lists the old calls with their new ones, under "Coming from
version 5".

### Changed

- **One library for 2G and 4G modules**: SIM800, SIM7500, SIM7600, A7600, A7670,
  EC20, EC25, EG91, EC200 and their kind. Yours is one line in `cell_config.h`, and
  your code stays the same when you change it.
- All that says where the module is, its UART and the pin of its power, is in
  `cell_config.h` too.
- **It is on the STM32 HAL**, no longer on LL, and receives by DMA or interrupt.
- Every call returns an error that says what went wrong, no longer true or false.
- What you do not need is switched off in `cell_config.h` and takes no flash.
- Messages are sent and received in UTF-8. Nobody chooses a character set.
- HTTP, FTP and MQTT are the library's own, on top of TCP, so they work the same on
  every module.
- The commands go through [atc](https://github.com/nimaltd/at-command), and the waits
  and the mutex through [osal](https://github.com/nimaltd/osal), for bare metal, FreeRTOS
  and ThreadX.
- The licence is Apache 2.0.

### Added

- TCP connections of your own, up to six at a time, and TLS on every module.
- UDP, a packet for each call.
- Being a server: clients connect to a port of yours over TCP, and anybody can send
  packets to one over UDP.
- Three ways to power the module: by its PWRKEY, by switching its supply, or by
  itself, as when its button turns the whole device on.
- `CELL_AUTO_ON`: a module that hangs or restarts is brought back, internet included.
- HTTP content of any length, in pieces, with any method and headers.
- FTP that sends as well as gets.
- MQTT with a will, a kept session and qos 1, and messages longer than the memory.
- Files in the module, a recorder and a player, for the microphone and for a call.
- Bluetooth, for the modules that have it: a phone or a PC connects to your device, or your
  device to another, and they talk as over a serial port. Yours can also be the hands-free
  set of a phone, play and control its music, give its own calls to a headset, and send and
  get files.
- Bluetooth Low Energy, with services of your own or those of a device nearby.
- `cell_command()` for any other AT command and its answer, and `cell_command_data()` for
  one that asks for bytes.
- Unit tests, with CI on every commit.
- `libnima.yml`, so [libNIMA](https://github.com/nimaltd/libNIMA) can install it.

### Fixed

- **An MQTT message was cut** after 63 bytes, and at the first quote in it.
- The parts of a long SMS came as separate messages. They are put together now, in any
  order.
- A SIM card that roams counted as not registered.

## [5.1.7] - 2025-03-16

The last version of the old library.
