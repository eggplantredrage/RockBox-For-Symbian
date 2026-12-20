/*
 * Rockbox for Symbian S60 - application shell
 * Copyright (C) 2026 Kevin LeBlanc (eggplant48)
 * GPL v2 or later, see the Rockbox COPYING file.
 *
 * Small system services for the Rockbox core: executable memory for
 * codecs/plugins, debug output, battery.
 */
#include <e32base.h>
#include <e32std.h>
#include <e32debug.h>
#include <f32file.h>

#include "s60glue.h"

/* ---- code memory ------------------------------------------------------ */

/* Codecs and plugins are loaded by firmware/target/hosted/symbian/lc-s60.c.
 * At most one codec plus one plugin (and maybe a second codec while
 * gapless switching) are loaded at a time. */
const TInt KMaxCodeChunks = 8;

struct TCodeChunk
{
    RChunk iChunk;
    TAny*  iBase;
};

static TCodeChunk gCodeChunks[KMaxCodeChunks];
static RFastLock  gCodeLock;
static TBool      gCodeLockReady;

static void CodeLock()
{
    if (!gCodeLockReady)
    {
        /* first call comes from the Rockbox thread before any other
         * thread loads code, so this is race free */
        gCodeLock.CreateLocal();
        gCodeLockReady = ETrue;
    }
    gCodeLock.Wait();
}

extern "C" void *s60_code_alloc(unsigned long size)
{
    CodeLock();
    void* result = NULL;
    for (TInt i = 0; i < KMaxCodeChunks; i++)
    {
        if (gCodeChunks[i].iBase)
            continue;

        RChunk& chunk = gCodeChunks[i].iChunk;
        /* user-side executable memory, no capability needed */
        if (chunk.CreateLocalCode(size, size, EOwnerProcess) == KErrNone)
        {
            gCodeChunks[i].iBase = chunk.Base();
            result = chunk.Base();
        }
        break;
    }
    gCodeLock.Signal();
    return result;
}

extern "C" void s60_code_free(void *addr)
{
    if (!addr)
        return;
    CodeLock();
    for (TInt i = 0; i < KMaxCodeChunks; i++)
    {
        if (gCodeChunks[i].iBase == addr)
        {
            gCodeChunks[i].iChunk.Close();
            gCodeChunks[i].iBase = NULL;
            break;
        }
    }
    gCodeLock.Signal();
}

extern "C" void s60_code_sync(void *addr, unsigned long size)
{
    /* write back the D-cache and drop the I-cache for the new code */
    User::IMB_Range(addr, (TUint8*)addr + size);
}

/* ---- debug ------------------------------------------------------------ */

/* Boot log: E:\rockbox-s60-log.txt (or C:\Data\ if there is no card).
 * Opened, appended and closed on every line so it survives a crash.
 * Callable from any thread. */
static void AppendToLog(const TDesC8& aLine)
{
    RFs fs;
    if (fs.Connect() != KErrNone)
        return;
    _LIT(KLogE, "E:\\rockbox-s60-log.txt");
    _LIT(KLogC, "C:\\Data\\rockbox-s60-log.txt");
    RFile f;
    TInt err = f.Open(fs, KLogE, EFileWrite | EFileShareAny);
    if (err == KErrNotFound)
        err = f.Create(fs, KLogE, EFileWrite | EFileShareAny);
    if (err != KErrNone)
    {
        err = f.Open(fs, KLogC, EFileWrite | EFileShareAny);
        if (err == KErrNotFound)
            err = f.Create(fs, KLogC, EFileWrite | EFileShareAny);
    }
    if (err == KErrNone)
    {
        TInt pos = 0;
        f.Seek(ESeekEnd, pos);
        TBuf8<40> stamp;
        TTime now;
        now.HomeTime();
        TDateTime dt = now.DateTime();
        RThread me;
        stamp.Format(_L8("%02d:%02d:%02d.%03d [%x] "), dt.Hour(), dt.Minute(),
                     dt.Second(), dt.MicroSecond() / 1000, (TUint)me.Id());
        f.Write(stamp);
        f.Write(aLine);
        f.Close();
    }
    fs.Close();
}

extern "C" void s60_debug_print(const char *msg)
{
    RDebug::Printf("%s", msg);
    TPtrC8 line((const TUint8*)msg);
    AppendToLog(line);
}

/* Log CPU exceptions (KERN-EXEC 3 and friends) of the calling thread
 * before Symbian kills it. Called at the start of every thread. */
static void ExceptionHandler(TExcType aType)
{
    TBuf8<64> line;
    line.Format(_L8("rockbox: CPU exception %d in this thread\n"), (TInt)aType);
    AppendToLog(line);
    User::Panic(_L("RB-EXC"), aType);
}

extern "C" void s60_trap_exceptions(void)
{
    User::SetExceptionHandler(ExceptionHandler, 0xffffffff);
}

/* ---- battery ---------------------------------------------------------- */

/* TODO: CTelephony::GetBatteryInfo() is asynchronous and wants an active
 * scheduler; run it from the UI thread on a timer and cache the result
 * here. Until then Rockbox shows a full battery. */
static volatile TInt gBatteryPercent = -1;
static volatile TInt gCharger;

extern "C" int s60_battery_percent(void)
{
    return gBatteryPercent;
}

extern "C" int s60_charger_connected(void)
{
    return gCharger;
}
