# UART Protocol

## Rules
- One message per line, ending with \n
- Fields separated by commas
- First field is the message type, in CAPITALS
- Max line length: 40 characters
- Baud rate: 9600, 8N1 (8 data bits, no parity, 1 stop bit)

## NUC140 -> LPC1768

| Message | Meaning | Example |
|---|---|---|
| PIN,<pin> | Driver entered a PIN (LPC1768 decides entry or exit) | PIN,4821 |
| ALARM | 3 wrong PINs in a row | ALARM |

## LPC1768 -> NUC140

| Message | Meaning | Example |
|---|---|---|
| OK,<slot> | PIN valid, gate opens, slot assigned | OK,3 |
| DENIED | PIN not valid | DENIED |
| FULL | No free slot | FULL |
| FEE,<amount> | Exit accepted, show the fee | FEE,2.00 |
| FREE,<count> | Number of free slots (for the 7-seg) | FREE,2 |

## LPC1768 -> PC (USB serial)

| Message | Meaning | Example |
|---|---|---|
| SLOT,<n>,<state> | Slot state changed (OCC or FREE) | SLOT,2,OCC |
| EVT,ENTRY,<pin>,<slot> | A car entered | EVT,ENTRY,4821,3 |
| EVT,EXIT,<pin>,<fee> | A car left | EVT,EXIT,4821,2.00 |
| EVT,ALARM | Alarm triggered | EVT,ALARM |

## Example conversation

Driver types 4821 on the keypad
NUC140  -> LPC1768 :  PIN,4821
LPC1768 -> NUC140  :  OK,3
LPC1768 -> NUC140  :  FREE,2
LPC1768 -> PC      :  EVT,ENTRY,4821,3
(car parks, sensor 3 changes)
LPC1768 -> PC      :  SLOT,3,OCC

The NUC140 sends ALARM after 3 DENIED replies in a row.