/*
 *  Copyright (C) 2018-2024 Texas Instruments Incorporated
 *
 *  Redistribution and use in source and binary forms, with or without
 *  modification, are permitted provided that the following conditions
 *  are met:
 *
 *    Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 *
 *    Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the
 *    distribution.
 *
 *    Neither the name of Texas Instruments Incorporated nor the names of
 *    its contributors may be used to endorse or promote products derived
 *    from this software without specific prior written permission.
 *
 *  THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
 *  "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 *  LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
 *  A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
 *  OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
 *  SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
 *  LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 *  DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 *  THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 *  (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 *  OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */


#include <stdlib.h>
#include <string.h>
#include "ti_drivers_config.h"
#include "ti_drivers_open_close.h"
#include "ti_board_open_close.h"
#include "ti_clocktree_pll_config.h"
#include <drivers/bootloader.h>
#include <security/security_common/drivers/hsmclient/hsmclient.h>
#include <drivers/bootloader/bootloader_xmodem.h>
/*
 * SBL for the TF-M HSM image (AM263Px TF-M port).
 *
 * Differences from sbl_uart_multicore_elf:
 *  - built with BOOTLOADER_SKIP_APP_AUTH=1: the app image is NOT streamed to
 *    the HSM for authentication, so TF-M does not have to implement the
 *    0xC12A/0xC12B/0xC12C boot authentication service. The app image sent by
 *    uart_bootloader.py must be a plain, unsigned .mcelf (NOT .mcelf.hs).
 *  - the HSM firmware is the TF-M image, taken from TFM_HSM_IMG_HEADER
 *    (a bin2c style header with HSMRT_IMG and HSMRT_IMG_SIZE_IN_BYTES), not
 *    the SDK hsmRtImg.h.
 *  - progress prints around the (blocking, no timeout) HSM load and the wait
 *    for the HSM boot-notify, plus a 1 s heartbeat while it blocks.
 */
#ifndef TFM_HSM_IMG_HEADER
#error "TFM_HSM_IMG_HEADER is not defined; build with TFM_HSM_IMG=<path> (see makefile)"
#endif
#include TFM_HSM_IMG_HEADER /* TF-M HSM image: HSMRT_IMG, HSMRT_IMG_SIZE_IN_BYTES */

#if BOOTLOADER_SKIP_APP_AUTH
#include <kernel/dpl/ClockP.h>
#include <drivers/hw_include/hw_types.h>
#endif

#define BOOTLOADER_UART_STATUS_LOAD_SUCCESS           (0x53554343) /* SUCC */
#define BOOTLOADER_UART_STATUS_LOAD_CPU_FAIL          (0x4641494C) /* FAIL */
#define BOOTLOADER_UART_STATUS_APPIMAGE_SIZE_EXCEEDED (0x45584344) /* EXCD */

#define BOOTLOADER_UART_CPU_RUN_WAIT_SECONDS (2)

#define BOOTLOADER_APPIMAGE_MAX_FILE_SIZE (0x80000) /* Size of section MSRAM_2 specified in linker.cmd */
uint8_t gAppImageBuf[BOOTLOADER_APPIMAGE_MAX_FILE_SIZE] __attribute__((aligned(128), section(".bss.filebuf")));

const uint8_t gHsmRtFw[HSMRT_IMG_SIZE_IN_BYTES]__attribute__((section(".rodata.hsmrt")))
    = HSMRT_IMG;

extern HsmClient_t gHSMClient ;

#if BOOTLOADER_SKIP_APP_AUTH
/* Load state of the HSM runtime, see HSMRT_LOAD_* in hsmclient.h:
 * 1 REQUESTED: ROM has not replied yet (image rejected or ROM busy)
 * 3 SUCCEEDED: ROM accepted the image, SBL waits for the HSM boot-notify
 * 2 FAILED:    ROM replied with an error */
extern volatile uint32_t gHsmrtLoadStatus;

#define SBL_HEARTBEAT_PERIOD_USEC (8000000U)

