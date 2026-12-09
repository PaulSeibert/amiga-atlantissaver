/* Test helper (never shipped): feed mouse input to Workbench from inside the emulated machine, so a real
 * Workbench double-click on an icon can be tested without touching the host's mouse or keyboard.
 *
 *   wbclick MOVE x y         put the pointer at screen position x,y
 *   wbclick CLICK x y        move there, press and release the left button once
 *   wbclick DOUBLE x y       move there, then two quick clicks (Workbench opens or starts the icon)
 *
 * The events go through input.device (IND_WRITEEVENT) as if the mouse had produced them: Intuition and
 * Workbench cannot tell the difference. Kickstart 1.3 (V33) calls only: amiga.lib CreatePort/CreateStdIO. */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/io.h>
#include <devices/input.h>
#include <devices/inputevent.h>
#include <dos/dos.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <clib/alib_protos.h>

static struct IOStdReq *req;

static void send(UBYTE cls, UWORD code, WORD x, WORD y)
{
    static struct InputEvent ev;
    ev.ie_NextEvent = 0;
    ev.ie_Class = cls;
    ev.ie_SubClass = 0;
    ev.ie_Code = code;
    ev.ie_Qualifier = 0;
    ev.ie_X = x;
    ev.ie_Y = y;
    ev.ie_TimeStamp.tv_secs = 0;
    ev.ie_TimeStamp.tv_micro = 0;
    req->io_Command = IND_WRITEEVENT;
    req->io_Flags = 0;
    req->io_Length = sizeof(ev);
    req->io_Data = &ev;
    DoIO((struct IORequest *)req);
}

static LONG num(const char *s)
{
    LONG n = 0;
    for (; *s >= '0' && *s <= '9'; s++)
        n = n * 10 + (*s - '0');
    return n;
}

static void click(WORD x, WORD y)
{
    send(IECLASS_RAWMOUSE, IECODE_LBUTTON, 0, 0);
    Delay(5);
    send(IECLASS_RAWMOUSE, IECODE_LBUTTON | IECODE_UP_PREFIX, 0, 0);
    Delay(5);
}

int main(int argc, char **argv)
{
    struct MsgPort *port;
    WORD x, y;
    int dbl;

    if (argc < 4) {
        Write(Output(), (APTR) "usage: wbclick MOVE|CLICK|DOUBLE x y\n", 36);
        return 20;
    }
    x = (WORD)num(argv[2]);
    y = (WORD)num(argv[3]);
    port = CreatePort(0, 0);
    req = port ? (struct IOStdReq *)CreateStdIO(port) : 0;
    if (!req || OpenDevice((STRPTR) "input.device", 0, (struct IORequest *)req, 0))
        return 20;
    send(IECLASS_POINTERPOS, 0, x, y);
    Delay(10);
    dbl = argv[1][0] == 'D' || argv[1][0] == 'd';
    if (argv[1][0] == 'C' || argv[1][0] == 'c' || dbl) {
        click(x, y);
        if (dbl)
            click(x, y);
    }
    CloseDevice((struct IORequest *)req);
    DeleteStdIO(req);
    DeletePort(port);
    return 0;
}
