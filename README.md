# TRS-IO

> **About this fork.** This repository is a fork of
> [apuder/TRS-IO](https://github.com/apuder/TRS-IO). Its sole purpose is to add
> **WebSocket support** (`ws://` and `wss://`) on top of the great work done
> there. Everything else in TRS-IO (the hardware, the FPGA designs, RetroStore,
> FreHD emulation, SMB and SD card access, TCP, the virtual printer and
> PocketTRS) comes from the original project. We're very grateful to everyone
> who built it and contributed to it. See [WebSocket client](#websocket-client)
> below for what this fork adds.

TRS-IO gives a TRS-80 Model 1/III online capabilities and provides
access to a variety of services. TRS-IO currently features the
following capabilities:

1. Access to the <a href="https://retrostore.org">RetroStore</a>
2. <a href="http://frehd.com">FreHD</a> emulation
3. Access to files mounted on a SMB share or located on a micro-SD card
4. Access to remote servers via TCP
5. Virtual printer support
6. A WebSocket client (`ws://` and `wss://`) with background receive (added by this fork, see [below](#websocket-client))

The TRS-IO versions for the Model 1 and Model III have some additional features that
are explained below. The following sections give an overview of TRS-IO as well as setup
instructions. This Github repository contains the complete source code
as well as the KiCad schematics for the PCB (Printed Circuit Board).
For the following descriptions it is assumed that an assembled TRS-IO
card is available.

### Quickstart: putting a build on your device

This section takes a ready-made build and puts it on a TRS-IO device. No
compiler is needed.

> **New Model 1 or Model III card?** These steps update the ESP32 only. The
> card's Tang Nano 9K FPGA must already be programmed. Its bitstream isn't part
> of the builds: create it with Gowin's tools from the project for your card
> version in [src/fpga](src/fpga).

#### 1. Download the build for your board

| Device | Board name | How to install |
| --- | --- | --- |
| TRS-IO card for the Model 1 | `trs-io-m1` | USB |
| TRS-IO card for the Model III | `trs-io-m3` | USB |
| TRS-IO++ | `trs-io-pp` | Web interface, or USB |
| MiniTRS | `mini-trs` | Web interface, or USB |

* **From a release:** open [Releases](../../releases) and download
  `<board>-<version>.zip` for USB, or `<board>-<version>-update.tar` for the
  web interface.
* **From the latest build:** if there is no release yet, sign in to GitHub and
  open the [Build workflow](../../actions/workflows/build.yml). Click the newest
  run with a green check mark and download `firmware-<board>` under
  **Artifacts**. Unzip it to get the same files as in a release.

#### 2a. Install over USB

Unzip `<board>-<version>.zip`. The folder holds several image files and
`flash_args`, which tells the flashing tool where each one goes. One command
writes them all. You need [Python 3](https://www.python.org/downloads/).

Connect a USB **data** cable to the ESP32's micro-USB port, not the Nano 9K's
USB-C port. If both the ESP32 and the Nano 9K will be connected to USB, remove
the "VU" jumper first (see [Power Supply](#power-supply)). Then open a terminal
in the unzipped folder, the one that contains `flash_args`.

**Windows** (PowerShell). Find the port in Device Manager under *Ports (COM &
LPT)* and use it in place of `COM5`:

```powershell
py -m pip install esptool
py -m esptool --chip esp32 -p COM5 -b 921600 write_flash "@flash_args"
```

**macOS**. Find the port with `ls /dev/cu.*` and use it in place of
`/dev/cu.usbserial-0001`:

```sh
python3 -m venv ~/esptool-env
~/esptool-env/bin/python -m pip install esptool
~/esptool-env/bin/python -m esptool --chip esp32 -p /dev/cu.usbserial-0001 -b 921600 write_flash "@flash_args"
```

**Linux**. Find the port with `ls /dev/ttyUSB* /dev/ttyACM*` and use it in
place of `/dev/ttyUSB0`. On Debian and Ubuntu, first run
`sudo apt install python3-venv`:

```sh
python3 -m venv ~/esptool-env
~/esptool-env/bin/python -m pip install esptool
~/esptool-env/bin/python -m esptool --chip esp32 -p /dev/ttyUSB0 -b 921600 write_flash "@flash_args"
```

The install lines are only needed the first time.

#### 2b. Install from the web interface (TRS-IO++ and MiniTRS)

Open [trs-io.local](http://trs-io.local), click **Upload Firmware** and choose
the `-update.tar` file. This is the best way to update these boards, because it
also reprograms the FPGA. Leave the power on until the status LED is no longer
blue.

#### 3. Check that it worked

Restart the device. Saved settings such as WiFi are kept. On a new device the
status LED blinks white: continue with [Configuring
TRS-IO](#configuring-trs-io).

#### If flashing fails

* **No port shows up:** try another cable, since some only carry power. If that
  doesn't help, install the driver for the USB chip on your ESP32 module,
  usually
  [CP210x](https://www.silabs.com/developer-tools/usb-to-uart-bridge-vcp-drivers)
  or [CH340](https://www.wch-ic.com/downloads/CH341SER_EXE.html).
* **It stops at "Connecting...":** hold the ESP32 module's BOOT button until
  writing starts. On a TRS-IO++, hold PTRS RST, press ESP RST, and keep holding
  PTRS RST for a few more seconds before you run the command.
* **It fails partway through:** use `-b 115200` instead of `-b 921600`.
* **"Permission denied" on Linux:** run `sudo usermod -aG dialout $USER`, then
  log out and back in.
* **It warns about the flash size:** the firmware is built for ESP32 modules
  with 16 MB of flash.

To make a build yourself or publish a release, see
[doc/releasing.md](doc/releasing.md).

### Overview

The figure below depicts the overall architecture. The TRS-80 machine
is connected to TRS-IO via the I/O bus.  TRS-IO has a WiFi module that
connects to the local WiFi router. This allows TRS-IO to connect to
the Internet and access various services. Note that TRS-IO can only
connect to a 2.4 GHz WiFi network. It is recommended to use an IPEX
antenna to improve WiFi reception.

<img src="doc/trs-io-architecture.png" />

### Prerequisites

TRS-IO requires a TRS-80 Model III with 48kB of RAM or a Model 1 with 16kB of RAM.
Floppy disk drives or a cassette tape are not required.


### Power Supply

There are two versions of TRS-IO that are tailored to the Model 1 and Model III. Each version makes use of an ESP32 microcontroller
as well as a Tang Nano 9K FPGA. Both the ESP32 microcontroller as well as the Nano 9K need to be powered. There are two ways of doing
this.

* Power each module independently via two USB cables that connect to the ESP32's micro-USB and the Nano 9K's USB-C connector.
  For this option, the "VU" jumper (mentioned below), <b>SHOULD NOT BE USED</b>.
* Power the ESP32 via the Nano 9K or vice versa. For this option, only one of the modules need to be provided with power. This option
  requires the "VU" jumper.
  
In the following, each variant of TRS-IO is explained in detail.

### TRS-IO for the Model III

The following figure shows the top view of the TRS-IO card for the Model III:

<img src="doc/TRS-IO-M3-v2_2-labels.png" width="60%" />

1. 50-pin I/O bus connector
2. High resolution graphics connector
3. 3.5mm audio jack
4. VU jumper
5. HDMI connector
6. Micro-SD card reader
7. Multi-color status LED
8. Micro-USB and USB-C connector
9. Status button

The TRS-IO card needs to be connected to the TRS-80 Model III's I/O
bus via a 50-pin ribbon cable (1). Furthermore, the TRS-IO card needs
a separate power supply via a standard 5V USB charger. Please refer
to the previous section regarding the power supply. The status button
(9) and the multi-color status LED (7) will be explained in the
configuration section. The micro-SD card reader is underneath the
Nano 9K module (6). The 3.5mm audio jack (3) can be connected to a standard
speaker for game sound and Orchestra 90 support. If the high resolution
connectors (2) are connected to the TRS-80, the HDMI connector (5) will
generate a video signal.


### TRS-IO for the Model 1

The following figure shows the top view of the TRS-IO card for the Model 1:

<img src="doc/TRS-IO-M1-v1_3-labels.png" width="60%" />

1. 40-pin I/O bus connector
2. Micro-SD card reader
3. HDMI connector
4. Micro-USB and USB-C connector
5. Multi-color status LED
6. Status button
7. VU jumper

The TRS-IO version for the Model 1 features a 40-pin connector that can
directly be connected via a ribbon cable to the I/O bus of a Model 1.
This version of TRS-IO offers the following features:

* HDMI signal of the M1's video screen that includes game sound.
* Upper 32kB RAM (emulated by the Nano 9K FPGA) for a total of 48kB of total RAM.
* 25ms heartbeat timer to trigger the realtime clock.
* FreHD auto-boot for an unmodified M1.

The HDMI connector (3) can be used instead of a CRT monitor. TRS-IO for the M1
also emulates the LE18 graphics cards. The color of the HDMI signal can
be set to white (X=0), green (X=1), and amber (X=2) via the following OUT statements:

```OUT 31,0:OUT 31,5:OUT 31,X```

Please refer to an earlier section on how to provide power to TRS-IO.


### Configuring TRS-IO

The core of the TRS-IO card is an ESP32 microcontroller that features
a WiFi module that is used to connect to a WiFi router. After
physically connecting the TRS-IO card to a TRS-80 Model 1/III as
explained in the previous sections, the WiFi module on the ESP32
microcontroller first needs to be be configured with the credentials
of the local WiFi network.

While in setup mode, the TRS-IO's status LED will continuously blink
in white to indicate that it has not yet been configured. While in
that mode, TRS-IO will create an open access point called
"TRS-IO". Use a laptop to connect to this WiFi network and then use a
browser to visit URL <a
href="http://trs-io.local">trs-io.local</a>. The following web page
should appear in the browser:

<img src="doc/trs-io-web-ui.png" width="50%" />

Some hosts do not correctly handle mDNS that is used to resolve <a
href="http://trs-io.local">trs-io.local</a>. In that case, visit the
IP address <a href="http://192.168.4.1">192.168.4.1</a> instead.
The web interface shown above can be used to configure SSID and password of the WiFi
network that TRS-IO should connect to, the local timezone as well as
the credentials of a SMB share. For open networks leave the WiFi
password field empty. Note that TRS-IO cannot connect to WiFi networks
that use a capture portal. The timezone as well as the SMB share are
not required but will result in limited functionality.

Once all the information is provided, click on submit to upload the
parameters. TRS-IO will automatically reboot and try to connect to the
specified WiFi network. If successful, the LED will turn green for a
few seconds. If the credentials are wrong or if the specified WiFi
network is not accessible, the LED light will turn permanently red.

Note that TRS-IO will store all parameters in its local flash memory,
so the setup only needs to be performed once. Once TRS-IO is connected
to a WiFi router, it should still be possible to access URL <a
href="http://trs-io.local">trs-io.local</a> from a browser on the same
WiFi network. If mDNS is not supported by the host, the following BASIC
program can be used to determine TRS-IO's local IP address that was
assigned by the router:

```
10 OUT 236,16
20 OUT31,0:OUT31,4
30 C=INP(31):IF C=0 THEN END
40 PRINT CHR$(C);
50 GOTO 30
```

The web interface will also display two icons to indicate the status
of the SMB share and the micro-SD card (see screenshot above). Green
icons indicate that TRS-IO has access. Red icons indicate an error.
In that case, hovering the mouse over the red icon will display the
error message. It should be noted that TRS-IO needs to be rebooted
whenever a micro-SD card is inserted or ejected.

Pushing the status button will make the LED flash twice. The first time for
the WiFi status (green: WiFi connected; red: WiFi not connected) and a
second time for the SMB status (green: connected to SMB share; red:
not connected to SMB share). With proper configuration parameters, the
LED should flash green twice. Holding down the push button for more
than three seconds will erase all configuration parameters and place
TRS-IO back into setup mode (status LED flashing white). This
might be necessary if TRS-IO is moved to a different WiFi network.

The status LED indicates the state of TRS-IO:

* Blinking white: TRS-IO is not configured. It will create an open WiFi access point named "TRS-IO"
* Solid green: when TRS-IO has been configured with WiFi credentials and TRS-IO was able
  to connect to the WiFi network, the status LED will light in solid green for several seconds.
* Solid red: TRS-IO was configured with WiFi credentials but it was not possible to connect to the specified
  network. The reason could be wrong credentials or the specified network is itself offline. The push button can be
  used to reset TRS-IO into setup mode in case different credentials need to be provided.
* Solid blue: TRS-IO performs an OTA (Over-the-Air) update. TRS-IO will automatically detect
  newer firmware versions and will download and install the new firmware. The status LED will light solid blue during
  this process.
* Off: the status LED will be off during regular operations when TRS-IO is connected to the specified
  WiFi network and ready to accept commands from the TRS-80 Model III.
 
### WebSocket client

*Added by this fork.* TRS-IO can hold one WebSocket connection for the
TRS-80. The ESP32 handles the network, TLS and WebSocket work and buffers
incoming messages (64 KB, or 16 KB on a board without PSRAM), so the Z80 only ever
copies bytes over port 31. The TRS-80 talks to it as TRS-IO module 2.

#### Configuring the WebSocket

Open the TRS-IO web interface ([trs-io.local](http://trs-io.local)) and fill
in the **WebSocket** section:

| Setting | Meaning |
| --- | --- |
| URL | The server to connect to, for example `wss://echo.websocket.org`. Required unless your program passes its own URL. |
| Headers | Optional extra HTTP header lines for the handshake, for example `Authorization: Bearer abc123`. |
| Subprotocol | Optional `Sec-WebSocket-Protocol` value, if the server needs one. |
| Channel, Name | Optional. The channel to join on a [websocketeer](https://github.com/ajwilkinson/websocketeer) server, and the name to use there. This lets several machines talk to each other. See [doc/websocket.md](doc/websocket.md#channels). |
| Certificates | **Verify** (default) checks `wss://` servers against a bundle of common public CAs. **Accept any** skips certificate checks. Only use that on a network you trust. |
| Trusted cert | Optional PEM certificate, for example your server's self-signed certificate. When set, only this certificate is trusted. The host name must still match. This is the safer way to use a self-signed server. |

Click submit to save. Settings are kept in flash. TRS-IO doesn't connect at
boot: it connects only when a TRS-80 program asks it to, and it doesn't
reconnect on its own. If the server sends faster than the TRS-80 reads and
that buffer fills, new messages are dropped and the program is told.

#### Using it from the TRS-80

There are two ways to use the WebSocket:

1. **Directly over port 31.** This works on any DOS and model, with your
   program polling for data. The command set (connect, status, send,
   receive, close) is described in [doc/websocket.md](doc/websocket.md).
   [examples/trs-nic/WSECHO.BAS](examples/trs-nic/WSECHO.BAS) is a short
   BASIC test for the Model I that needs nothing else. It's a good first
   check after setting the URL.
2. **Through WSDRV, the background driver** (Model I, LDOS 5.3.1). Run
   `WSDRV` at `LDOS Ready`. The driver loads into high memory and hooks LDOS's
   25 ms heartbeat. When TRS-IO signals that data has arrived, WSDRV copies it
   into a 2 KB buffer in TRS-80 memory. Your program reads messages from there
   whenever it's ready, without waiting on the network. Source and build
   instructions are in [src/trs/wsdrv](src/trs/wsdrv).

WSDRV can be used from several languages. Each example folder has a
GUIDE.md that walks through the code line by line:

| Language | Example | Interface |
| --- | --- | --- |
| BASIC (any Level II Disk BASIC) | [WSUSR.BAS](examples/websocket/basic/WSUSR.BAS) | `USR` calls with a parameter array |
| LDOS 5.3.1 Disk BASIC | [WSCMD.BAS](examples/websocket/basic/WSCMD.BAS) | `CMD"WS OPEN"`, `CMD"WS SEND",M$`, `CMD"WS RECV",M$,L%` ... |
| C (SDCC) | [examples/websocket/c](examples/websocket/c) | `ws_open`, `ws_send`, `ws_recv` ... |
| Z80 assembly | [examples/websocket/asm](examples/websocket/asm) | the driver's jump table |
| FORTRAN-80 | [examples/websocket/fortran](examples/websocket/fortran) | `CALL WSOPEN(IST)` ... |

[examples/websocket/README.md](examples/websocket/README.md) has the overview
and the driver's calling conventions.

#### Status

The firmware side builds for all boards. WSDRV and the examples build, except
the FORTRAN-80 sources, which need Microsoft M80/F80 on a TRS-80 or an
emulator. None of it has been tested on real hardware or in an emulator yet,
so please report what you find.

#### Building

The firmware builds with ESP-IDF 4.4.7, the same as the original project:
`make BOARD=trs-io-m1 build` in `src/esp`. WSDRV and the examples need
`z80asm`, SDCC 4.2 or later, and `python3`: run `make` in each folder. On
Windows, all of this works under WSL2 (Ubuntu). Notes on moving the firmware
to a newer ESP-IDF are in [doc/UpgradePath.md](doc/UpgradePath.md).

### FreHD

TRS-IO is compatible with the popular <a
href="http://frehd.com">FreHD</a> hard disk emulator. The FreHD disk
images can either be stored on a SMB share or on a micro-SD card.
If a micro-SD card is inserted, it will take precedence over
a mounted SMB share. Once TRS-IO is configured to access a SMB share,
simply copy the required files such as <a
href="http://members.iinet.net.au/~ianmav/trs80/downloads.htm">FREHD.ROM</a>
to the SMB share. Alternatively, the disk images can be transferred
to the micro-SD card. The IMPORT/EXPORT utilities will access files on the
SMB share or micro-SD card respectively.


### Virtual Printer Interface

TRS-IO support a virtual printer interface. Visiting <a
href="http://trs-io.local/printer">trs-io.local/printer</a> from a browser
will open the printer interface. Any printer output from the M1/MIII will
be displayed in the printer interface. If the host cannot resolve the mDNS name
trs-io.local, the above BASIC program can be used to determine the TRS-80's
IP address.


 ### Launching the native RetroStore Client

The <a href="https://retrostore.org">RetroStore</a> hosts applications
for the Tandy Radio Shack vintage computers and allows to seamlessly
download and run these applications without the need of cassettes or
floppy disks. TRS-IO acts as a gateway to the <a
href="https://retrostore.org">RetroStore</a>. This requires to run a
program on the TRS-80 that interfaces with TRS-IO. This program is
available as a regular <a
href="https://github.com/apuder/TRS-IO/raw/master/src/esp/components/retrostore/rsclient.cmd">CMD</a>
executable.  For TRS-80 machines with attached physical floppy disks,
this CMD executable can be copied to a floppy disk and launched the
usual way. For TRS-80 machines that have neither floppy disk drives
nor cassette drives, it is also possible to bootstrap the native
client via the following short BASIC program:
 
 ```BASIC
 10 OUT236,16
 20 OUT31,3
 30 OUT31,1
 40 N=INP(31)+256*INP(31)
 50 FOR X=1 TO N:POKE20735+X,INP(31):NEXT
 RUN
 SYSTEM
 *? /20736
 ```
 
The above BASIC program will download the CMD executable from TRS-IO
and launch the native client.  Note that this procedure needs to be
repeated every time the TRS-80 is turned on.
 
### Using the native RetroStore Client

After successfully launching the native RetroStore client, the monitor
of the TRS-80 should look like this:
 
<img src="doc/rsclient-1.png" width="60%"/>
 
The screenshot above shows the main menu of the native RetroStore
client. The arrow indicates the currently selected menu item.  The up
and down cursor keys can be used to move between the various menu
items. Hitting the ENTER key will activate the currently selected
menu item. Pressing CLEAR or BREAK in sub-menus will return to the
previous menu.
 
Keyboard controls:
 
 * Cursor up/down: toggle menu selection
 * ENTER: select current menu selection
 * BREAK/CLEAR: exit to previous screen

