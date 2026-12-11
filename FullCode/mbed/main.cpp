#include "mbed.h"
#include "EthernetInterface.h"
#include "C12832A1Z.h"
#include <string>
#include <stdlib.h>

// ================= NETWORK SETTINGS =================
#define PC_IP        "192.168.50.1"
#define PC_PORT      8000
#define USE_STATIC   1
#define MBED_IP      "192.168.50.2"
#define NETMASK      "255.255.255.0"
#define GATEWAY      "192.168.50.1"
// ====================================================

#define NUM_SLOTS     4
#define FEE_PER_MIN   50      // 50 cents per simulated minute (1 real second)
#define LINE_MAX      40
#define QN            12      // messages waiting for the network thread
#define QLEN          48

RawSerial nuc(p9, p10, 9600);          // link to NUC140

C12832A1Z lcd(p5, p7, p6, p8, p11);    // Application Board LCD: mosi, sck, reset, a0, cs

DigitalOut led1(LED1);                 // on = Ethernet connected
DigitalOut led2(LED2);                 // toggles on each message from NUC140
DigitalOut led3(LED3);                 // toggles on each message sent to NUC140
DigitalOut led4(LED4);                 // on = last message to the PC was accepted

Timer clockTimer;
EthernetInterface net;
Thread net_thread(osPriorityNormal, 6 * 1024);

volatile bool netUp = false;           // set by the network thread
char lastMsg[24] = "READY";            // last event, shown on the LCD

struct Slot {
    bool occupied;
    std::string pin;
    int entrySec;
};
Slot slots[NUM_SLOTS];

// ---------- queue of lines for the PC (filled by main, emptied by net thread) ----------
char  q[QN][QLEN];
int   qHead = 0, qTail = 0;
Mutex qMutex;

void sendPc(const char *text)             // queues the line for the network thread
{
    qMutex.lock();
    int next = (qHead + 1) % QN;
    if (next != qTail) {                  // if the queue is full, the line is dropped
        strncpy(q[qHead], text, QLEN - 1);
        q[qHead][QLEN - 1] = '\0';
        qHead = next;
    }
    qMutex.unlock();
}

bool popLine(char *out)
{
    bool ok = false;
    qMutex.lock();
    if (qTail != qHead) {
        strcpy(out, q[qTail]);
        qTail = (qTail + 1) % QN;
        ok = true;
    }
    qMutex.unlock();
    return ok;
}

// Tell the dashboard the state of one slot (with the PIN when occupied)
void sendSlot(int index)
{
    char buf[40];
    if (slots[index].occupied) {
        snprintf(buf, sizeof(buf), "SLOT,%d,OCC,%s", index + 1, slots[index].pin.c_str());
    } else {
        snprintf(buf, sizeof(buf), "SLOT,%d,FREE", index + 1);
    }
    sendPc(buf);
}

// ---------- protocol line -> HTTP path + JSON body ----------
bool lineToRequest(const char *line, const char **path, char *json, size_t n)
{
    char tmp[QLEN];
    strncpy(tmp, line, QLEN - 1);
    tmp[QLEN - 1] = '\0';

    char *f[4] = {0, 0, 0, 0};
    int cnt = 0;
    for (char *p = strtok(tmp, ","); p && cnt < 4; p = strtok(NULL, ",")) f[cnt++] = p;

    if ((cnt == 3 || cnt == 4) && strcmp(f[0], "SLOT") == 0) {
        *path = "/slot";
        if (cnt == 4) {
            snprintf(json, n, "{\"slot\":%s,\"state\":\"%s\",\"pin\":\"%s\"}", f[1], f[2], f[3]);
        } else {
            snprintf(json, n, "{\"slot\":%s,\"state\":\"%s\"}", f[1], f[2]);
        }
        return true;
    }
    if (cnt >= 2 && strcmp(f[0], "EVT") == 0) {
        *path = "/event";
        if (cnt == 4 && strcmp(f[1], "ENTRY") == 0) {
            snprintf(json, n, "{\"type\":\"ENTRY\",\"pin\":\"%s\",\"slot\":%s}", f[2], f[3]);
            return true;
        }
        if (cnt == 4 && strcmp(f[1], "EXIT") == 0) {
            snprintf(json, n, "{\"type\":\"EXIT\",\"pin\":\"%s\",\"fee\":%s}", f[2], f[3]);
            return true;
        }
        if (strcmp(f[1], "ALARM") == 0) {
            snprintf(json, n, "{\"type\":\"ALARM\"}");
            return true;
        }
    }
    return false;
}