/*
 * The SBL has no UART log (the UART is the xmodem channel), so DebugP_log
 * prints nothing. These helpers poll UART0 directly. They are only used
 * before the xmodem transfer starts, so they cannot corrupt it. The host
 * script must not be sending yet. Keep the text short and free of capital 'C'
 * (the xmodem sender treats 'C' as the receiver's start request, and counts
 * any other byte as an error against its retry=100 budget). The heartbeat only
 * fires after 8 s, i.e. in the hang case; if heartbeat lines show up, the app
 * transfer started afterwards will not work anyway (no HSM boot-notify).
 */
static void sblPuts(const char *str)
{
    while(*str != '\0')
    {
        while((HW_RD_REG32(CSL_UART0_U_BASE + 0x14U) & 0x20U) == 0U) { }
        HW_WR_REG32(CSL_UART0_U_BASE + 0x00U, (uint32_t)(uint8_t)*str);
        str++;
    }
}

static void sblPutU32(uint32_t val)
{
    char buf[11];
    uint32_t i = sizeof(buf) - 1U;

    buf[i] = '\0';
    do
    {
        buf[--i] = (char)('0' + (val % 10U));
        val /= 10U;
    } while((val != 0U) && (i > 0U));
    sblPuts(&buf[i]);
}

static ClockP_Object gHeartbeatClock;
static volatile uint32_t gHeartbeatCount;

static void sblHeartbeat(ClockP_Object *obj, void *args)
{
    gHeartbeatCount++;
    sblPuts("SBL: HSM wait, load status=");
    sblPutU32(gHsmrtLoadStatus);
    sblPuts(" t=");
    sblPutU32(gHeartbeatCount * (SBL_HEARTBEAT_PERIOD_USEC / 1000000U));
    sblPuts("s\r\n");
}

static void sblHeartbeatStart(void)
{
    ClockP_Params clkParams;

    ClockP_Params_init(&clkParams);
    clkParams.timeout   = ClockP_usecToTicks(SBL_HEARTBEAT_PERIOD_USEC);
    clkParams.period    = ClockP_usecToTicks(SBL_HEARTBEAT_PERIOD_USEC);
    clkParams.callback  = sblHeartbeat;
    clkParams.args      = NULL;
    clkParams.start     = 1;
    (void)ClockP_construct(&gHeartbeatClock, &clkParams);
}

static void sblHeartbeatStop(void)
{
    ClockP_stop(&gHeartbeatClock);
    ClockP_destruct(&gHeartbeatClock);
}
#endif /* BOOTLOADER_SKIP_APP_AUTH */

/* call this API to stop the booting process and spin, do that you can connect
 * debugger, load symbols and then make the 'loop' variable as 0 to continue execution
 * with debugger connected.
 */
void loop_forever(void)
{
    volatile uint32_t loop = 1;
    while(loop)
        ;
}

/*  this API is a weak function definition for keyring_init function
    which is defined in generated files if keyring module is enabled
    in syscfg
*/
__attribute__((weak)) int32_t Keyring_init(HsmClient_t *gHSMClient)
{
    return SystemP_SUCCESS;
}

