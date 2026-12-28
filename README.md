# 📶 cellular

[![CI](https://github.com/nimaltd/cellular/actions/workflows/ci.yml/badge.svg)](https://github.com/nimaltd/cellular/actions/workflows/ci.yml)
[![Stars](https://img.shields.io/github/stars/nimaltd/cellular?style=social)](https://github.com/nimaltd/cellular)
[![License](https://img.shields.io/badge/license-Apache--2.0-blue)](LICENSE.md)

2G and 4G modules for STM32: SMS, calls, TCP, TLS, UDP, HTTP, FTP, MQTT and Bluetooth, written in C for the STM32 HAL.

You name your module in one line of a configuration file, and the same calls work on a SIM800, a SIM7600, an A7670 or a Quectel EC25. The library turns the module on, looks after it, and brings it back when it hangs, internet included. It runs on any STM32 family, bare metal or with an RTOS. It was gsm_v5 until version 6.

---

## ✨ What you get

- [Four families of modules](#which-module) behind the same calls. Change the module on your board, and one line in `cell_config.h` changes with it
- [Three ways to power it](#powering-the-module): by its PWRKEY, by switching its supply, or by itself, as when its button turns your whole device on
- A module that hangs, restarts or loses the network is brought back by itself, and a callback of yours is told
- [SMS](#sms) of any length in UTF-8, both ways: Persian, Russian, emojis. Long ones are put together from their parts
- [Calls](#calls): dial, answer, end, send keys, and hear the keys pressed at the other end
- [HTTP](#http), [MQTT](#mqtt) and [FTP](#ftp) that are the library's own, so they work the same on every module, with content of any length
- [TCP](#tcp-and-tls) and [UDP](#udp), up to six connections at a time, and TLS on every module
- [Being a server](#being-a-server): clients connect to your device over TCP, and anybody can send it packets over UDP
- [Files](#files-and-sound) in the module's memory, a recorder and a player, for the microphone and for a call
- [Bluetooth](#bluetooth), for the modules that have it: a serial port without a wire, the calls and the music of a phone, a headset, and files
- [Bluetooth Low Energy](#bluetooth-low-energy), for iPhones too: offer your own services, or use those of a sensor nearby
- The time from the network or from a time server, and [codes](#codes) such as `*100#`
- [Any AT command](#any-at-command) of your module's manual, with its answer, for whatever this library has no function for
- What you do not need is switched off, and takes no flash and no RAM
- Every call returns an error that says what went wrong, and the server's own reason beside it
- **No malloc.** You give it one array of 1024 bytes, and the rest is in your map file at build time
- Nothing is read or parsed in an interrupt, and your callbacks are never called from one
- Unit tested on every commit, against a module on the PC that answers as the makers' manuals say

It has one module, so there is no handle: the calls are for the one you have, and `cell` is what it knows. There is no PPP in it, and no GNSS but [by command](#any-at-command). It has not run on every module of the lists below: tell me how yours does.

---

## 📁 Layout

```
src/    cell.h, cell.c         the module, its SIM card, the network and the internet
        cell_config.h          your settings
        cell_sms.c, cell_call.c, cell_tcp.c, cell_http.c, cell_ftp.c,
        cell_mqtt.c, cell_file.c, cell_audio.c, cell_bt.c
        cell_sim800.c, cell_sim7600.c, cell_quectel.c
                               what differs between the modules
        cell_priv.h            what the files share, not for you
        cell_version.h
test/   host unit tests, run on a PC
```

Installed into a project, the code keeps its `src/` folder, with the README, changelog and licence files around it. There is no `test/`: the section below about the tests refers to this repository, not to an installed copy.

Every `.c` file is in your build. The ones for another module, or for something you switched off, are empty to the compiler.

`cell_version.h` is for code that needs to know the version: `#if CELL_VERSION >= CELL_VERSION_OF(6, 0, 0)`, or `CELL_VERSION_STRING` to print it.

---

## ⚙️ Installing it

[libNIMA](https://github.com/nimaltd/libNIMA) copies the library into your project and adds it to your CMake, STM32CubeIDE, Keil, IAR or Makefile project for you. Your project file is backed up first.

Get it once per machine from [its releases page](https://github.com/nimaltd/libNIMA/releases/latest): the installer for Windows, macOS or Linux, which puts the `libnima` command on your PATH as well.

Then, from the root of your STM32 project:

```bash
libnima nimaltd/cellular
```

The library sends its commands through [atc](https://github.com/nimaltd/at-command), and waits and locks through [osal](https://github.com/nimaltd/osal). libNIMA puts both in first, and asks for their folders like any library. If another library already brought one of them into your project, that copy is kept.

### From a downloaded zip

Downloaded this repository with **Code**, **Download ZIP**? Give libNIMA the zip in place of `nimaltd/cellular`, with no need to unpack it:

```bash
libnima D:/Downloads/cellular-main.zip
```

Only the files the library needs are copied into your project, and the zip is left alone. An unpacked folder works the same way. On a machine with no internet, give it the zips of atc and osal as well. [libNIMA's README](https://github.com/nimaltd/libNIMA#using-it) has every option.

### Updating, and pinning a version

Run the same command again. Every file is replaced, and one you changed is saved to a `.bak` file first. Your settings in `cell_config.h` are kept.

By default you get the newest code on `main`. To hold a project on one version, add `--ref` with a commit:

```bash
libnima nimaltd/cellular --ref 48c9aa5
```

### Or copy the files in by hand

1. Copy every header of `src` into your project's `Core/Inc`, and every `.c` file of it into `Core/Src`
2. Copy `atc.h`, `atc_version.h` and `atc.c` of [atc](https://github.com/nimaltd/at-command) there too
3. Copy every header in the `src` folder of [osal](https://github.com/nimaltd/osal) into `Core/Inc`

### Or add the whole repository to a CMake build

If you keep this repository as a submodule rather than installing it:

```cmake
add_subdirectory(osal)
add_subdirectory(at-command)
add_subdirectory(cellular)     # links the other two for you
target_link_libraries(${CMAKE_PROJECT_NAME} nimaltd::cell)
```

`target_link_libraries` has no `PRIVATE` on purpose. CubeMX links your application without one, and CMake refuses to mix the two forms on one target.

---

## 🔌 CubeMX

- **The UART**: Mode **Asynchronous**, 115200 baud, 8 bits, no parity
- **DMA Settings**, **Add**, the UART's **RX**: **Mode Circular**, data width **Byte**. On a family with a GPDMA, such as the H5 and U5, a channel in **Standard Request Mode** on the GPDMA's own page
- **NVIC Settings**: enable the UART's **global interrupt**. The library needs it, with a DMA as well
- **RX** pin: **Pull-up**, so a module that is off sends no noise
- For a pin that turns the module on: **GPIO_Output** with the User Label **CELL_PWR**, and as its **output level** the one that does nothing

No DMA channel left? It works without one, with an interrupt for each byte. [atc's README](https://github.com/nimaltd/at-command#-cubemx) says what that asks for.

In `main()`, `MX_DMA_Init()` has to come before the UART's init. You set the order in **Project Manager**, **Advanced Settings**.

### On an F7 or H7

The DMA writes into an array of the library, `cell_memory` in `cell.c`. Two things can keep the CPU from seeing what it wrote there:

- **The data cache**, when it is on. Keep the array where the cache does not reach, or leave the cache off, and give the TX no DMA
- **The DTCM RAM** at `0x20000000` of an H7. DMA1 and DMA2 cannot reach it

Your linker script says where the array goes. This line puts it into the AXI SRAM of an H7, the memory at `0x24000000`, which has the name `RAM` or `RAM_D1` in the script. It has to stand in front of the `.bss` section:

```
.cell_memory (NOLOAD) : { *(.bss.cell_memory) } >RAM
```

### On the board

- A module takes up to 2 A for short moments while it sends. A supply that is too weak shows as a module that restarts whenever it looks for the network. Give it its own regulator, with a large capacitor close to its pins
- The UART of the SIM7600, the A7670 and the Quectel modules works at 1.8 V. Between it and an STM32 at 3.3 V belongs a level shifter, which most boards with such a module on them have. For a SIM800, see the hardware manual of yours
- Connect the grounds, and the antenna before you turn it on

---

## 🚀 Getting started

Set your module and its UART in `cell_config.h`:

```c
#define CELL_MODULE             CELL_MODULE_SIM7600
#define CELL_UART               huart1
#define CELL_POWER              CELL_POWER_KEY
```

This one answers each message that comes in:

```c
#include "cell.h"

void cell_sms_cb(const cell_sms_t *sms)
{
    if (strcmp(sms->text, "status") == 0)
    {
        cell_sms_send(sms->number, "All is well.");
    }
}

int main(void)
{
    /* ... HAL init, MX_GPIO_Init(), MX_DMA_Init(), MX_USART1_UART_Init() ... */

    cell_init();
    cell_on(NULL);

    while (1)
    {
        /* Looks after the module, and calls your callbacks. */
        cell_process();
    }
}
```

And in a user code section of the same file, the callback of the UART:

```c
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size)
{
    if (huart == &CELL_UART)
    {
        cell_irq(Size);
    }
}
```

`cell_irq()` keeps the receiver going, and reads nothing. **Without it, bytes are lost.** Another UART of yours that uses the same callback gets its own `if` there.

The functions that end in `_cb` are yours to write, each once and anywhere in your code. One you leave out does nothing. They are called from `cell_process()`, so they may take their time and call every function of the library. [All of them are in one table](#callbacks).

### What happens, and when

`cell_on()` turns the module on, sets it up and gives the SIM card its PIN: `cell_on("1234")`, or `NULL` for a card without one. A wrong PIN is tried once and never again until you give another, since the third one locks the card.

Then the module looks for a network by itself, which takes some seconds, or minutes the first time. You can wait for it:

```c
if (cell_register(60000) == CELL_ERR_NONE)
{
    cell_sms_send("+10000000000", "I am here.");
}
```

Or be told, and go on with your work:

```c
void cell_event_cb(cell_event_t event)
{
    if (event == CELL_EVENT_REGISTERED)
    {
        printf("%s, %u%%\n", cell.data.network, cell.data.signal);
    }
}
```

| Event | It means |
|---|---|
| `CELL_EVENT_ON`, `CELL_EVENT_OFF` | The module is set up, or it went off, hangs or restarted |
| `CELL_EVENT_REGISTERED`, `CELL_EVENT_UNREGISTERED` | A network has it, its own or one it roams in, or none has |
| `CELL_EVENT_ONLINE`, `CELL_EVENT_OFFLINE` | It is on the internet, or not any more |
| `CELL_EVENT_MQTT_CLOSED` | The MQTT server is gone |
| `CELL_EVENT_PLAYED` | The file of `cell_audio_play()` has ended |
| `CELL_EVENT_BT_CONNECTED`, `CELL_EVENT_BT_CLOSED` | A Bluetooth device is connected to the serial port, or not any more |
| `CELL_EVENT_PHONE_CONNECTED`, `CELL_EVENT_PHONE_CLOSED` | The same for a phone and its calls |
| `CELL_EVENT_HEADSET_CONNECTED`, `CELL_EVENT_HEADSET_CLOSED` | For a headset |
| `CELL_EVENT_MUSIC_CONNECTED`, `CELL_EVENT_MUSIC_CLOSED` | For a phone and its music |
| `CELL_EVENT_BLE_CONNECTED`, `CELL_EVENT_BLE_CLOSED` | For a device over Bluetooth Low Energy |

With `CELL_AUTO_ON 1`, which it is as shipped, `cell_process()` brings all of this back by itself: a module that went off is turned on, one that hangs is restarted, and one that was on the internet goes there again. So it is with Bluetooth. You turn it on once.

What it knows is in `cell`, for you to read at any time:

| Field | What it is |
|---|---|
| `cell.data.on`, `registered`, `roaming`, `online` | How far it is |
| `cell.data.signal` | How strong the network is, 0 to 100 |
| `cell.data.network`, `address` | The network's name, and its IP address |
| `cell.data.call`, `number` | How the call goes, and with whom |
| `cell.data.mqtt` | The MQTT server is connected |
| `cell.data.bt`, `bt_address` | A Bluetooth device is connected to the serial port, and which one |
| `cell.data.bt_phone`, `bt_phone_address`, `bt_call`, `bt_number` | A phone is connected for its calls, which one, how its call goes, and with whom |
| `cell.data.bt_headset`, `bt_headset_address` | A headset is connected, and which one |
| `cell.data.bt_music`, `bt_music_address`, `bt_playing` | A phone is connected for its music, which one, and whether it plays |
| `cell.data.ble`, `ble_address` | A device is connected over Bluetooth Low Energy, and which one |
| `cell.data.error` | The number of the last refusal: the module's, or an HTTP, FTP or MQTT server's |
| `cell.info.model`, `version`, `imei`, `imsi` | What the module and the SIM card are |

### How long a call takes

Every call waits until it is done. A question to the module takes milliseconds, and what goes to the network takes as long as that needs:

| Call | As a rule | At most |
|---|---|---|
| `cell_on()` | Some seconds | 15 s for a SIM800 that does not come on, 30 s for the others, and 20 s more for a SIM card |
| `cell_net_open()`, `cell_tcp_open()`, `cell_udp_open()` and what opens a connection | 1 to 5 s | About 3 minutes a step, which is what the manuals ask for |
| `cell_sms_send()` | 2 to 5 s for each part | 1 minute for each part |
| `cell_bt_scan()` | 13 s | 1 minute |
| `cell_bt_connect()` and the other three that connect | 1 to 3 s, and 20 s for a device that it has not paired with yet | 2 minutes |
| `cell_bt_file_send()` | As long as somebody needs to accept the file, and then it to go | 2 minutes, and what pairing takes |
| `cell_ble_scan()` | 10 s | 1 minute |
| `cell_ble_connect()` | 2 to 10 s, as it looks for the device first | 1 minute |
| `cell_process()` | Nothing | As long as `cell_on()` and `cell_net_open()`, when it has to bring the module back |

Bare metal, `cell_idle_cb()` is called while a call waits. Do there what cannot wait, such as a watchdog or a display:

```c
void cell_idle_cb(void)
{
    HAL_IWDG_Refresh(&hiwdg);
}
```

[With an RTOS](#with-an-rtos) the wait sleeps, and your other threads run.

---

## 🎛️ Settings

All of them are in `cell_config.h`, and the compiler stops at one that does not fit.

| Setting | What it does |
|---|---|
| `CELL_MODULE` | [Which module](#which-module) you have |
| `CELL_UART` | The UART it is on, by the name of its handle in CubeMX, such as `huart1` |
| `CELL_MEMORY_SIZE` | Room for what the module sends until the library reads it. 256 bytes at least, 800 with SMS or Bluetooth, and 1200 with BLE. 1024 is a good size, and 1280 with BLE |
| `CELL_POWER`, with `CELL_POWER_PORT`, `_PIN` and `_LEVEL` | [How it gets its power](#powering-the-module) |
| `CELL_AUTO_ON` | `1` to bring the module back by itself, `0` to be told only |
| `CELL_USE_SMS`, `CELL_USE_CALL`, `CELL_USE_TCP`, `CELL_USE_UDP`, `CELL_USE_HTTP`, `CELL_USE_FTP`, `CELL_USE_MQTT`, `CELL_USE_FILE`, `CELL_USE_AUDIO` | `1` for what you need, `0` for what you do not. UDP, HTTP, FTP and MQTT need `CELL_USE_TCP` |
| `CELL_USE_BT`, `CELL_USE_BLE` | [Bluetooth](#bluetooth) and [Bluetooth Low Energy](#bluetooth-low-energy). `0` as shipped, since few modules have them |
| `CELL_USE_BT_PHONE`, `CELL_USE_BT_MUSIC`, `CELL_USE_BT_FILE` | [Calls and a headset](#calls-over-bluetooth), [music](#music-over-bluetooth) and [files](#files-over-bluetooth). They need `CELL_USE_BT` |
| `CELL_SMS_SIZE` | Room for the text of a message that comes in |
| `CELL_MQTT_SIZE` | Room for an MQTT message that comes in. A longer one comes in pieces |
| `CELL_BT_SIZE` | Room for what comes over Bluetooth until you read it |
| `CELL_BLE_COUNT`, `CELL_BLE_VALUE`, `CELL_BLE_SIZE` | How many characteristics your table has at most, the longest value of one, and room for the values that come |

### What it takes

As shipped, with everything on but Bluetooth, a SIM800 takes 20.9 KB of flash and 4.0 KB of RAM on a Cortex-M4 with `-Os`, and the others about the same. 1 KB of the RAM is `CELL_MEMORY_SIZE`. atc's 3.6 KB of flash and the C library's `snprintf()` come on top. What each part has in it:

| Part | Flash | RAM |
|---|---|---|
| The module, the network, the internet | 5.4 KB | 1.9 KB, 1 KB of it `CELL_MEMORY_SIZE` |
| SMS | 3.6 KB | 1 KB, half of it `CELL_SMS_SIZE` |
| Calls | 1.1 KB | 44 bytes |
| TCP and TLS | 3.2 to 3.8 KB, 1.2 KB of it for being a server | 130 to 170 bytes |
| UDP | 0.5 to 0.7 KB | None, and 150 bytes with a SIM7600 or A7670 |
| HTTP | 1.9 KB | 140 bytes |
| FTP | 1.5 KB | 200 bytes |
| MQTT | 2.4 KB | 580 bytes, most of it `CELL_MQTT_SIZE` |
| Files | 1.0 KB | 16 bytes |
| Sound | 0.6 KB | 4 bytes |
| Bluetooth | 3.8 KB, and 2.9 KB with a Quectel | 370 bytes, most of it `CELL_BT_SIZE` |
| Calls over Bluetooth | 1.8 KB | 80 bytes |
| Music over Bluetooth | 0.5 to 0.8 KB | 20 bytes |
| Files over Bluetooth | 0.6 KB | 70 bytes |
| Bluetooth Low Energy | 4.5 to 6.2 KB | 600 bytes, most of it `CELL_BLE_SIZE` and `CELL_BLE_COUNT` times `CELL_BLE_VALUE` |

### Which module

| `CELL_MODULE_` | For | Networks |
|---|---|---|
| `SIM800` | SIM800, SIM800L, SIM800C and their kind | 2G |
| `SIM7600` | SIM7500, SIM7600 | 4G, and 3G and 2G where the module has them |
| `A7670` | A7600, A7608, A7670, A7672 | 4G, and 2G where the module has it |
| `QUECTEL` | EC20, EC21, EC25, EG91, EG95, EC200, EG915 | 4G, and 3G and 2G where the module has them |

All of it is made after the makers' manuals. Where they differ, so does what you get:

| | SIM800 | SIM7600 | A7670 | Quectel |
|---|---|---|---|---|
| TLS connections at a time | 6, if its firmware has TLS | 2 | 2 | 6 |
| Being a server | Begin before any other connection. It does not say which port a client comes from | Yes | Yes | Yes |
| Who sent a packet to [a port of yours](#being-a-server) | Yes | Not said | Not said | Yes |
| Records | `.wav`, `.amr` | `.wav` | `.wav`, and the manual knows one name only: `recording.wav` | `.wav`, `.amr` |
| Keys from the other end of a call | Yes, not while it records | Yes, though its manual does not tell of it | The same | Yes |
| Bluetooth, and Bluetooth Low Energy | [Have a table of their own](#bluetooth) | | | |

A SIM800 with an older firmware has no TLS, and `cell_tcp_open()` returns `CELL_ERR_UNSUPPORTED` for one. Many networks have turned 2G off, or will. Look at yours before you build with a SIM800.

### Powering the module

`CELL_POWER_KEY`: a pin of the STM32 presses the module's PWRKEY. PWRKEY is pulled to ground, never driven high, so an NPN transistor belongs between them: the pin through 4.7k to its base, PWRKEY to its collector, ground to its emitter. Then `CELL_POWER_LEVEL` is `GPIO_PIN_SET`. A module that is on already stays on, and one that hangs is turned off by a long press, then on.

`CELL_POWER_SWITCH`: a pin switches the module's supply, for a module that comes on with its power, as one with PWRKEY tied to ground does. It is the surest way out of a module that hangs. `CELL_POWER_LEVEL` is the level that gives it power.

`CELL_POWER_SELF`: the library touches no pin. The module comes on with your device, or by a button of its own. It fits a device whose module holds the power of all of it: the user presses the button on PWRKEY, the module comes on, and one of its outputs that is high from then on, such as VDD_EXT or STATUS, switches the supply of the STM32 on. A long press turns the module off, and the STM32 with it:

```c
void cell_event_cb(cell_event_t event)
{
    if (event == CELL_EVENT_OFF)
    {
        /* The module goes off, and the power a moment later. */
        save_settings();
    }
}
```

A SIM800 says so when its button is held. The manuals of the others do not promise a word there, so with them save whenever something changes, or read the button with a pin of the STM32 too. `cell_off()` turns the whole device off then.

How long the key is pressed is known for each family. A board that needs another time gets it in `cell_config.h`, as `CELL_PRESS_ON_MS` and `CELL_PRESS_OFF_MS`:

| | On | Off |
|---|---|---|
| SIM800 | 1500 ms | 2000 ms |
| SIM7600, A7670 | 500 ms | 3000 ms |
| Quectel | 2100 ms | 3200 ms |

`cell_off()` tells the module to leave the network and go off, and returns once it is silent.

---

## 📖 What it does

### SMS

```c
cell_sms_send("+10000000000", "سلام، دمای گلخانه 24 درجه است.");
```

The text is UTF-8, which your editor writes by itself. One message carries 160 plain characters, or 70 when one of them is not in the alphabet of GSM, as Persian and Russian letters and emojis are not. A longer text goes as several, and the other phone shows one.

What comes in goes to `cell_sms_cb()`, one at a time:

```c
void cell_sms_cb(const cell_sms_t *sms)
{
    printf("%s, %02u:%02u: %s\n", sms->number, sms->time.hour, sms->time.minute, sms->text);
}
```

- A message is taken off the SIM card before you get it, so the card never fills up. Copy what you keep
- Messages that came while your device was off lie on the SIM card, and you get them after `cell_on()`
- A long one comes once all of its parts are there, in whatever order they came. When one never does, you get the others after 10 minutes, with `sms->complete` false. So it is too when the text was longer than `CELL_SMS_SIZE`

### Calls

```c
void cell_call_cb(cell_call_t call, const char *number)
{
    if (call == CELL_CALL_INCOMING)
    {
        if (strcmp(number, "+10000000000") == 0)
        {
            cell_call_answer();
        }
        else
        {
            cell_call_end();
        }
    }
}

void cell_call_key_cb(char key)
{
    HAL_GPIO_WritePin(LED_GPIO_Port, LED_Pin, (key == '1') ? GPIO_PIN_SET : GPIO_PIN_RESET);
}
```

`cell_call_dial("+10000000000")` calls somebody. `cell_call_cb()` tells how it goes on: `CELL_CALL_DIALING`, `CELL_CALL_RINGING`, `CELL_CALL_ACTIVE`, and `CELL_CALL_NONE` once it is over. `cell_call_keys("1#")` sends keys, for a menu at the other end.

### The internet

```c
cell_net_open("internet", NULL, NULL);
```

The first argument is the access point, the APN, of your operator, then come a user and a password if it wants them. You may call it right after `cell_on()`, with no network yet: it returns `CELL_ERR_NETWORK` then, and with `CELL_AUTO_ON` the library goes there as soon as it can. `cell.data.online` and `CELL_EVENT_ONLINE` tell you when.

### HTTP

```c
static char answer[512];

void send_report(void)
{
    static const char json[] = "{\"temperature\":24}";
    uint16_t          status;

    if (cell_http_get("http://example.com/time", answer, sizeof(answer), &status) == CELL_ERR_NONE)
    {
        /* status is 200, and answer has the page. */
    }

    cell_http_post("https://example.com/report", "application/json", json, strlen(json),
                   answer, sizeof(answer), &status);
}
```

`CELL_ERR_NONE` means that the server answered. Whether it liked the question is in `status`: 200 is yes, 404 is a page that is not there. When the content is longer than `answer`, you get its beginning and `CELL_ERR_SIZE`.

For more than fits into the RAM, such as a firmware, or for a method or headers of your own, take it in pieces:

```c
void get_firmware(void)
{
    static uint8_t piece[512];
    cell_http_t    http;
    uint16_t       len;

    if (cell_http_open("GET", "https://example.com/firmware.bin", "Authorization: Bearer 1234\r\n",
                       NULL, 0, &http) == CELL_ERR_NONE)
    {
        while ((http.status == 200) &&
               (cell_http_read(piece, sizeof(piece), &len) == CELL_ERR_NONE) && (len > 0))
        {
            write_flash(piece, len);
        }

        cell_http_close();
    }
}
```

The end is `CELL_ERR_NONE` with a length of 0. Anything else means that a part is missing. A page that sends you to another address, status 301 or 302, is not followed.

### MQTT

```c
void cell_mqtt_cb(const cell_mqtt_message_t *message)
{
    /* message->data has a '\0' behind it. */
    if (strcmp(message->topic, "greenhouse/fan") == 0)
    {
        set_fan(strcmp((const char *)message->data, "on") == 0);
    }
}

void go_to_mqtt(void)
{
    static const cell_mqtt_config_t config =
    {
        .host       = "broker.example.com",
        .port       = 8883,
        .tls        = true,
        .id         = "greenhouse-1",
        .user       = "me",
        .password   = "secret",
        .keep_alive = 60,
        .will_topic = "greenhouse/state",
        .will_text  = "gone",
    };

    if (cell_mqtt_connect(&config) == CELL_ERR_NONE)
    {
        cell_mqtt_subscribe("greenhouse/fan", 1);
        cell_mqtt_publish("greenhouse/state", "here", 4, 1, true);
    }
}
```

The best place to call `go_to_mqtt()` is `cell_event_cb()`, for `CELL_EVENT_ONLINE`. When the server goes away while the internet stays, `CELL_EVENT_MQTT_CLOSED` tells you to do it again.

- qos 0 sends a message once, and qos 1 waits until the server says that it has it. There is no qos 2
- `cell_process()` stays in touch with the server, so call it more often than `keep_alive`
- A message longer than `CELL_MQTT_SIZE` comes in pieces: `message->offset` bytes came before this one, and `message->left` come after it
- From `cell_mqtt_cb()` you may publish with qos 0. What waits for the server, qos 1 and to subscribe, returns `CELL_ERR_BUSY` there: set a flag, and do it in your loop
- `CELL_ERR_REFUSED` from `cell_mqtt_connect()` has the server's reason in `cell.data.error`: 2 for an `id` it does not like, 4 for a wrong user or password, 5 for no right to be there

### FTP

```c
void send_log(const char *line)
{
    if (cell_ftp_open("ftp.example.com", 21, "me", "secret") == CELL_ERR_NONE)
    {
        /* true adds to the file, false begins it anew. */
        if (cell_ftp_put("log.txt", true) == CELL_ERR_NONE)
        {
            cell_ftp_write(line, strlen(line));

            if (cell_ftp_end() == CELL_ERR_NONE)
            {
                /* The server has it. */
            }
        }

        cell_ftp_close();
    }
}
```

`cell_ftp_get()`, `cell_ftp_read()` and `cell_ftp_end()` get a file the same way, with a length of 0 at its end. `cell_ftp_size()` says how large one is, and `cell_ftp_command()` deletes one with `"DELE"`, makes a folder with `"MKD"`, removes one with `"RMD"` and goes into one with `"CWD"`.

After an error other than `CELL_ERR_REFUSED`, close and open again. FTP sends your password and your files as plain text, so nobody on the way must mind.

### TCP and TLS

```c
void talk(void)
{
    char     answer[64];
    uint16_t len;
    uint8_t  id;

    if (cell_tcp_open(&id, "example.com", 4000, false) == CELL_ERR_NONE)
    {
        cell_tcp_send(id, "hello\n", 6);

        /* What there is, or what comes in the next 5 seconds. */
        if (cell_tcp_receive(id, answer, sizeof(answer), &len, 5000) == CELL_ERR_NONE)
        {
            /* len bytes, zeros and all. */
        }

        cell_tcp_close(id);
    }
}
```

Bytes stay in the module until you ask for them, so none is lost while you do something else. With a time of 0 `cell_tcp_receive()` does not wait: it returns `CELL_ERR_TIMEOUT` while there is nothing, and `CELL_ERR_CLOSED` once the other end has closed and all that came before is read. A connection is yours until `cell_tcp_close()`, also one that is closed.

There are six of them, [UDP](#udp) included. HTTP and MQTT take one each while they are at work, and FTP one, or two while a file is on its way.

`true` as the last argument of `cell_tcp_open()`, `https://` and `.tls` are for an encrypted connection. As it is, nobody can read it on the way, but nobody checks who is at the other end either. For that, give the module the certificate of the authority that signed the server's:

```c
static const char authority[] = "-----BEGIN CERTIFICATE-----\n"
                                "...\n"
                                "-----END CERTIFICATE-----\n";

void trust(void)
{
    cell_tls_trust(authority);
}
```

Once after `cell_on()` is enough, and it holds for every connection from then on. One that does not pass is refused.

### UDP

```c
void ask(void)
{
    uint8_t  answer[128];
    uint16_t len;
    uint8_t  id;

    if (cell_udp_open(&id, "example.com", 5683) == CELL_ERR_NONE)
    {
        cell_udp_send(id, "hello", 5);

        if (cell_udp_receive(id, answer, sizeof(answer), &len, 5000) == CELL_ERR_NONE)
        {
            /* len bytes. */
        }

        cell_udp_close(id);
    }
}
```

It is for short messages that may get lost, such as CoAP or a server of your own. Each `cell_udp_send()` is one packet of 1 to 1460 bytes, to the server you opened it for. `cell_udp_open()` does not ask whether anybody is there, and `CELL_ERR_NONE` from `cell_udp_send()` says that the packet went out, not that it arrived. When it matters, let the server answer, and send again when nothing comes.

- Give `cell_udp_receive()` room for your longest packet, up to 1460 bytes
- A module keeps what comes until you ask, and a SIMCom one keeps bytes, not packets. Two packets that both wait there can come as one piece: 20 bytes and 30 bytes as 50. Ask often enough that only one waits, or begin each packet with its length
- Nothing is encrypted, and a packet can come from somebody else than your server. Check what you get

### Being a server

The other way round: others connect to your device. This one gives back whatever a client sends:

```c
void serve(void)
{
    cell_peer_t from;
    char        text[64];
    uint16_t    len;
    uint8_t     id;

    /* 0 does not wait. With a time it waits so long for somebody. */
    if (cell_tcp_accept(&id, &from, 0) == CELL_ERR_NONE)
    {
        /* from.address is "203.0.113.7", and id a connection like those you open yourself. */
        if (cell_tcp_receive(id, text, sizeof(text), &len, 5000) == CELL_ERR_NONE)
        {
            cell_tcp_send(id, text, len);
        }

        cell_tcp_close(id);
    }
}
```

Call `cell_tcp_listen(5000)` once after `cell_net_open()`, and `serve()` in your loop. `cell_tcp_listen(0)` ends it. Close the clients you have before that, as a SIM7600 and an A7670 do not end it otherwise.

**With most SIM cards nobody can reach your device.** The network gives it an address of its own, and keeps everybody outside away from it. Look at `cell.data.address`: one that begins with `10.`, `100.64.` to `100.127.`, `172.16.` to `172.31.` or `192.168.` is such an address. Ask your operator for a SIM card with a public or fixed address, or for a private APN that your computers are in too. Without one, let the device connect to a server of yours, over TCP or [MQTT](#mqtt). That works with every SIM card.

- With a public address anybody can come, and somebody will. Find out who it is before you do what they say. Nothing is encrypted here, on any of these modules
- One port at a time. A client takes one of the six connections, and one that finds them all in use waits until you close one: `cell_tcp_accept()` returns `CELL_ERR_BUSY` meanwhile
- What a client sends before you take it is not lost, also when it has gone again by then
- After the internet was gone, clients can come again by themselves. The ones you had are over
- A SIM800 begins only while no connection is open, so call `cell_tcp_listen()` before HTTP, MQTT and the rest. It returns `CELL_ERR_ERROR` otherwise. Its `from.port` is always 0

Packets work the same way, over UDP. After `cell_udp_listen(&id, 5683)` anybody can send to port 5683:

```c
void answer(uint8_t id)
{
    cell_peer_t from;
    uint8_t     packet[128];
    uint16_t    len;

    if (cell_udp_receive_from(id, &from, packet, sizeof(packet), &len, 0) == CELL_ERR_NONE)
    {
        /* Back to whoever sent it. */
        cell_udp_send_to(id, &from, packet, len);
    }
}
```

- `cell_udp_send_to()` sends to anybody, not only to those who wrote first. It wants an address, not a name
- A SIM7600 and an A7670 do not say who sent a packet: `from.address` is empty, and `cell_udp_send_to()` returns `CELL_ERR_INVALID` for it. When you need to know, let the sender write its address into the packet, or use TCP
- On a SIM7600 and an A7670 the ports 50000 to 50005 are for `cell_udp_open()`. Take another one
- A Quectel gives a packet as a whole. What has no room in `CELL_MEMORY_SIZE` is lost
- After the internet was gone it returns `CELL_ERR_CLOSED`, like any other connection. Close it, and call `cell_udp_listen()` again

### Files and sound

A module has some memory for files, and they stay there without power:

```c
void keep(void)
{
    char     text[32];
    uint16_t len;

    cell_file_write("counter.txt", "1234", 4);

    if (cell_file_read("counter.txt", 0, text, sizeof(text), &len) == CELL_ERR_NONE)
    {
        /* len is 4. */
    }
}
```

A name has letters, digits, dots, dashes and underscores, 40 characters at most, and no folder. `cell_file_write()` writes 1 to 10240 bytes and replaces what was there. `cell_file_size()` and `cell_file_delete()` do what they say. It is flash memory and wears out, so it is no place for a log of every second.

```c
/* The microphone, until cell_audio_stop(). true would be the other end of a call. */
cell_audio_record("recording.wav", false);
cell_audio_stop();

/* To the speaker. true would be the other end of a call. */
cell_audio_play("recording.wav", false);
```

`CELL_EVENT_PLAYED` tells when a file has ended. [Which module](#which-module) has the kinds of files each of them records. `cell_file_write()` brings a file of your own there, for a device that calls you and speaks. The SIM800 plays only a WAV of low quality into a call. An A7670 records about 40 s from the microphone and 80 s of a call.

### Bluetooth

Few of these modules have Bluetooth, and those that do have not all of it. It is a question of the version you buy. What yours cannot do returns `CELL_ERR_UNSUPPORTED`, so you can call it and see:

| | SIM800 | SIM7600 | A7670 | Quectel |
|---|---|---|---|---|
| Which ones have it | SIM800, SIM800H, SIM800C and SIM808 with a Bluetooth firmware and an antenna for it | Those sold with Bluetooth | Those sold with Bluetooth | EC200U, EC600U and EG915U sold with Bluetooth. EC20, EC21, EC25, EG91 and EG95 have none |
| [A serial port](#a-serial-port-without-a-wire) | Yes | Yes | Yes | Yes |
| [The calls of a phone](#calls-over-bluetooth) | Yes | No | No | Yes |
| [A headset for its own calls](#calls-over-bluetooth) | Yes, not a SIM800C | No | No | No |
| [The music of a phone](#music-over-bluetooth) | Yes, not a SIM800C | No | No | Yes |
| [Files](#files-over-bluetooth) | Yes | No | No | No |
| [Bluetooth Low Energy](#bluetooth-low-energy), with services of its own | No | Yes | Yes | Yes |
| And using those of another device | No | No | Yes | Yes |

All of it is made after the makers' manuals and tested against a module on the PC, not on a real one yet. Tell me how yours does.

Set `CELL_USE_BT` to `1`, and give your device a name:

```c
cell_on(NULL);
cell_bt_on("Greenhouse", NULL);
```

From then on others can find it and pair, for every kind that is on in `cell_config.h`.

The kinds work side by side. One phone can have its calls and its music here, while another device has the serial port. There is one device of each kind at a time. Others do not find a SIM800 while a device is connected to it, so let yours connect to the second one.

#### A serial port without a wire

This is what an HC-05 has, called SPP. An Android phone with any serial terminal app, a PC, or another device talks to yours as over a cable. This one gives back whatever they send, in your loop:

```c
void talk_to_phone(void)
{
    char     text[64];
    uint16_t len;

    /* 0 does not wait. With a time it waits so long for something. */
    if (cell_bt_receive(text, sizeof(text), &len, 0) == CELL_ERR_NONE)
    {
        cell_bt_send(text, len);
    }
}
```

`CELL_EVENT_BT_CONNECTED` and `CELL_EVENT_BT_CLOSED` tell when somebody comes and goes. The other way round, your device connects to one that is near:

```c
void find_printer(void)
{
    cell_bt_device_t devices[8];
    uint8_t          count;

    if (cell_bt_scan(devices, 8, &count) == CELL_ERR_NONE)
    {
        for (uint8_t i = 0; i < count; i++)
        {
            if (strcmp(devices[i].name, "Printer") == 0)
            {
                /* "1234" is its PIN, or NULL for one without. */
                cell_bt_connect(devices[i].address, "1234");
            }
        }
    }
}
```

They pair by themselves the first time. The address never changes, so keep it and leave out the search the next time.

Here too the makers differ:

| | SIM800 | SIM7600 | A7670 | Quectel |
|---|---|---|---|---|
| A PIN of your own, in `cell_bt_on()` | 4 digits, with a newer firmware | No | No | No |
| `cell_bt_connect()` to a device with a PIN, as an HC-05 is | Yes | Yes | No | No |
| What it can send | Any byte | Plain text for sure. Its manual knows only characters | Any byte | Text without quotes and line ends |
| `cell_bt_forget()` | Yes | Yes | Yes | No |

- **A phone that connects to a SIM800 has to send `SIMCOMSPPFORAPP` first**, these 15 characters alone and without a line end. Until then the module takes what the phone sends for AT commands, and the library cannot send. `CELL_EVENT_BT_CONNECTED` comes after that word, and you do not get to see it. A device that yours connects to needs none
- **Without a PIN everybody near can pair and connect.** Find out who it is before you do what they say. On a SIM800, where they could send commands too, set a PIN
- **iPhones cannot use it.** They talk only [Bluetooth Low Energy](#bluetooth-low-energy) to such devices
- One device at a time, of each kind. `cell_bt_connect()` returns `CELL_ERR_BUSY` while one is connected
- What comes waits in `CELL_BT_SIZE` bytes until you read it. When more came than fits, you get what was there, then `CELL_ERR_LOST` once
- A Quectel does not say how long a text is. When a phone sends a line end in the middle of one, what stands behind it is lost, so let the app send line by line
- `CELL_ERR_TIMEOUT` from `cell_bt_connect()` is a device that is not there, and `CELL_ERR_REFUSED` one that does not want to or has another PIN
- The phone book of a phone, which a SIM800 can read, is not in here. [`cell_command()`](#any-at-command) reaches what your module can do beyond this

#### Calls over Bluetooth

With `CELL_USE_BT_PHONE` your device is the hands-free set of a phone, as a car is. The phone's calls are heard at the module's speaker, and its microphone is used. This has nothing to do with the module's own SIM card, so it works without one. The phone connects by itself once it has paired, or you connect to it:

```c
cell_bt_phone_connect("00:1A:7D:DA:71:11", NULL);
cell_bt_phone_volume(80);                       /* 0 to 100 */
cell_bt_phone_dial("+10000000000");             /* NULL calls the last number again */
```

```c
void cell_bt_phone_cb(cell_call_t call, const char *number)
{
    if (call == CELL_CALL_INCOMING)
    {
        printf("%s calls the phone\n", number);
        cell_bt_phone_answer();                 /* Or cell_bt_phone_end() to refuse it. */
    }
}
```

`call` has the same values as for [your own calls](#calls).

The other way round, `cell_bt_headset_connect()` gives the module's own calls to a Bluetooth headset. From then on whoever you call with `cell_call_dial()` is heard there, and the sound comes back to the module when the headset goes.

- A Quectel does not say who calls: `number` is empty, unless it is one that you have called. It sends no keys during a call, and `cell_bt_phone_keys()` returns `CELL_ERR_UNSUPPORTED`. Its lowest volume is not silent
- A SIM800 is asked how the call goes once a second while there is one, so an end can reach you a second late

#### Music over Bluetooth

With `CELL_USE_BT_MUSIC` your device is the speaker of a phone, and has its buttons. `cell.data.bt_playing` says whether it plays:

```c
cell_bt_music_control(CELL_BT_MUSIC_PLAY);
```

There are `STOP`, `PLAY`, `PAUSE`, `NEXT`, `BACK`, `LOUDER` and `QUIETER`. A Quectel has no `PAUSE`, and has to wait until the phone connects. With a SIM800 you can also call `cell_bt_music_connect()`.

#### Files over Bluetooth

With `CELL_USE_BT_FILE` a file of [the module's memory](#files-and-sound) goes to a phone or a PC, and theirs come to you:

```c
/* Somebody has to accept it there, and this waits for up to two minutes. */
cell_bt_file_send("00:1A:7D:DA:71:11", NULL, "report.csv");
```

```c
void cell_bt_file_cb(const char *name)
{
    char     text[128];
    uint16_t len;

    /* "BtReceived\photo.jpg", as the module keeps them in a folder of their own. */
    if (cell_file_read(name, 0, text, sizeof(text), &len) == CELL_ERR_NONE)
    {
        printf("%s begins with %u bytes\n", name, len);
    }

    cell_file_delete(name);
}
```

- `CELL_ERR_REFUSED` is a device that did not take it
- One that comes in with a name of more than 52 bytes, or a comma in it, is refused, since no command could read it
- Every file from a device that has paired is taken. The module has little memory, so delete what you do not need

### Bluetooth Low Energy

This is what iPhones, watches and sensors talk. There is no stream of bytes. One side has a table of values, called characteristics, in groups that are called services. The other side reads and writes them, and is told of new ones. Set `CELL_USE_BLE` to `1`.

Your device has a thermometer and a lamp here. The app nRF Connect on any phone shows both, and is a good first test:

```c
static const cell_ble_row_t services[] =
{
    {"181A", CELL_BLE_SERVICE},
    {"2A6E", CELL_BLE_READ | CELL_BLE_NOTIFY},                                /* The temperature. */
    {"6E400001-B5A3-F393-E0A9-E50E24DCCA9E", CELL_BLE_SERVICE},
    {"6E400002-B5A3-F393-E0A9-E50E24DCCA9E", CELL_BLE_WRITE},                 /* The lamp. */
    {NULL, 0},
};

cell_ble_on("Greenhouse", services);
```

```c
/* 21.5 degrees are 2150. Whoever is connected is told, and others can read it. */
int16_t temperature = 2150;

cell_ble_write("2A6E", &temperature, sizeof(temperature));
```

```c
void cell_ble_cb(const cell_ble_message_t *message)
{
    if (strcmp(message->uuid, "6E400002-B5A3-F393-E0A9-E50E24DCCA9E") == 0)
    {
        HAL_GPIO_WritePin(LAMP_GPIO_Port, LAMP_Pin, (message->data[0] == '1') ? GPIO_PIN_SET : GPIO_PIN_RESET);
    }
}
```

A row has what it can: `CELL_BLE_READ`, `CELL_BLE_WRITE`, `CELL_BLE_WRITE_FAST` without an answer, `CELL_BLE_NOTIFY`, and `CELL_BLE_INDICATE`, where the other end says that it arrived. The table is not copied, so it has to stay where it is.

`cell_ble_write()` returns `CELL_ERR_REFUSED` when the value is set but nobody could be told, as nobody is connected or has asked for it. It is there to be read all the same.

With an A7670 or a Quectel yours can also use the services of a device nearby. Give no table to `cell_ble_on()` then, but one of what you want to `cell_ble_connect()`:

```c
static const cell_ble_row_t heart[] =
{
    {"180D", CELL_BLE_SERVICE},
    {"2A37", CELL_BLE_NOTIFY},      /* The pulse. It comes to cell_ble_cb(). */
    {"180F", CELL_BLE_SERVICE},
    {"2A19", CELL_BLE_READ},        /* The battery. */
    {NULL, 0},
};

void find_heart(void)
{
    cell_bt_device_t devices[8];
    uint8_t          count;
    uint8_t          battery;
    uint16_t         len;

    cell_ble_on("Greenhouse", NULL);
    cell_ble_scan(devices, 8, &count);

    if ((count > 0) && (cell_ble_connect(devices[0].address, heart) == CELL_ERR_NONE))
    {
        cell_ble_read("2A19", &battery, 1, &len);
    }
}
```

- `CELL_MEMORY_SIZE` has to be 1200 at least with BLE, and 1280 is a good size
- A value has up to `CELL_BLE_VALUE` bytes, 20 as shipped, which is what every phone takes. More than that needs a phone that agrees to it, as most do
- One device at a time, and one role at a time: either a table of your own, or the table of another device
- **Turn both kinds on before somebody connects.** On a SIM7600 and a Quectel, turning on Bluetooth or BLE begins the other one anew, and whoever is connected to it has to come back. They have one name for both, the one that was given last
- A SIM7600 sends text only, and cannot send away who is connected: `cell_ble_disconnect()` returns `CELL_ERR_UNSUPPORTED`
- A Quectel always gives a reader `CELL_BLE_VALUE` bytes, with zeros behind the value. What you tell by itself has its own length
- A phone that writes a long value in several pieces to an A7670 reaches you piece by piece
- The order of the bytes in a long UUID is not in Quectel's manual. The library has it as in the examples there. If a phone shows yours backwards, tell me

### The time

```c
cell_time_t now;

if (cell_time_get(&now) == CELL_ERR_NONE)
{
    printf("%u-%02u-%02u %02u:%02u\n", now.year, now.month, now.day, now.hour, now.minute);
}
```

Most networks set the module's clock by themselves, to the time of the place with `now.zone` in quarters of an hour from UTC. `CELL_ERR_ERROR` means that yours did not. Then `cell_time_sync("pool.ntp.org")` sets it to UTC, once you are on the internet.

### Codes

```c
char text[200];

/* What is left on a prepaid card, for example. */
cell_ussd("*100#", text, sizeof(text));
```

A menu is answered the same way: `cell_ussd("2", ...)`.

### Any AT command

Your module can do more than this library has functions for. Send it any command of its manual, and get the answer. This one asks a SIM7600 where it is:

```c
char text[200];

cell_command("AT+CGPS=1", "OK", NULL, 0, 1000);

/* text is "+CGPSINFO: 3113.343286,N,12121.234064,E,250311,072809.3,44.1,0.0,0" then. */
if (cell_command("AT+CGPSINFO", "OK", text, sizeof(text), 1000) == CELL_ERR_NONE)
{
    printf("%s\n", text);
}
```

`"OK"` is what ends it, and 1000 the milliseconds the module may take. `NULL, 0` is for an answer you do not need. When the module refuses, you get `CELL_ERR_ERROR`, and `cell.data.error` has the number it gave, or 0 when you gave no room for the answer.

Some commands say `OK` first and the real result later. Expect the result then, such as `"+CDNSGIP:"` for `AT+CDNSGIP`. [atc's README](https://github.com/nimaltd/at-command#what-to-expect) has a table of them, and says how to name the lines that mean it failed.

Other commands ask for bytes, with a `>` or a word such as `DOWNLOAD`. Give them along, and they go out at the right moment:

```c
/* What the module's own HTTP is to send, after AT+HTTPINIT. */
cell_command_data("AT+HTTPDATA=5,1000", "hello", 5, "OK", NULL, 0, 2000);
```

- Call them from any thread, and from your callbacks except `cell_idle_cb()`. They wait until the module is free
- Do not call atc's own functions for this module. They do not know what the library is doing with it, so your command could come between two of the library's
- A line that comes by itself later on, and that the library does not know, is thrown away. So ask with `AT+CGPSINFO` each time, and do not let the module tell it every second
- Leave alone what the library has set: `AT+CREG`, `AT+CMGF`, `AT+CNMI`, `ATE`, and the internet

### See what goes on

Write this function of atc, and it gets every byte that goes out and comes in. It is the first thing to do when something does not work:

```c
void atc_trace_cb(atc_t *handle, bool sent, const uint8_t *data, uint16_t len)
{
    HAL_UART_Transmit(&huart2, data, len, 100);
}
```

Give that UART the module's baud rate or a higher one. Your PIN and your passwords are in it too.

### With an RTOS

Set `OSAL_RTOS` in your `osal_config.h`:

| Value | For |
|---|---|
| `OSAL_RTOS_NONE` | Bare metal, no RTOS |
| `OSAL_RTOS_CMSIS_V1` | FreeRTOS through CMSIS-RTOS v1, `cmsis_os.h` |
| `OSAL_RTOS_CMSIS_V2` | FreeRTOS through CMSIS-RTOS v2, `cmsis_os2.h` |
| `OSAL_RTOS_THREADX` | ThreadX, `tx_api.h` |

```c
void StartCellTask(void *argument)
{
    cell_init();
    cell_on(NULL);
    cell_net_open("internet", NULL, NULL);

    while (1)
    {
        cell_process();
        osDelay(10);
    }
}
```

Every wait sleeps, and other threads run. Any thread may call any function, and they take turns at the module. One thread calls `cell_process()`, and your callbacks come from it. Give that thread a stack of 2 KB: the deepest call takes about 1 KB, and a callback that calls the library comes on top of `cell_process()`.

Start the RTOS first, and call every function from a thread, `cell_init()` included. `cell_irq()` uses nothing of the RTOS, so the UART's interrupt and the DMA's may have any priority.

---

## 🧰 API

| Function | What it does |
|---|---|
| `cell_err_t cell_init(void)` | Take the UART, and start to receive. Once, before anything else |
| `void cell_irq(uint16_t size)` | From `HAL_UARTEx_RxEventCallback()` |
| `void cell_process(void)` | Look after the module, and call your callbacks |
| `cell_err_t cell_on(const char *pin)`, `cell_err_t cell_off(void)` | Turn the module on or off |
| `cell_err_t cell_register(uint32_t timeout_ms)` | Wait for a network |
| `cell_err_t cell_net_open(const char *apn, const char *user, const char *password)`, `cell_err_t cell_net_close(void)` | Go on the internet, or leave it |
| `cell_err_t cell_time_get(cell_time_t *time)` | The module's clock |
| `cell_err_t cell_time_sync(const char *server)` | Set it to UTC from a time server |
| `cell_err_t cell_ussd(const char *code, char *answer, size_t size)` | Send a code such as `*100#` |
| `cell_err_t cell_command(const char *command, const char *expect, char *answer, size_t size, uint32_t timeout_ms)` | Send [any AT command](#any-at-command), and get its answer |
| `cell_err_t cell_command_data(const char *command, const void *data, uint16_t len, const char *expect, char *answer, size_t size, uint32_t timeout_ms)` | The same, with bytes once the module asks for them |
| `cell_err_t cell_sms_send(const char *number, const char *text)` | Send a message |
| `cell_err_t cell_call_dial(const char *number)` | Call somebody |
| `cell_err_t cell_call_answer(void)`, `cell_err_t cell_call_end(void)` | Answer a call, or end or refuse it |
| `cell_err_t cell_call_keys(const char *keys)` | Send keys: `0` to `9`, `*`, `#`, `A` to `D` |
| `cell_err_t cell_tcp_open(uint8_t *id, const char *host, uint16_t port, bool tls)`, `cell_err_t cell_tcp_close(uint8_t id)` | A connection |
| `cell_err_t cell_tcp_send(uint8_t id, const void *data, size_t len)` | Send bytes |
| `cell_err_t cell_tcp_receive(uint8_t id, void *data, uint16_t size, uint16_t *len, uint32_t timeout_ms)` | Get what came |
| `cell_err_t cell_tcp_listen(uint16_t port)` | [Let clients connect](#being-a-server) to a port, `0` to stop |
| `cell_err_t cell_tcp_accept(uint8_t *id, cell_peer_t *from, uint32_t timeout_ms)` | Take the next one, or wait for it. `from` says who it is, or is `NULL` |
| `cell_err_t cell_tls_trust(const char *certificate)` | Whose servers to trust. `NULL` for anybody's |
| `cell_err_t cell_udp_open(uint8_t *id, const char *host, uint16_t port)`, `cell_err_t cell_udp_close(uint8_t id)` | Packets to and from a server |
| `cell_err_t cell_udp_send(uint8_t id, const void *data, uint16_t len)` | Send one, 1 to 1460 bytes |
| `cell_err_t cell_udp_receive(uint8_t id, void *data, uint16_t size, uint16_t *len, uint32_t timeout_ms)` | Get one |
| `cell_err_t cell_udp_listen(uint8_t *id, uint16_t port)` | [Packets from anybody](#being-a-server), at a port of yours |
| `cell_err_t cell_udp_send_to(uint8_t id, const cell_peer_t *to, const void *data, uint16_t len)` | Send one to somebody |
| `cell_err_t cell_udp_receive_from(uint8_t id, cell_peer_t *from, void *data, uint16_t size, uint16_t *len, uint32_t timeout_ms)` | Get one, and see who sent it |
| `cell_err_t cell_http_get(const char *url, char *answer, size_t size, uint16_t *status)` | Get a page |
| `cell_err_t cell_http_post(const char *url, const char *type, const void *content, size_t len, char *answer, size_t size, uint16_t *status)` | Send something to one |
| `cell_err_t cell_http_open(const char *method, const char *url, const char *headers, const void *content, size_t len, cell_http_t *answer)`, `cell_err_t cell_http_read(void *data, uint16_t size, uint16_t *len)`, `cell_err_t cell_http_close(void)` | The same in pieces, with any method and headers |
| `cell_err_t cell_ftp_open(const char *host, uint16_t port, const char *user, const char *password)`, `cell_err_t cell_ftp_close(void)` | An FTP server |
| `cell_err_t cell_ftp_get(const char *path)`, `cell_err_t cell_ftp_read(void *data, uint16_t size, uint16_t *len)` | Get a file |
| `cell_err_t cell_ftp_put(const char *path, bool append)`, `cell_err_t cell_ftp_write(const void *data, size_t len)` | Send one |
| `cell_err_t cell_ftp_end(void)` | End either, and learn whether it worked |
| `cell_err_t cell_ftp_size(const char *path, uint32_t *size)`, `cell_err_t cell_ftp_command(const char *command, const char *path)` | Its size, and `DELE`, `MKD`, `RMD`, `CWD` |
| `cell_err_t cell_mqtt_connect(const cell_mqtt_config_t *config)`, `cell_err_t cell_mqtt_disconnect(void)` | An MQTT server |
| `cell_err_t cell_mqtt_publish(const char *topic, const void *data, size_t len, uint8_t qos, bool retain)` | Send a message |
| `cell_err_t cell_mqtt_subscribe(const char *topic, uint8_t qos)`, `cell_err_t cell_mqtt_unsubscribe(const char *topic)` | Get the messages of a topic, or no more |
| `cell_err_t cell_file_write(const char *name, const void *data, uint16_t len)` | Write a file into the module |
| `cell_err_t cell_file_read(const char *name, uint32_t offset, void *data, uint16_t size, uint16_t *len)` | Read some of one |
| `cell_err_t cell_file_size(const char *name, uint32_t *size)`, `cell_err_t cell_file_delete(const char *name)` | Its size, and away with it |
| `cell_err_t cell_audio_record(const char *name, bool call)`, `cell_err_t cell_audio_play(const char *name, bool call)`, `cell_err_t cell_audio_stop(void)` | Record, play, and stop either |
| `cell_err_t cell_bt_on(const char *name, const char *pin)`, `cell_err_t cell_bt_off(void)` | [Bluetooth](#bluetooth) on, under a name of 1 to 18 bytes, or off |
| `cell_err_t cell_bt_scan(cell_bt_device_t *devices, uint8_t size, uint8_t *count)` | Look for devices that are near |
| `cell_err_t cell_bt_connect(const char *address, const char *pin)`, `cell_err_t cell_bt_disconnect(void)` | Connect to one, and pair with it if need be |
| `cell_err_t cell_bt_send(const void *data, size_t len)` | Send bytes to the one that is connected |
| `cell_err_t cell_bt_receive(void *data, uint16_t size, uint16_t *len, uint32_t timeout_ms)` | Get what came |
| `cell_err_t cell_bt_forget(void)` | Forget every device that has paired |
| `cell_err_t cell_bt_phone_connect(const char *address, const char *pin)`, `cell_err_t cell_bt_phone_disconnect(void)` | [A phone](#calls-over-bluetooth), for its calls |
| `cell_err_t cell_bt_phone_dial(const char *number)`, `cell_err_t cell_bt_phone_answer(void)`, `cell_err_t cell_bt_phone_end(void)` | Call somebody with it, answer, end or refuse |
| `cell_err_t cell_bt_phone_keys(const char *keys)`, `cell_err_t cell_bt_phone_volume(uint8_t percent)` | Send keys, and say how loud it is here |
| `cell_err_t cell_bt_headset_connect(const char *address, const char *pin)`, `cell_err_t cell_bt_headset_disconnect(void)` | A headset, for the module's own calls |
| `cell_err_t cell_bt_music_connect(const char *address, const char *pin)`, `cell_err_t cell_bt_music_disconnect(void)` | [A phone](#music-over-bluetooth), for its music |
| `cell_err_t cell_bt_music_control(cell_bt_music_t what)` | Play, stop, go on to the next song, louder |
| `cell_err_t cell_bt_file_send(const char *address, const char *pin, const char *name)` | [Send a file](#files-over-bluetooth) |
| `cell_err_t cell_ble_on(const char *name, const cell_ble_row_t *services)`, `cell_err_t cell_ble_off(void)` | [Bluetooth Low Energy](#bluetooth-low-energy) on, with your table or `NULL` to use another's, or off |
| `cell_err_t cell_ble_scan(cell_bt_device_t *devices, uint8_t size, uint8_t *count)` | Look for devices that are near |
| `cell_err_t cell_ble_connect(const char *address, const cell_ble_row_t *services)`, `cell_err_t cell_ble_disconnect(void)` | Use the services of one |
| `cell_err_t cell_ble_write(const char *uuid, const void *data, uint16_t len)` | Set a value, and tell it, or write one of the other device |
| `cell_err_t cell_ble_read(const char *uuid, void *data, uint16_t size, uint16_t *len)` | Get one |

### Callbacks

All there are. They are yours to write, each once and anywhere in your code, and one you leave out does nothing:

| Callback | When | It needs |
|---|---|---|
| `void cell_event_cb(cell_event_t event)` | [Something changed](#what-happens-and-when): the module, the network, the internet, a connection | |
| `void cell_sms_cb(const cell_sms_t *sms)` | [An SMS](#sms) came | `CELL_USE_SMS` |
| `void cell_call_cb(cell_call_t call, const char *number)` | [A call](#calls) comes in, is answered or is over | `CELL_USE_CALL` |
| `void cell_call_key_cb(char key)` | A key was pressed at the other end of the call | `CELL_USE_CALL` |
| `void cell_mqtt_cb(const cell_mqtt_message_t *message)` | [An MQTT message](#mqtt) came, or a piece of a long one | `CELL_USE_MQTT` |
| `void cell_bt_phone_cb(cell_call_t call, const char *number)` | [A call of the phone](#calls-over-bluetooth) comes in, is answered or is over | `CELL_USE_BT_PHONE` |
| `void cell_bt_file_cb(const char *name)` | [A file](#files-over-bluetooth) came over Bluetooth | `CELL_USE_BT_FILE` |
| `void cell_ble_cb(const cell_ble_message_t *message)` | [A value](#bluetooth-low-energy) came over Bluetooth Low Energy | `CELL_USE_BLE` |
| `void cell_idle_cb(void)` | [A call of yours waits](#how-long-a-call-takes), over and over until it is done | Bare metal, no RTOS |
| `void atc_trace_cb(atc_t *handle, bool sent, const uint8_t *data, uint16_t len)` | [Bytes went out or came in](#see-what-goes-on). It is atc's | |

What stands under "It needs" is a line of `cell_config.h` that has to be 1. Without it the callback is not there and is never called.

The first eight come from `cell_process()`, and may call every function of the library. One exception: `cell_mqtt_cb()` also comes from an MQTT call that waits for the server, so of the MQTT calls it [may only publish with qos 0](#mqtt). `cell_idle_cb()` and `atc_trace_cb()` come in the middle of a call, so they may call no function of the library.

### Errors

| Error | Means |
|---|---|
| `CELL_ERR_NONE` | Done. It is 0 |
| `CELL_ERR_INVALID` | An argument out of range, a text that is too long or has a quote in it, or no `cell_init()` |
| `CELL_ERR_BUSY` | What it needs is in use, or the call came from `cell_idle_cb()` |
| `CELL_ERR_UART` | The command did not go out |
| `CELL_ERR_TIMEOUT` | No answer in time, or nothing came in the time you gave |
| `CELL_ERR_ERROR` | The module refused. `cell.data.error` has the reason it gave, or 0 |
| `CELL_ERR_SIZE` | It worked, but the answer is longer than its room, and cut |
| `CELL_ERR_LOST` | Bytes were lost on the way in |
| `CELL_ERR_MUTEX` | The RTOS could not create the mutex, usually a heap that is too small, or no `cell_init()` |
| `CELL_ERR_OFF` | The module is off, or does not answer |
| `CELL_ERR_SIM` | No SIM card, or it does not work. Call `cell_on()` again once it is in |
| `CELL_ERR_PIN` | The card wants a PIN or a PUK, or refused the PIN |
| `CELL_ERR_NETWORK` | No network has the module, or it is not on the internet |
| `CELL_ERR_CLOSED` | The connection is over |
| `CELL_ERR_REFUSED` | The server or the network said no. `cell.data.error` has the reason |
| `CELL_ERR_UNSUPPORTED` | This module cannot do it |

Only `cell_irq()` may be called from an interrupt.

A `NULL` pointer where one is needed is a bug in the calling code, so it is not returned as an error: `assert_param()` stops at it, the way the HAL does. That needs **Enable Full Assert** in CubeMX (Project Manager, Code Generator), which defines `USE_FULL_ASSERT`. Turn it on while developing, and a `NULL` lands in `assert_failed()` with the file and line. Without it, nothing checks.

---

## 🧪 Running the tests

The tests run on your PC, not on hardware. They have a module that answers as the makers' manuals say, with a SIM card, a network, servers behind it and a clock that moves by the microsecond. It hangs, restarts, goes off in the middle of a command, takes only a part of what it is given and answers too late. Any command it does not know fails the test. All of it runs for each family of modules, for each way to power one, with an RTOS and bare metal. You need cmake and any C compiler, nothing else: [Unity](https://github.com/ThrowTheSwitch/Unity) is vendored into `test/unity/`. atc is taken from the folder beside this one, or fetched from GitHub.

One command does everything:

```bash
python test/run_tests.py
```

It configures, builds and runs the suites, then tells you plainly whether they passed. Add `--clean` to start from an empty build folder.

If you prefer doing it by hand:

```bash
cmake -S test -B test/build
cmake --build test/build
ctest --test-dir test/build --output-on-failure
```

---

## ⬆️ Coming from version 5

gsm_v5 is kept as the release [5.1.7](https://github.com/nimaltd/cellular/releases/tag/5.1.7), for a project that stays on it. That one is for the SIM800 on the LL driver, and needs [atc 3.0.3](https://github.com/nimaltd/at-command/releases/tag/3.0.3). This one is on the HAL, and every name is new:

| Was | Is now |
|---|---|
| `gsmConfig.h`, `atcConfig.h` | `cell_config.h`, and `osal_config.h` for the RTOS |
| LL and `gsm_rxCallback()` in the UART's interrupt | HAL, and `cell_irq(Size)` in `HAL_UARTEx_RxEventCallback()` |
| `_GSM_KEY_GPIO`, `_GSM_PWR_CTRL_GPIO` | `CELL_POWER_PORT` and `CELL_POWER_PIN`, for the one that `CELL_POWER` names |
| `_GSM_SIM_DETECTOR` | Nothing. Call `cell_on()` when the card is in |
| `_GSM_DEBUG` | [`atc_trace_cb()`](#see-what-goes-on) |
| `gsm_init()`, `gsm_power(true)`, `gsm_enterPinPuk("1234")` | `cell_init()`, `cell_on("1234")` |
| `gsm_power(false)` | `cell_off()` |
| `gsm_loop()` | `cell_process()` |
| `gsm_waitForRegister(30)`, `gsm_registered()` | `cell_register(30000)`, `cell.data.registered` |
| `gsm_getIMEI()`, `gsm_getModel()`, `gsm_getVersion()` | `cell.info.imei`, `cell.info.model`, `cell.info.version` |
| `gsm_getSignalQuality_0_to_100()`, `gsm_getServiceProviderName()` | `cell.data.signal`, `cell.data.network` |
| `gsm_ussd("*100#", answer, sizeof(answer), 10)` | `cell_ussd("*100#", answer, sizeof(answer))` |
| `gsm_msg_send()`, `gsm_callback_newMsg()` | `cell_sms_send()`, `cell_sms_cb()` |
| `gsm_msg_read()`, `gsm_msg_delete()`, `gsm_msg_textMode()`, `gsm_msg_selectStorage()`, `gsm_msg_selectCharacterSet()` | Nothing. The library does all of it |
| `gsm_call_dial(number, 30)`, `gsm_call_answer()`, `gsm_call_end()` | `cell_call_dial(number)`, `cell_call_answer()`, `cell_call_end()` |
| `gsm_callback_newCall()`, `gsm_callback_endCall()`, `gsm_callback_dtmf()` | `cell_call_cb()`, `cell_call_key_cb()` |
| `gsm_dtmf("12", 200)` | `cell_call_keys("12")` |
| `gsm_tonePlay()` | `cell_command("AT+STTONE=1,1,500", "OK", NULL, 0, 1000)` |
| `gsm_gprs_setApName()`, `gsm_gprs_connect()`, `gsm_gprs_disconnect()` | `cell_net_open("internet", NULL, NULL)`, `cell_net_close()` |
| `gsm_gprs_httpInit()`, `httpGet()`, `httpRead()`, `httpTerminate()` | `cell_http_get()`, or `cell_http_open()`, `cell_http_read()` and `cell_http_close()` |
| `httpSetContent()`, `httpSendData()`, `httpPost()` | `cell_http_post()` |
| `httpSetUserData()` | The headers of `cell_http_open()` |
| `gsm_gprs_ftpLogin()`, `ftpUploadBegin()`, `ftpUpload()`, `ftpUploadEnd()`, `ftpQuit()` | `cell_ftp_open()`, `cell_ftp_put()`, `cell_ftp_write()`, `cell_ftp_end()`, `cell_ftp_close()` |
| `ftpCreateDir()`, `ftpRemoveDir()`, `ftpRemove()`, `ftpIsExistFolder()` | `cell_ftp_command()` with `"MKD"`, `"RMD"`, `"DELE"`, `"CWD"` |
| `gsm_gprs_mqttConnect()` with eight arguments | `cell_mqtt_connect()` with a `cell_mqtt_config_t` |
| `mqttPublish()`, `mqttSubscribe()`, `gsm_callback_mqttMessage()` | `cell_mqtt_publish()`, `cell_mqtt_subscribe()`, `cell_mqtt_cb()` |
| `ntpServer()`, `ntpSyncTime()`, `ntpGetTime()` | `cell_time_sync()`, `cell_time_get()` |
| `gsm_gprs_cert()` | `cell_tls_trust()`, with the certificate itself |
| `gsm_fs_create()`, `gsm_fs_write()`, `gsm_fs_get_size()` | `cell_file_write()`, `cell_file_size()` |
| `gsm_callback_networkRegister()`, `gprsConnected()`, `mqttDisconnect()` and the like | `cell_event_cb()` |
| `gsm_callback_simcardNotInserted()`, `simcardPinRequest()` | `CELL_ERR_SIM` and `CELL_ERR_PIN` from `cell_on()` |
| `gsm_lock()`, `gsm_unlock()` | Nothing. Every call takes its turn by itself |
| `true` when it worked | `CELL_ERR_NONE`, which is 0. So check for it by name |

The [changelog](CHANGELOG.md) lists what is new and what is fixed.

---

## 🛠️ Troubleshooting

Begin with [`atc_trace_cb()`](#see-what-goes-on): it shows whether the module says anything at all.

**`CELL_ERR_OFF` from `cell_on()`.** Nothing comes in: TX and RX swapped, no common ground, no `cell_irq()` in the callback, `MX_DMA_Init()` after the UART's init, or a module that does not come on. Its status LED tells about the last. Garbage comes in: the baud rate, or a level shifter that is missing.

**It comes on, and goes off some seconds later.** The supply, nearly always. The module takes its 2 A when it looks for the network.

**`CELL_ERR_INVALID` from `cell_init()`.** It comes before the UART's init, or the DMA of the UART's TX is not in Normal mode.

**`CELL_ERR_SIM`.** The card is not in, is the wrong way round, or has no contact. Try it in a phone.

**It never registers.** The antenna, a card that is not active yet, or a network that has no 2G any more for a SIM800. `cell_command("AT+COPS=?", "OK", ...)` with 180000 ms lists the networks it hears.

**`CELL_ERR_ERROR` from `cell_net_open()`.** The APN is another one. Your operator's page has it, and so has a phone with the same card.

**HTTPS or TLS fails, and plain connections work.** `CELL_ERR_UNSUPPORTED` is a SIM800 with an older firmware. Else the server may want a newer TLS than the module knows, or the certificate you gave `cell_tls_trust()` is not the authority's.

**Nobody gets through to `cell_tcp_listen()`.** The SIM card has no public address, [as most have none](#being-a-server). When it has one, the operator may still close some ports.

**`CELL_ERR_LOST` now and then.** The loop stays away for longer than the memory lasts, 44 ms with 1024 bytes at 115200 baud. A larger `CELL_MEMORY_SIZE`, or `cell_process()` more often.

**A phone is paired and connected, and nothing comes.** With a SIM800 the phone has to send [`SIMCOMSPPFORAPP`](#bluetooth) first, and its app must not add a line end to that.

**The watchdog bites during a call.** Refresh it in `cell_idle_cb()`.

## 🤝 Contributing

Bug reports and pull requests are welcome. A module that is not in the lists needs one file, as `cell_quectel.c` is one. See [CONTRIBUTING.md](CONTRIBUTING.md) for the style rules and how to run the tests. Nothing to sign, just open a pull request.

---

## 💖 Support

I write these libraries in my own time and give them away, because good tools should be easy to get. If this one saved you an afternoon, there are two things that genuinely help:

**⭐ Star the repo.** It costs you one click, it helps other engineers find the library, and it is the main reason I keep going.

**☕ [Buy me a coffee on Ko-fi](https://ko-fi.com/nimaltd).** Any amount is a real motivation to keep writing, documenting and maintaining this work.

[![GitHub](https://img.shields.io/badge/GitHub-Follow-black?style=for-the-badge&logo=github)](https://github.com/NimaLTD)
[![YouTube](https://img.shields.io/badge/YouTube-Subscribe-red?style=for-the-badge&logo=youtube)](https://youtube.com/@nimaltd)
[![Instagram](https://img.shields.io/badge/Instagram-Follow-purple?style=for-the-badge&logo=instagram)](https://instagram.com/github.nimaltd)
[![LinkedIn](https://img.shields.io/badge/LinkedIn-Connect-blue?style=for-the-badge&logo=linkedin)](https://linkedin.com/in/nimaltd)
[![Email](https://img.shields.io/badge/Email-Contact-red?style=for-the-badge&logo=gmail)](mailto:nima.askari@gmail.com)
[![Ko-fi](https://img.shields.io/badge/Ko--fi-Support-orange?style=for-the-badge&logo=ko-fi)](https://ko-fi.com/nimaltd)

---

## 📜 License

Apache License 2.0. See [LICENSE.md](LICENSE.md).

You are free to use this in commercial and closed source products. What the license asks in return is that you keep the copyright notice and pass along the [NOTICE](NOTICE) file, so the credit travels with the code.

The test folder vendors [Unity](https://github.com/ThrowTheSwitch/Unity) under its own MIT license, kept in [test/unity/LICENSE.txt](test/unity/LICENSE.txt). It is only used for testing and is not part of what you flash to a device.