// ---------- one HTTP POST to the Docker API ----------
bool postJson(const char *path, const char *json)
{
    TCPSocket socket;
    SocketAddress addr;
    addr.set_ip_address(PC_IP);
    addr.set_port(PC_PORT);

    if (socket.open(&net) != 0) return false;
    socket.set_timeout(3000);
    if (socket.connect(addr) != 0) {
        socket.close();
        return false;
    }

    char req[300];
    int len = snprintf(req, sizeof(req),
        "POST %s HTTP/1.1\r\nHost: %s:%d\r\nContent-Type: application/json\r\n"
        "Content-Length: %d\r\nConnection: close\r\n\r\n%s",
        path, PC_IP, PC_PORT, (int)strlen(json), json);

    bool ok = false;
    if (socket.send(req, len) == len) {
        char resp[40];
        int r = socket.recv(resp, sizeof(resp) - 1);
        if (r > 0) {
            resp[r] = '\0';
            ok = (strstr(resp, " 200 ") != NULL);
        }
    }
    socket.close();
    return ok;
}

// ---------- network thread ----------
void net_task()
{
#if USE_STATIC
    net.set_network(MBED_IP, NETMASK, GATEWAY);
#endif
    while (net.connect() != 0) {           // keep trying until the cable and network are ready
        ThisThread::sleep_for(2000);
    }
    led1 = 1;                              // Ethernet connected
    netUp = true;

    // Tell the dashboard the real starting state of every slot
    for (int i = 0; i < NUM_SLOTS; i++) sendSlot(i);

    while (true) {
        char line[QLEN];
        const char *path;
        char json[96];

        if (popLine(line)) {
            if (lineToRequest(line, &path, json, sizeof(json))) {
                led4 = postJson(path, json);
            }
        } else {
            ThisThread::sleep_for(50);
        }
    }
}

// ---------- receive from NUC140 (interrupt, collects one line) ----------
volatile char rxBuf[LINE_MAX + 1];
volatile int  rxPos = 0;
volatile bool lineReady = false;

void onNucRx()
{
    while (nuc.readable()) {
        char c = nuc.getc();
        if (lineReady) continue;
        if (c == '\r') continue;
        if (c == '\n') {
            if (rxPos > 0) {
                rxBuf[rxPos] = '\0';
                lineReady = true;
            }
            rxPos = 0;
        } else if (rxPos < LINE_MAX) {
            rxBuf[rxPos++] = c;
        }
    }
}

void sendNuc(const char *text)
{
    nuc.puts(text);
    nuc.putc('\n');
    led3 = !led3;
}

// ---------- helpers ----------
int nowSec() { return (int)clockTimer.read(); }

int findParked(const std::string &pin)
{
    for (int i = 0; i < NUM_SLOTS; i++) {
        if (slots[i].occupied && slots[i].pin == pin) return i;
    }
    return -1;
}

// Pick a random free slot, or -1 if the car park is full
int pickRandomFree()
{
    static bool seeded = false;
    if (!seeded) {
        srand((unsigned int)clockTimer.read_us());   // seed from the time of the first car
        seeded = true;
    }

    int freeList[NUM_SLOTS];
    int n = 0;
    for (int i = 0; i < NUM_SLOTS; i++) {
        if (!slots[i].occupied) freeList[n++] = i;
    }
    if (n == 0) return -1;
    return freeList[rand() % n];
}

int countFree()
{
    int n = 0;
    for (int i = 0; i < NUM_SLOTS; i++) {
        if (!slots[i].occupied) n++;
    }
    return n;
}

void sendFree()
{
    char buf[24];
    snprintf(buf, sizeof(buf), "FREE,%d", countFree());
    sendNuc(buf);
}