int main(void)
{
    int32_t status;

    Bootloader_socConfigurePll();
    Bootloader_socSetAutoClock();

    System_init();
    Drivers_open();
#if BOOTLOADER_SKIP_APP_AUTH
    sblPuts("SBL: waiting for HSM boot-notify\r\n");
    sblHeartbeatStart();
#endif
    Bootloader_socLoadHsmRtFw(&gHSMClient, gHsmRtFw, HSMRT_IMG_SIZE_IN_BYTES);
#if BOOTLOADER_SKIP_APP_AUTH
    sblHeartbeatStop();
    sblPuts("SBL: HSM boot-notify OK\r\n");
#endif
    Bootloader_socInitL2MailBoxMemory();

    status = Keyring_init(&gHSMClient);
    DebugP_assert(status == SystemP_SUCCESS);

    status = Board_driversOpen();
    DebugP_assert(status == SystemP_SUCCESS);

    if(SystemP_SUCCESS == status)
    {
        Bootloader_BootImageInfo bootImageInfo;
        Bootloader_Params bootParams;
        Bootloader_Handle bootHandle;

        Bootloader_Params_init(&bootParams);
        Bootloader_BootImageInfo_init(&bootImageInfo);

        bootParams.bufIoTempBuf     = gAppImageBuf;
        bootParams.bufIoTempBufSize = BOOTLOADER_APPIMAGE_MAX_FILE_SIZE;
        bootParams.bufIoDeviceIndex = CONFIG_UART0;
        bootParams.memArgsAppImageBaseAddr = (uintptr_t)gAppImageBuf;

        bootHandle = Bootloader_open(CONFIG_BOOTLOADER_0, &bootParams);

        if(BOOTLOADER_MEDIA_MEM == Bootloader_getBootMedia(bootHandle))
        {
            uint32_t fileSize = 0;
            /* Xmodem Receive */
            status = Bootloader_xmodemReceive(CONFIG_UART0, gAppImageBuf, BOOTLOADER_APPIMAGE_MAX_FILE_SIZE, &fileSize);

            if(SystemP_SUCCESS == status && fileSize >= BOOTLOADER_APPIMAGE_MAX_FILE_SIZE)
            {
                /* A file larger than 384 KB was sent, and xmodem probably dropped bytes */
                status = SystemP_FAILURE;

                /* Send response to the script that file size exceeded */
                uint32_t response;
                response = BOOTLOADER_UART_STATUS_APPIMAGE_SIZE_EXCEEDED;

                Bootloader_xmodemTransmit(CONFIG_UART0, (uint8_t *)&response, 4);
            }
        }

        if((bootHandle != NULL) && (SystemP_SUCCESS == status))
        {
            status = Bootloader_parseAndLoadMultiCoreELF(bootHandle, &bootImageInfo);

            if(BOOTLOADER_MEDIA_BUFIO == Bootloader_getBootMedia(bootHandle))
            {
                BufIo_sendTransferComplete(CONFIG_UART0);
            }
            else if(BOOTLOADER_MEDIA_MEM == Bootloader_getBootMedia(bootHandle))
            {
                uint32_t response = BOOTLOADER_UART_STATUS_LOAD_SUCCESS;

                if(status != SystemP_SUCCESS)
                {
                    response = BOOTLOADER_UART_STATUS_LOAD_CPU_FAIL;
                }

                Bootloader_xmodemTransmit(CONFIG_UART0, (uint8_t *)&response, 4);
            }
            else
            {
                /* do nothing */
            }

            /* Delay 2 seconds for the user to connect to UART before the CPUs start running*/
            ClockP_sleep(BOOTLOADER_UART_CPU_RUN_WAIT_SECONDS);

            /* Run CPUs */
            if(status == SystemP_SUCCESS && (TRUE == Bootloader_isCorePresent(bootHandle, CSL_CORE_ID_R5FSS1_1)))
            {
                status = Bootloader_runCpu(bootHandle, &bootImageInfo.cpuInfo[CSL_CORE_ID_R5FSS1_1]);
            }
            if(status == SystemP_SUCCESS && (TRUE == Bootloader_isCorePresent(bootHandle, CSL_CORE_ID_R5FSS1_0)))
            {
                status = Bootloader_runCpu(bootHandle, &bootImageInfo.cpuInfo[CSL_CORE_ID_R5FSS1_0]);
            }
            if(status == SystemP_SUCCESS && (TRUE == Bootloader_isCorePresent(bootHandle, CSL_CORE_ID_R5FSS0_1)))
            {
                status = Bootloader_runCpu(bootHandle, &bootImageInfo.cpuInfo[CSL_CORE_ID_R5FSS0_1]);
            }
            if(status == SystemP_SUCCESS)
            {
                /* Reset self cluster, both Core0 and Core 1. Init RAMs and run the app  */
                status = Bootloader_runSelfCpu(bootHandle, &bootImageInfo);
            }

            /* it should not return here, if it does, then there was some error */
            Bootloader_close(bootHandle);
        }
    }
    if(status != SystemP_SUCCESS)
    {
        DebugP_log("Some tests have failed!!\r\n");
    }
    Drivers_close();
    System_deinit();

    return 0;
}


