#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "NUC1xx.h"
#include "GPIO.h"
#include "SYS.h"
#include "UART.h"
#include "LCD.h"
#include "Scankey.h"
#include "Seven_Segment.h"

#define SEG_DIGIT      0        /* far right digit */
#define PIN_LEN        4
#define MODE_KEY       9        /* key 9 switches ENTRY / EXIT and clears the PIN */
#define BAUD_RATE      9600
#define LINE_MAX       40
#define QUEUE_SIZE     4
#define TIMEOUT_TICKS  500      /* 500 x 20 ms = 10 s: PIN entry idle  */
#define REPLY_TICKS    150      /* 150 x 20 ms = 3 s: wait for a reply */
#define SHOW_TICKS     100      /* 100 x 20 ms = 2 s: show the result  */
#define ALARM_TICKS    150      /* 150 x 20 ms = 3 s: alarm effect     */

static uint8_t mode = 0;        /* 0 = ENTRY, 1 = EXIT */

/* ---------- UART receive: lines ended by '\n', kept in a small queue ---------- */
static volatile char    rxLine[LINE_MAX + 1];
static volatile uint8_t rxPos = 0;
static volatile char    rxQueue[QUEUE_SIZE][LINE_MAX + 1];
static volatile uint8_t qHead = 0;
static volatile uint8_t qTail = 0;

void UART_INT_HANDLE(void)
{
    uint8_t ch, next;

    while (UART0->ISR.RDA_IF == 1) {
        DrvUART_Read(UART_PORT0, &ch, 1);

        if (ch == '\r') continue;

        if (ch == '\n') {
            if (rxPos > 0) {
                rxLine[rxPos] = '\0';
                next = (qHead + 1) % QUEUE_SIZE;
                if (next != qTail) {
                    strcpy((char *)rxQueue[qHead], (const char *)rxLine);
                    qHead = next;
                }
            }
            rxPos = 0;
        } else if (rxPos < LINE_MAX) {
            rxLine[rxPos++] = ch;
        }
    }
}

/* ---------- helpers ---------- */
static void uart_send(const char *s)
{
    DrvUART_Write(UART_PORT0, (uint8_t *)s, strlen(s));
}

static void show_free(uint8_t n)
{
    close_seven_segment();
    show_seven_segment(SEG_DIGIT, n);
}

static void show_prompt(void)
{
    if (mode) print_Line(0, "MODE: EXIT      ");
    else      print_Line(0, "MODE: ENTRY     ");
    print_Line(1, "9 = switch mode ");
    print_Line(2, "PIN:            ");
    print_Line(3, "                ");
}

static void show_stars(uint8_t n)
{
    char text[17] = "PIN:            ";
    uint8_t i;
    for (i = 0; i < n; i++) text[5 + i] = '*';
    print_Line(2, text);
}

static void show_msg(const char *s)
{
    char text[17];
    sprintf(text, "%-16.16s", s);
    print_Line(3, text);
}

/* ---------- alarm effect: LED chase + beeping buzzer ---------- */
static void buzzer(uint8_t on)
{
    if (on) DrvGPIO_ClrBit(E_GPB, 11);     /* active low */
    else    DrvGPIO_SetBit(E_GPB, 11);
}

static void alarm_effect(uint16_t step)
{
    uint8_t i;
    uint8_t lit = (step / 5) % 4;          /* next LED every 100 ms */

    for (i = 0; i < 4; i++) {
        if (i == lit) DrvGPIO_ClrBit(E_GPC, 12 + i);
        else          DrvGPIO_SetBit(E_GPC, 12 + i);
    }
    buzzer(((step / 10) % 2) == 0);        /* 200 ms beep, 200 ms quiet */
}

static void alarm_stop(void)
{
    uint8_t i;
    for (i = 0; i < 4; i++) DrvGPIO_SetBit(E_GPC, 12 + i);
    buzzer(0);
}