// ---------- LCD status screen (128 x 32) ----------
void drawLcd()
{
    lcd.cls();

    lcd.locate(0, 0);
    lcd.printf("FREE %d/%d   NET %s", countFree(), NUM_SLOTS, netUp ? "OK" : "--");

    for (int i = 0; i < NUM_SLOTS; i++) {
        int x0 = i * 32 + 3;
        int x1 = x0 + 25;
        lcd.fillrect(x0, 9, x1, 16, BLACK);
        if (!slots[i].occupied) {
            lcd.fillrect(x0 + 1, 10, x1 - 1, 15, WHITE);     // empty box = free
        }
        lcd.locate(x0 + 11, 17);
        lcd.printf("%d", i + 1);
    }

    lcd.locate(0, 25);
    lcd.printf("%s", lastMsg);

    lcd.update();
}

// ---------- ENTRY: any PIN, random free slot ----------
void handleEntry(const std::string &pin)
{
    char buf[48];

    if (findParked(pin) >= 0) {            // this PIN is already parked
        sendNuc("USED");
        snprintf(lastMsg, sizeof(lastMsg), "PIN IN USE");
        return;
    }

    int slot = pickRandomFree();
    if (slot < 0) {
        sendNuc("FULL");
        snprintf(lastMsg, sizeof(lastMsg), "CAR PARK FULL");
        return;
    }

    slots[slot].occupied = true;
    slots[slot].pin = pin;
    slots[slot].entrySec = nowSec();

    snprintf(buf, sizeof(buf), "OK,%d", slot + 1);
    sendNuc(buf);
    sendFree();

    snprintf(lastMsg, sizeof(lastMsg), "IN %s SLOT %d", pin.c_str(), slot + 1);

    snprintf(buf, sizeof(buf), "EVT,ENTRY,%s,%d", pin.c_str(), slot + 1);
    sendPc(buf);
    sendSlot(slot);
}

// ---------- EXIT: the PIN must belong to a parked car ----------
void handleExit(const std::string &pin)
{
    char buf[48];

    int slot = findParked(pin);
    if (slot < 0) {
        sendNuc("DENIED");                 // the kiosk counts these and raises the alarm
        snprintf(lastMsg, sizeof(lastMsg), "WRONG PIN");
        return;
    }

    int sec = nowSec() - slots[slot].entrySec;
    int minutes = sec < 1 ? 1 : sec;
    int cents = minutes * FEE_PER_MIN;

    slots[slot].occupied = false;
    slots[slot].pin = "";

    snprintf(buf, sizeof(buf), "FEE,%d.%02d", cents / 100, cents % 100);
    sendNuc(buf);
    sendFree();

    snprintf(lastMsg, sizeof(lastMsg), "OUT SLOT %d RM%d.%02d",
             slot + 1, cents / 100, cents % 100);

    snprintf(buf, sizeof(buf), "EVT,EXIT,%s,%d.%02d",
             pin.c_str(), cents / 100, cents % 100);
    sendPc(buf);
    sendSlot(slot);
}

int main()
{
    int tick = 0;
    int lcdTick = 0;

    clockTimer.start();
    nuc.attach(&onNucRx);

    lcd.update(MANUAL);                    // we draw, then call update() once
    drawLcd();

    for (int i = 0; i < NUM_SLOTS; i++) {
        slots[i].occupied = false;
        slots[i].entrySec = 0;
    }

    net_thread.start(callback(net_task));

    while (true) {
        if (lineReady) {
            std::string line((const char *)rxBuf);
            lineReady = false;
            led2 = !led2;

            if (line.compare(0, 4, "PIN,") == 0) {
                handleEntry(line.substr(4));
            } else if (line.compare(0, 5, "EXIT,") == 0) {
                handleExit(line.substr(5));
            } else if (line == "ALARM") {
                snprintf(lastMsg, sizeof(lastMsg), "ALARM!");
                sendPc("EVT,ALARM");
            }
        }

        // Re-send the free count every 2 seconds so the NUC140 stays in sync
        if (++tick >= 40) {
            tick = 0;
            sendFree();
        }

        // Redraw the LCD twice a second
        if (++lcdTick >= 10) {
            lcdTick = 0;
            drawLcd();
        }

        ThisThread::sleep_for(50);
    }
}