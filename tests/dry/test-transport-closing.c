/*
 * Host test for messages to a board that answers late or never. It runs the real
 * functions, extracted from driver/Ioctl.c. A delay advances the board's clock.
 */
#define WIN32_NO_STATUS
#include <windows.h>
#undef WIN32_NO_STATUS
#include <ntstatus.h>
#include <stdio.h>
#include <string.h>

typedef LONG NTSTATUS;
#define NT_SUCCESS(s) ((NTSTATUS)(s) >= 0)
#define LECS65_BAR1_TX_CONTROL 0x400
#define LECS65_BAR1_RX_CONTROL 0x404
#define LECS65_BAR1_TX_COUNT 0x408
#define LECS65_BAR1_TX_DATA 0x420
#define LECS65_BAR1_RX_DATA 0x600
#define LECS65_TRANSFER_TIMEOUT_POLLS 5000UL
#define LECS65_TRANSFER_CLOSING_POLLS 64UL
#define TX (Bar1 + 0x400)
#define RX (Bar1 + 0x404)
typedef struct { UCHAR* Bar[2]; ULONG BarLength[2]; BOOLEAN Started; volatile LONG IoAdmissionOpen; } LECS65_DEVICE_EXTENSION, *PLECS65_DEVICE_EXTENSION;

static UCHAR Bar1[0x1000];
static LECS65_DEVICE_EXTENSION Dev;
static int Checks, Failures, Delays, CloseAt, AnswerAt, Sent;

static ULONG HostRead(volatile ULONG* p) { return *p; }
static void HostWrite(volatile ULONG* p, ULONG v)
{
    *p = v;
    if ((UCHAR*)p == TX) { Sent++; if (AnswerAt == 0) *p = 0; }
}
static void LecDelayOneMillisecond(void)
{
    Delays++;
    if (Delays == CloseAt) Dev.IoAdmissionOpen = 0;
    if (Delays == AnswerAt) { *(ULONG*)TX = 0; *(ULONG*)RX = 0x8001; }
}
#define READ_REGISTER_ULONG(r) HostRead(r)
#define WRITE_REGISTER_ULONG(r, v) HostWrite((r), (v))
#include "extracted.inc"

static void Check(int ok, const char* name)
{
    Checks++; if (!ok) Failures++;
    printf("%s: %s (%d waits)\n", ok ? "PASS" : "FAIL", name, Delays);
}
static void Reset(LONG open, int closeAt, int answerAt)
{
    memset(&Dev, 0, sizeof(Dev)); memset(Bar1, 0, sizeof(Bar1)); Delays = Sent = 0; CloseAt = closeAt; AnswerAt = answerAt;
    Dev.Bar[1] = Bar1; Dev.BarLength[1] = sizeof(Bar1); Dev.Started = TRUE; Dev.IoAdmissionOpen = open;
    *(ULONG*)TX = answerAt ? 0x8001 : 0; *(ULONG*)(Bar1 + 0x600) = 0xBEEF;
}

int main(void)
{
    static UCHAR message[0x1E0]; UCHAR reply[16]; ULONG got; NTSTATUS s;

    Reset(1, 0, -1); s = LecTransportSend(&Dev, message, 6);
    Check(s == STATUS_IO_TIMEOUT && Delays == (int)LECS65_TRANSFER_TIMEOUT_POLLS && !Sent, "an open device waits the full time to send");
    Reset(1, 0, -1); s = LecTransportReceive(&Dev, reply, sizeof(reply), &got);
    Check(s == STATUS_IO_TIMEOUT && Delays == (int)LECS65_TRANSFER_TIMEOUT_POLLS && got == 0, "and to receive");
    Reset(1, 3000, 4000); s = LecTransportSend(&Dev, message, 6);
    Check(s == STATUS_IO_TIMEOUT && Delays == 3000 && !Sent, "closing ends a long wait to send at once");
    Reset(1, 3000, 4000); s = LecTransportReceive(&Dev, reply, sizeof(reply), &got);
    Check(s == STATUS_IO_TIMEOUT && Delays == 3000 && got == 0, "and a long wait to receive");
    Reset(0, 0, -1); s = LecTransportSend(&Dev, message, 6);
    Check(s == STATUS_IO_TIMEOUT && Delays == (int)LECS65_TRANSFER_CLOSING_POLLS, "a wait that starts while closing is short");
    Reset(1, 5, 20); s = LecTransportReceive(&Dev, reply, sizeof(reply), &got);
    Check(s == STATUS_SUCCESS && got == 2 && reply[0] == 0xEF && reply[1] == 0xBE, "a board that answers can still finish the message");
    Reset(0, 0, 0); s = LecTransportSend(&Dev, message, sizeof(message));
    Check(s == STATUS_SUCCESS && Sent == 2 && Delays == 0, "a long message is not cut in the middle");

    printf("%d checks, %d failed\n", Checks, Failures);
    return Failures == 0 ? 0 : 1;
}
