/*
 * Rockbox for Symbian S60 - application shell
 * Copyright (C) 2026 Kevin LeBlanc (eggplant48)
 * GPL v2 or later, see the Rockbox COPYING file.
 *
 * FM radio through the S60 3.2 Radio Utility API (Radio_Utility.dll).
 *
 * The phone's tuner is driven by the radio server; we are one of its
 * clients, like Nokia's own FM Radio app. Its audio goes straight to the
 * headset, so Rockbox only tells it what to do.
 *
 * The DLL is loaded at run time, not linked: phones without it (or with
 * a different one) still run Rockbox, just without the radio. Its
 * functions are looked up by export ordinal (S60 3.2's Radio_UtilityU.DEF)
 * and called as plain functions with the object as the first argument,
 * which is how ARM EABI calls a non-virtual member function.
 *
 * All Radio Utility objects belong to one Symbian thread ("rb-radio") with
 * its own active scheduler. Rockbox asks for things by writing the gWant*
 * variables and poking the thread; the thread publishes what it knows in
 * the gHave* variables.
 */
#include <e32base.h>
#include <e32math.h>
#include <aknglobalnote.h>

#include "s60signal.h"
#include "s60glue.h"

/* ---- the parts of the Radio Utility API we use ---------------------- */

enum TFmRadioFrequencyRange
{
    EFmRangeEuroAmerica = 0x01,
    EFmRangeJapan       = 0x02
};

enum TPlayerState
{
    ERadioPlayerIdle,
    ERadioPlayerPlaying
};

const TInt KFmRadioErrAntennaNotConnected = -12056;
const TInt KFmRadioErrOfflineMode         = -12058;

/* Observer interfaces, in the order of their virtual functions. The first
 * four tuner callbacks are the ones we rely on by name; the later ones
 * (antenna, offline mode, frequency changed...) are only taken as "the
 * tuner state changed, look again", so it doesn't matter if a firmware
 * has fewer of them or orders them differently. */
class MRadioFmTunerObserver
{
public:
    virtual void MrftoRequestTunerControlComplete(TInt aError) = 0;
    virtual void MrftoSetFrequencyRangeComplete(TInt aError) = 0;
    virtual void MrftoSetFrequencyComplete(TInt aError) = 0;
    virtual void MrftoStationSeekComplete(TInt aError, TInt aFrequency) = 0;
    virtual void MrftoFmTransmitterStatusChange(TBool aActive) = 0;
    virtual void MrftoAntennaStatusChange(TBool aAttached) = 0;
    virtual void MrftoOfflineModeStatusChange(TBool aOfflineMode) = 0;
    virtual void MrftoFrequencyRangeChange(TFmRadioFrequencyRange aNewRange) = 0;
    virtual void MrftoFrequencyChange(TInt aNewFrequency) = 0;
    virtual void MrftoForcedMonoChange(TBool aForcedMono) = 0;
    virtual void MrftoSquelchChange(TBool aSquelch) = 0;
    /* spare slots, in case a firmware calls more than we know of */
    virtual void MrftoSpare1(TInt) {}
    virtual void MrftoSpare2(TInt) {}
    virtual void MrftoSpare3(TInt) {}
    virtual void MrftoSpare4(TInt) {}
};

class MRadioPlayerObserver
{
public:
    virtual void MrpoStateChange(TPlayerState aState, TInt aError) = 0;
    virtual void MrpoVolumeChange(TInt aVolume) = 0;
    virtual void MrpoMuteChange(TBool aMute) = 0;
    virtual void MrpoBalanceChange(TInt aLeft, TInt aRight) = 0;
    virtual void MrpoSpare1(TInt) {}
    virtual void MrpoSpare2(TInt) {}
};

