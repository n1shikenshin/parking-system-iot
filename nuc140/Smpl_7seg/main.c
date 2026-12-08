#include <stdio.h>
#include "NUC1xx.h"
#include "GPIO.h"
#include "SYS.h"

int32_t main(void)
{
    /* System clock */
    UNLOCKREG();
    DrvSYS_Open(48000000);
    LOCKREG();

    /* LED on the Nu-LB-NUC140: GPC12 (active low) */
    DrvGPIO_Open(E_GPC, 12, E_IO_OUTPUT);

    while (1) {
        DrvGPIO_ClrBit(E_GPC, 12);   /* LED on  */
        DrvSYS_Delay(500000);        /* 0.5 s   */
        DrvGPIO_SetBit(E_GPC, 12);   /* LED off */
        DrvSYS_Delay(500000);
    }
}