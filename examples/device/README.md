# EdgeZ device implementations

Shared LwM2M objects and chip-specific adapters belong here. Keep protocol
behavior in `common/` and hardware, RTOS, network and allocation operations in
`ports/<chip>/`. A port must not depend on sibling source repositories.

| Directory | Responsibility | Status |
| --- | --- | --- |
| `common/` | Camera 5001, timed WNM 31026, connection watchdog 31027 | Host-tested |
| `ports/stm32n6/` | STM32N657 NE302 camera, ThreadX, lwIP, Morse WNM adapter | Firmware compiled; hardware validation pending |
| `tests/` | Shared-object and STM32 adapter tests with mock hardware | ASan/UBSan |

Additional chips (for example nRF54 and ESP32) should add their own port
alongside STM32N6 and reuse the common objects. Their existing implementations
in device-driver have not been imported or marked tested here.

## Layout and port contract

`common/device_port.h` defines a monotonic clock, cache allocation/release, and
JPEG capture into owned storage. The camera adapter must shut down its hardware
on success and failure, leave the prior cache unchanged on failure, and report
a negative errno for unsupported operations. Override `EDGEZ_CAMERA_CAPACITY`
if a board needs a smaller cache; the STM32 default is 512 KiB. Cache contents
remain valid until the next successful capture or client shutdown.

The platform also supplies `halow_wnm_enter()` and `halow_wnm_exit()`. Entry must
gate IP transmission and negotiate association-preserving WNM through the radio
SDK. Failed entry and every exit must restore transmission. The shared object
handles deferred Execute, retransmission deduplication, transaction draining,
timed wake and result reporting. It does not power off the host MCU.

`halow_camera_free()` must be used by the platform's `lwm2m_free()` hook to
recognize borrowed JPEG/TLV buffers. Other pointers must go to the underlying
heap through `edgez_camera_release()`, never back through `lwm2m_free()`.
Link with `--wrap=lwm2m_data_serialize` for the borrowed Block2/TLV path.
All Wakaama object callbacks and step calls run on one client thread.

## STM32N6 integration

The board project supplies its camera driver/service, PSRAM allocator, CMSIS
RTOS2/ThreadX, lwIP and `mm_halow_wnm_sleep()` boundary. NE302 retains startup,
power rails, reset polarity and SDK fixes because those are board/radio code.
Those files are not portable Wakaama core code and are not duplicated here.

With this repository at NE302's `Custom/Common/Lib/wakaama`:

```make
ifeq ($(EDGEZ_DEVICE_DRIVER),1)
include ../Custom/Common/Lib/wakaama/examples/device/ports/stm32n6/ne302.mk
endif
```

Build NE302 with GNU Make 4 and its normal toolchain:

```sh
gmake app EDGEZ_DEVICE_DRIVER=1 GCC_PATH=/path/to/toolchain/bin OPT=-g0
```

Serial commands: `edgez start <server IPv4> <endpoint>` and `edgez stop`.
The client uses CoAP NoSec/UDP port 5683 and binds to the HaLow interface/IP.
The dedicated NE302 profile leaves AI/streaming/upload and U0 power-off
scheduling stopped. It powers the built-in sensor only for Capture. Radio
standby requires an AP advertising DTIM10; the station advertises listen
interval 10 and uses a 13 ms dynamic PS timeout. WNM additionally requires AP
support (`wnm_sleep_mode=1`). Listen interval alone does not configure AP DTIM.

Camera: Execute `/5001/0/0`, read JPEG `/5001/0/1`, length `/5001/0/2`,
read/write requested resolution `/5001/0/3`, read capacity `/5001/0/5`.
Sizes: 160x120, 320x240, 640x480 (default), 800x600, 1024x720, 1024x768,
1280x720. Physical sensor/ISP scaling validation is pending.

Sleep: write seconds (1–86400) to `/31026/0/1`, Execute `/31026/0/0`,
read state/result/cycles/timings at resources 2–7. Resources 8–11 retain the
reference's disabled IMU/timer compatibility fields; no cold-sleep resource
12 or NE302 IMU wake is implemented. No Wakaama traffic is processed during
sleep. The watchdog validates registration after wake and recovers expired
registration or lost connectivity.

## Validation and provenance

```sh
python3 examples/device/tests/test_port.py
# Or use CTest:
cmake -S examples/device -B build-device-ports
ctest --test-dir build-device-ports --output-on-failure
```

Tests execute the actual common sources and STM32 camera adapter. They cover
JPEG cache ownership, borrowed opaque/TLV responses, failed captures, WNM
exclusion, duration validation, deferred entry, transaction timeout, AP
rejection, timer retention, exit failure, retransmission deduplication,
cancellation and staged connection recovery. These tests require no vendor SDK.
Full STM32 firmware builds require the NE302 board project.

Source is adapted from device-driver revision
`23d1b80d53338197035bc5d19ee4912d23e3f865` and the NE302 port. The branch retains
Wakaama revision `04e18bbcc561d820bd4000014fb60cd4ed9acbed`, already pinned by
device-driver, including its client teardown fixes. Core changes here only fix
Arm printf type portability and a collision with STM32's DEBUG definition.

Host tests and firmware compilation do not establish physical capture,
association retention or current consumption. Measure DTIM and WNM power on
the target hardware with the debugger disconnected before claiming a floor.