/* Export ordinals of Radio_Utility.dll (EABI) */
enum
{
    ORD_UTIL_PLAYER_L   = 6,   /* CRadioUtility::RadioPlayerUtilityL */
    ORD_UTIL_TUNER_L    = 7,   /* CRadioUtility::RadioFmTunerUtilityL */
    ORD_UTIL_NEW_L      = 8,   /* CRadioUtility::NewL(TBool) */
    ORD_UTIL_DELETE     = 9,   /* CRadioUtility::~CRadioUtility (deleting) */
    ORD_PLAYER_MUTE     = 43,
    ORD_PLAYER_PLAY     = 44,
    ORD_PLAYER_STOP     = 45,
    ORD_PLAYER_CLOSE    = 46,
    ORD_PLAYER_SETVOL   = 48,
    ORD_TUNER_SEEK      = 53,
    ORD_TUNER_SETFREQ   = 54,
    ORD_TUNER_SETRANGE  = 57,
    ORD_TUNER_FORCEMONO = 59,
    ORD_TUNER_REQUEST   = 60,
    ORD_TUNER_OFFLINE   = 62,
    ORD_TUNER_CLOSE     = 63,
    ORD_PLAYER_MAXVOL   = 72,
    ORD_TUNER_GETFREQ   = 75,
    ORD_TUNER_STEREO    = 76,
    ORD_TUNER_SIGNAL    = 78,
    ORD_TUNER_MAXSIGNAL = 79,
    ORD_LAST            = 101  /* the table has exactly this many */
};

typedef TAny* (*TNewLFn)(TBool);
typedef TAny* (*TGetUtilLFn)(TAny*, TAny*);
typedef void  (*TVoidFn)(TAny*);
typedef void  (*TVoidIntFn)(TAny*, TInt);
typedef TInt  (*TIntIntFn)(TAny*, TInt);
typedef TInt  (*TIntRefFn)(TAny*, TInt&);

/* The library handle belongs to the thread that loaded it (the Rockbox
 * thread), so the radio thread can't use it for lookups: the addresses
 * are looked up once, at load time, and kept here. */
static RLibrary         gRadioLib;
static TBool            gRadioLibOk;
static TLibraryFunction gRadioFn[ORD_LAST + 1];

static TLibraryFunction Fn(TInt aOrdinal)
{
    return gRadioFn[aOrdinal];
}

#define CALL_V(ord, obj)          ((TVoidFn)Fn(ord))(obj)
#define CALL_VI(ord, obj, a)      ((TVoidIntFn)Fn(ord))(obj, a)
#define CALL_II(ord, obj, a)      ((TIntIntFn)Fn(ord))(obj, a)
#define CALL_IR(ord, obj, r)      ((TIntRefFn)Fn(ord))(obj, r)

/* ---- shared state ------------------------------------------------------ */

/* what Rockbox wants (written by the Rockbox thread) */
static volatile TInt gWantPower;
static volatile TInt gWantFreq = 87500000;
static volatile TInt gWantFreqSeq;
static volatile TInt gWantMute = 1;
static volatile TInt gWantMono;
static volatile TInt gWantJapan;
static volatile TInt gWantVolumeDb = -20;
static volatile TInt gShutdown;

/* what the radio thread knows (written by the radio thread) */
static volatile TInt gHaveState;        /* enum s60_radio_state */
static volatile TInt gHaveFreqSeq;      /* last gWantFreqSeq that is done */
static volatile TInt gHaveFreqOk;       /* that tune succeeded */
static volatile TInt gHaveSignal;
static volatile TInt gHaveMaxSignal = 1;
static volatile TInt gHaveStereo;

class CRadioEngine;
static CRadioEngine* gRadio;
static RThread       gRadioThread;
static RSemaphore    gRadioReady;
static TBool         gRadioStarted;