int32_t main(void)
{
    uint8_t    key, last = 0, i;
    char       pin[PIN_LEN + 1];
    char       msg[LINE_MAX + 1];
    char       line[LINE_MAX + 1];
    uint8_t    n = 0;
    uint16_t   idle = 0;
    uint16_t   waitTicks = 0;
    uint16_t   hold = 0;
    uint8_t    waiting = 0;
    uint8_t    wrong = 0;
    uint8_t    alarming = 0;
    uint16_t   alarmStep = 0;
    STR_UART_T uart;

    /* System clock */
    UNLOCKREG();
    DrvSYS_Open(48000000);
    LOCKREG();

    init_LCD();
    clear_LCD();
    OpenKeyPad();

    /* 7-segment pins: segments GPE0-7, digit selects GPC4-7 */
    for (i = 0; i < 8; i++) DrvGPIO_Open(E_GPE, i, E_IO_OUTPUT);
    for (i = 4; i < 8; i++) DrvGPIO_Open(E_GPC, i, E_IO_OUTPUT);
    show_free(0);

    /* Alarm LEDs (GPC12-15) and buzzer (GPB11) */
    for (i = 12; i < 16; i++) DrvGPIO_Open(E_GPC, i, E_IO_OUTPUT);
    DrvGPIO_Open(E_GPB, 11, E_IO_OUTPUT);
    alarm_stop();

    /* UART0 on GPB0 (RX) and GPB1 (TX) */
    DrvGPIO_InitFunction(E_FUNC_UART0);
    uart.u32BaudRate       = BAUD_RATE;
    uart.u8cDataBits       = DRVUART_DATABITS_8;
    uart.u8cStopBits       = DRVUART_STOPBITS_1;
    uart.u8cParity         = DRVUART_PARITY_NONE;
    uart.u8cRxTriggerLevel = DRVUART_FIFO_1BYTES;

    if (DrvUART_Open(UART_PORT0, &uart) != E_SUCCESS) {
        print_Line(1, "UART open failed");
        while (1);
    }
    DrvUART_EnableInt(UART_PORT0, DRVUART_RDAINT, UART_INT_HANDLE);

    show_prompt();

    while (1) {
        key = ScanKey();

        /* 1. Handle every received line waiting in the queue */
        while (qTail != qHead) {
            strcpy(line, (const char *)rxQueue[qTail]);
            qTail = (qTail + 1) % QUEUE_SIZE;

            if (strncmp(line, "FREE,", 5) == 0) {
                show_free((uint8_t)atoi(line + 5));
            } else if (waiting) {
                waiting = 0;
                hold = SHOW_TICKS;
                if (strncmp(line, "OK,", 3) == 0) {
                    wrong = 0;
                    sprintf(msg, "Welcome slot %s", line + 3);
                    show_msg(msg);
                } else if (strcmp(line, "USED") == 0) {
                    show_msg("PIN already used");
                } else if (strcmp(line, "DENIED") == 0) {
                    wrong++;
                    if (wrong >= 3) {
                        uart_send("ALARM\n");
                        show_msg("ALARM!");
                        wrong = 0;
                        mode = 0;
                        alarming = 1;          /* start the LED chase and buzzer */
                        alarmStep = 0;
                        hold = ALARM_TICKS;
                    } else {
                        sprintf(msg, "Wrong PIN %d/3", wrong);
                        show_msg(msg);
                    }
                } else if (strcmp(line, "FULL") == 0) {
                    show_msg("Car park full");
                } else if (strncmp(line, "FEE,", 4) == 0) {
                    wrong = 0;
                    mode = 0;                  /* back to ENTRY for the next driver */
                    sprintf(msg, "Fee: RM %s", line + 4);
                    show_msg(msg);
                } else {
                    sprintf(msg, "RX:%s", line);
                    show_msg(msg);
                }
            }
        }

        /* 2. Showing a result: ignore the keypad for a moment */
        if (hold > 0) {
            if (alarming) alarm_effect(alarmStep++);
            hold--;
            if (hold == 0) {
                if (alarming) {
                    alarm_stop();
                    alarming = 0;
                }
                show_prompt();
            }
            last = key;
            DrvSYS_Delay(20000);
            continue;
        }

        /* 3. Waiting for the mbed to reply */
        if (waiting) {
            if (++waitTicks >= REPLY_TICKS) {
                waiting = 0;
                hold = SHOW_TICKS;
                show_msg("No reply");
            }
            last = key;
            DrvSYS_Delay(20000);
            continue;
        }

        /* 4. Keypad / PIN entry */
        if (key != 0 && last == 0) {
            idle = 0;

            if (key == MODE_KEY) {             /* switch ENTRY / EXIT, clear the PIN */
                mode ^= 1;
                n = 0;
                show_prompt();
            } else if (n < PIN_LEN) {
                pin[n++] = '0' + key;
                pin[n] = '\0';
                show_stars(n);
            }

            if (n == PIN_LEN) {
                if (mode) sprintf(msg, "EXIT,%s\n", pin);
                else      sprintf(msg, "PIN,%s\n", pin);
                uart_send(msg);
                show_msg("Checking...");
                waiting = 1;
                waitTicks = 0;
                n = 0;
            }
        } else if (n > 0) {
            if (++idle >= TIMEOUT_TICKS) {
                n = 0;
                idle = 0;
                show_prompt();
            }
        }

        last = key;
        DrvSYS_Delay(20000);
    }
}