class CRadioEngine : public CBase,
                     public MRadioFmTunerObserver,
                     public MRadioPlayerObserver,
                     public MSignalObserver
{
public:
    static CRadioEngine* NewL()
    {
        CRadioEngine* self = new (ELeave) CRadioEngine;
        CleanupStack::PushL(self);
        self->ConstructL();
        CleanupStack::Pop(self);
        return self;
    }

    ~CRadioEngine()
    {
        PowerOff();
        delete iPoll;
        delete iCommand;
    }

    void Poke() { iCommand->Signal(); }

private:
    void ConstructL()
    {
        iCommand = CCrossThreadSignal::NewL(*this, 0, EPriorityHigh);
        iPoll = CPeriodic::NewL(CActive::EPriorityLow);
    }

    /* ---- commands from Rockbox ---- */

    void Signalled(TInt /*aId*/)
    {
        if (gShutdown)
        {
            PowerOff();
            CActiveScheduler::Stop();
            return;
        }

        if (gWantPower && !iUtil)
            PowerOn();
        else if (!gWantPower && iUtil)
            PowerOff();

        if (iReady)
            Apply();
    }

    void PowerOn()
    {
        s60_debug_print("rockbox: radio power on\n");
        TRAPD(err,
            iUtil   = ((TNewLFn)Fn(ORD_UTIL_NEW_L))(ETrue);
            iTuner  = ((TGetUtilLFn)Fn(ORD_UTIL_TUNER_L))(
                          iUtil, static_cast<MRadioFmTunerObserver*>(this));
            iPlayer = ((TGetUtilLFn)Fn(ORD_UTIL_PLAYER_L))(
                          iUtil, static_cast<MRadioPlayerObserver*>(this));
        );
        if (err != KErrNone || !iUtil || !iTuner || !iPlayer)
        {
            s60_logf("rockbox: radio utility failed: %d\n", err);
            DeleteUtil();
            gHaveState = S60_RADIO_ERROR;
            return;
        }
        RequestControl();
    }

    void RequestControl()
    {
        gHaveState = S60_RADIO_STARTING;
        iRequesting = ETrue;
        CALL_V(ORD_TUNER_REQUEST, iTuner);
    }

    void PowerOff()
    {
        if (!iUtil)
            return;
        s60_debug_print("rockbox: radio power off\n");
        iPoll->Cancel();
        if (iPlaying)
            CALL_V(ORD_PLAYER_STOP, iPlayer);
        iPlaying = EFalse;
        CALL_V(ORD_PLAYER_CLOSE, iPlayer);
        CALL_V(ORD_TUNER_CLOSE, iTuner);
        DeleteUtil();
        iReady = EFalse;
        iRequesting = EFalse;
        iTuning = EFalse;
        gHaveState = S60_RADIO_OFF;
    }

    void DeleteUtil()
    {
        if (iUtil)
            CALL_V(ORD_UTIL_DELETE, iUtil);   /* also frees tuner/player */
        iUtil = iTuner = iPlayer = NULL;
    }

    /* bring the tuner and player in line with gWant* */
    void Apply()
    {
        if (gWantMono != iMono)
        {
            iMono = gWantMono;
            CALL_II(ORD_TUNER_FORCEMONO, iTuner, iMono);
        }

        if (gWantJapan != iJapan && !iTuning)
        {
            iJapan = gWantJapan;
            iTuning = ETrue;
            iRangeChange = ETrue;
            CALL_VI(ORD_TUNER_SETRANGE, iTuner,
                    iJapan ? EFmRangeJapan : EFmRangeEuroAmerica);
            return;   /* the rest after MrftoSetFrequencyRangeComplete */
        }

        TInt seq = gWantFreqSeq;
        if (seq != iFreqSeq && !iTuning)
        {
            iFreqSeq = seq;
            iTuning = ETrue;
            CALL_VI(ORD_TUNER_SETFREQ, iTuner, gWantFreq);
        }

        ApplyVolume();

        /* the player runs while unmuted; muting stops it so the radio
         * server can let go of the audio while Rockbox plays music */
        TBool play = !gWantMute;
        if (play && !iPlaying)
        {
            iPlaying = ETrue;
            CALL_V(ORD_PLAYER_PLAY, iPlayer);
        }
        else if (!play && iPlaying)
        {
            iPlaying = EFalse;
            CALL_V(ORD_PLAYER_STOP, iPlayer);
        }
    }

    void ApplyVolume()
    {
        if (gWantVolumeDb == iVolumeDb)
            return;
        iVolumeDb = gWantVolumeDb;

        TInt maxvol = 0;
        if (CALL_IR(ORD_PLAYER_MAXVOL, iPlayer, maxvol) != KErrNone
            || maxvol <= 0)
            maxvol = 10;

        TReal gain = 0;
        if (iVolumeDb > -99)
            Math::Pow(gain, 10.0, iVolumeDb / 20.0);
        TInt vol = (TInt)(gain * maxvol + 0.5);
        CALL_II(ORD_PLAYER_SETVOL, iPlayer, vol);
    }

    /* read signal strength and stereo into gHave* */
    void ReadSignal()
    {
        TInt v = 0;
        if (CALL_IR(ORD_TUNER_SIGNAL, iTuner, v) == KErrNone)
            gHaveSignal = v;
        if (CALL_IR(ORD_TUNER_MAXSIGNAL, iTuner, v) == KErrNone && v > 0)
            gHaveMaxSignal = v;
        if (CALL_IR(ORD_TUNER_STEREO, iTuner, v) == KErrNone)
            gHaveStereo = v ? 1 : 0;
    }

    static TInt PollCallback(TAny* aSelf)
    {
        CRadioEngine* self = static_cast<CRadioEngine*>(aSelf);
        if (self->iReady)
            self->ReadSignal();
        return 1;
    }

    void ShowNote(const TDesC& aText)
    {
        TRAP_IGNORE(
            CAknGlobalNote* note = CAknGlobalNote::NewLC();
            note->ShowNoteL(EAknGlobalInformationNote, aText);
            CleanupStack::PopAndDestroy(note);
        );
    }

    /* ---- MRadioFmTunerObserver ---- */

    void MrftoRequestTunerControlComplete(TInt aError)
    {
        iRequesting = EFalse;
        s60_logf("rockbox: radio tuner control: %d\n", aError);

        if (aError != KErrNone)
        {
            if (aError == KFmRadioErrAntennaNotConnected)
            {
                gHaveState = S60_RADIO_NO_ANTENNA;
                _LIT(KNoAntenna,
                     "Plug in your headset: its cable is the radio antenna.");
                ShowNote(KNoAntenna);
            }
            else if (aError == KFmRadioErrOfflineMode)
            {
                gHaveState = S60_RADIO_ERROR;
                _LIT(KOffline, "The radio can't play in Offline mode.");
                ShowNote(KOffline);
            }
            else
            {
                gHaveState = S60_RADIO_ERROR;
            }
            return;
        }

        iReady = ETrue;
        gHaveState = S60_RADIO_READY;
        CALL_II(ORD_TUNER_OFFLINE, iTuner, ETrue);   /* best effort */

        /* apply everything from scratch */
        iMono = -1;
        iJapan = 0;           /* the tuner starts in the Euro/America range */
        iFreqSeq = gWantFreqSeq - 1;
        iVolumeDb = 1;
        iPlaying = EFalse;
        Apply();

        iPoll->Start(500000, 500000, TCallBack(PollCallback, this));
    }

    void MrftoSetFrequencyRangeComplete(TInt aError)
    {
        s60_logf("rockbox: radio range: %d\n", aError);
        iTuning = EFalse;
        iRangeChange = EFalse;
        iFreqSeq = gWantFreqSeq - 1;   /* tune again in the new range */
        if (iReady)
            Apply();
    }

    void MrftoSetFrequencyComplete(TInt aError)
    {
        iTuning = EFalse;
        if (iReady)
            ReadSignal();
        gHaveFreqOk = (aError == KErrNone);
        s60_logf("rockbox: radio tune %d Hz: %d, signal %d/%d%s\n",
                 gWantFreq, aError, gHaveSignal, gHaveMaxSignal,
                 gHaveStereo ? ", stereo" : "");
        gHaveFreqSeq = iFreqSeq;
        if (iReady)
            Apply();   /* another frequency may be waiting */
    }

    void MrftoStationSeekComplete(TInt /*aError*/, TInt /*aFrequency*/)
    {
        /* Rockbox does its own scanning */
    }

    /* everything else only means "something changed" */
    void Changed()
    {
        if (gHaveState == S60_RADIO_NO_ANTENNA && gWantPower && iUtil
            && !iRequesting)
        {
            s60_debug_print("rockbox: radio state changed, retrying\n");
            RequestControl();   /* maybe the headset is in now */
        }
        else if (iReady)
        {
            ReadSignal();
        }
    }

    void MrftoFmTransmitterStatusChange(TBool) { Changed(); }
    void MrftoAntennaStatusChange(TBool)       { Changed(); }
    void MrftoOfflineModeStatusChange(TBool)   { Changed(); }
    void MrftoFrequencyRangeChange(TFmRadioFrequencyRange) { Changed(); }
    void MrftoFrequencyChange(TInt)            { Changed(); }
    void MrftoForcedMonoChange(TBool)          { Changed(); }
    void MrftoSquelchChange(TBool)             { Changed(); }

    /* ---- MRadioPlayerObserver ---- */

    void MrpoStateChange(TPlayerState aState, TInt aError)
    {
        s60_logf("rockbox: radio player state %d: %d\n", (int)aState, aError);
        if (aState == ERadioPlayerIdle && iPlaying && aError != KErrNone)
            iPlaying = EFalse;   /* e.g. a call took the audio */
    }
    void MrpoVolumeChange(TInt) {}
    void MrpoMuteChange(TBool) {}
    void MrpoBalanceChange(TInt, TInt) {}

private:
    CCrossThreadSignal* iCommand;
    CPeriodic*          iPoll;
    TAny*  iUtil;
    TAny*  iTuner;
    TAny*  iPlayer;
    TBool  iReady;        /* we have tuner control */
    TBool  iRequesting;
    TBool  iTuning;       /* a SetFrequency(Range) is in flight */
    TBool  iRangeChange;
    TBool  iPlaying;
    TInt   iFreqSeq;
    TInt   iMono;
    TInt   iJapan;
    TInt   iVolumeDb;
};

static TInt RadioThreadMain(TAny* /*aArg*/)
{
    s60_trap_exceptions();
    CTrapCleanup* cleanup = CTrapCleanup::New();
    if (!cleanup)
        return KErrNoMemory;

    CActiveScheduler* scheduler = new CActiveScheduler;
    if (!scheduler)
    {
        delete cleanup;
        return KErrNoMemory;
    }
    CActiveScheduler::Install(scheduler);

    TRAPD(err,
        gRadio = CRadioEngine::NewL();
        gRadioReady.Signal();
        CActiveScheduler::Start();
    );

    if (err != KErrNone)
    {
        s60_logf("rockbox: radio thread failed: %d\n", err);
        gRadioReady.Signal();
    }

    delete gRadio;
    gRadio = NULL;
    delete scheduler;
    delete cleanup;
    return err;
}

static TBool LoadRadioLibrary()
{
    _LIT(KRadioLib, "radio_utility.dll");
    TInt err = gRadioLib.Load(KRadioLib);
    if (err != KErrNone)
    {
        s60_logf("rockbox: no radio library: %d\n", err);
        return EFalse;
    }

    /* Make sure this is the export table we know: all the functions we
     * call are there and the table ends where S60 3.2's does. */
    static const TInt KUsed[] = {
        ORD_UTIL_PLAYER_L, ORD_UTIL_TUNER_L, ORD_UTIL_NEW_L, ORD_UTIL_DELETE,
        ORD_PLAYER_MUTE, ORD_PLAYER_PLAY, ORD_PLAYER_STOP, ORD_PLAYER_CLOSE,
        ORD_PLAYER_SETVOL, ORD_TUNER_SEEK, ORD_TUNER_SETFREQ,
        ORD_TUNER_SETRANGE, ORD_TUNER_FORCEMONO, ORD_TUNER_REQUEST,
        ORD_TUNER_OFFLINE, ORD_TUNER_CLOSE, ORD_PLAYER_MAXVOL,
        ORD_TUNER_GETFREQ, ORD_TUNER_STEREO, ORD_TUNER_SIGNAL,
        ORD_TUNER_MAXSIGNAL, ORD_LAST
    };
    for (TUint i = 0; i < sizeof(KUsed) / sizeof(KUsed[0]); i++)
    {
        gRadioFn[KUsed[i]] = gRadioLib.Lookup(KUsed[i]);
        if (!gRadioFn[KUsed[i]])
        {
            s60_logf("rockbox: radio library lacks export %d\n", KUsed[i]);
            gRadioLib.Close();
            return EFalse;
        }
    }
    if (gRadioLib.Lookup(ORD_LAST + 1))
    {
        s60_debug_print("rockbox: radio library is a newer version, "
                        "not using it\n");
        gRadioLib.Close();
        return EFalse;
    }

    s60_debug_print("rockbox: radio library OK\n");
    return ETrue;
}

/* ---- C interface (s60glue.h), called from the Rockbox thread ---------- */

static void PokeRadio()
{
    if (gRadio)
        gRadio->Poke();
}

extern "C" int s60_radio_init(void)
{
    if (gRadioStarted)
        return 1;

    gRadioLibOk = LoadRadioLibrary();
    if (!gRadioLibOk)
        return 0;

    if (gRadioReady.CreateLocal(0) != KErrNone)
        return 0;

    _LIT(KRadioThreadName, "rb-radio");
    TInt err = gRadioThread.Create(KRadioThreadName, RadioThreadMain,
                                   0x8000, NULL, NULL, EOwnerProcess);
    if (err != KErrNone)
    {
        s60_logf("rockbox: cannot create radio thread: %d\n", err);
        return 0;
    }

    gRadioThread.Resume();
    gRadioReady.Wait();
    gRadioStarted = (gRadio != NULL);
    return gRadioStarted;
}

extern "C" void s60_radio_power(int on)
{
    gWantPower = on;
    PokeRadio();
}

extern "C" void s60_radio_tune(int hz)
{
    gWantFreq = hz;
    gWantFreqSeq++;
    PokeRadio();
}

extern "C" int s60_radio_tune_seq(void)
{
    return gWantFreqSeq;
}

extern "C" int s60_radio_tune_done(int seq, int *ok)
{
    if (gHaveFreqSeq != seq)
        return 0;
    *ok = gHaveFreqOk;
    return 1;
}

extern "C" void s60_radio_mute(int mute)
{
    gWantMute = mute;
    PokeRadio();
}

extern "C" void s60_radio_mono(int mono)
{
    gWantMono = mono;
    PokeRadio();
}

extern "C" void s60_radio_japan(int japan)
{
    gWantJapan = japan;
    PokeRadio();
}

extern "C" void s60_radio_set_volume(int db)
{
    gWantVolumeDb = db;
    if (gWantPower)
        PokeRadio();
}

extern "C" int s60_radio_state(void)
{
    return gHaveState;
}

extern "C" int s60_radio_signal(int *max)
{
    *max = gHaveMaxSignal;
    return gHaveSignal;
}

extern "C" int s60_radio_stereo(void)
{
    return gHaveStereo;
}

extern "C" void s60_radio_shutdown(void)
{
    if (!gRadioStarted)
        return;
    gRadioStarted = EFalse;

    TRequestStatus status;
    gRadioThread.Logon(status);
    gShutdown = 1;
    PokeRadio();
    User::WaitForRequest(status);

    gRadioThread.Close();
    gRadioReady.Close();
    gRadioLib.Close();
}
