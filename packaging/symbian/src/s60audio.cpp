/*
 * Rockbox for Symbian S60 - application shell
 * Copyright (C) 2026 Kevin LeBlanc (eggplant48)
 * GPL v2 or later, see the Rockbox COPYING file.
 *
 * Audio output: a CMdaAudioOutputStream on its own thread with its own
 * active scheduler, so playback keeps going while the UI thread is busy
 * or the app is in the background.
 *
 * The stream always has S60_AUDIO_BUFFERS buffers queued while playing.
 * Each time one has been copied (MaoscBufferCopied) we refill it from
 * Rockbox with s60_audio_fill() and queue it again. When Rockbox has
 * nothing to give, the buffer is silence; Rockbox stops us explicitly
 * with s60_audio_stop().
 */
#include <e32base.h>
#include <e32math.h>
#include <mdaaudiooutputstream.h>
#include <mda/common/audio.h>

#include "s60config.h"
#include "s60signal.h"
#include "s60glue.h"

/* commands from the Rockbox thread (any thread, really) */
static volatile TInt gWantPlay;
static volatile TInt gVolumeDb = -20;
static volatile TInt gShutdown;

class CAudioEngine;
static CAudioEngine* gEngine;          /* lives on the audio thread */
static RThread       gAudioThread;     /* process-owned handle */
static TBool         gAudioStarted;
static RSemaphore    gAudioReady;

class CAudioEngine : public CBase,
                     public MMdaAudioOutputStreamCallback,
                     public MSignalObserver
{
public:
    static CAudioEngine* NewL()
    {
        CAudioEngine* self = new (ELeave) CAudioEngine;
        CleanupStack::PushL(self);
        self->ConstructL();
        CleanupStack::Pop(self);
        return self;
    }

    ~CAudioEngine()
    {
        delete iCommand;
        if (iStream)
        {
            iStream->Stop();
            delete iStream;
        }
        for (TInt i = 0; i < S60_AUDIO_BUFFERS; i++)
            delete iBuf[i];
    }

    /* any thread */
    void Poke() { iCommand->Signal(); }

private:
    void ConstructL()
    {
        for (TInt i = 0; i < S60_AUDIO_BUFFERS; i++)
            iBuf[i] = HBufC8::NewL(S60_AUDIO_BUFFER_BYTES);

        iCommand = CCrossThreadSignal::NewL(*this, 0, EPriorityHigh);

        iStream = CMdaAudioOutputStream::NewL(*this, EMdaPriorityMax,
                                              EMdaPriorityPreferenceTime);
        iSettings.Query();
        iSettings.iSampleRate = TMdaAudioDataSettings::ESampleRate44100Hz;
        iSettings.iChannels   = TMdaAudioDataSettings::EChannelsStereo;
        iSettings.iFlags      = TMdaAudioDataSettings::ENoNetworkRouting;
        iSettings.iVolume     = 0;
        iStream->Open(&iSettings);   /* -> MaoscOpenComplete */
    }

    /* MSignalObserver: a command arrived */
    void Signalled(TInt /*aId*/)
    {
        if (gShutdown)
        {
            StopStream();
            CActiveScheduler::Stop();
            return;
        }

        ApplyVolume();

        if (gWantPlay && iOpen && !iPlaying)
            StartStream();
        else if (!gWantPlay && iPlaying)
            StopStream();
    }

    void ApplyVolume()
    {
        if (!iOpen || gVolumeDb == iAppliedDb)
            return;
        iAppliedDb = gVolumeDb;

        /* dB -> linear share of the stream's range */
        TReal gain = 0;
        if (iAppliedDb > -99)
            Math::Pow(gain, 10.0, iAppliedDb / 20.0);
        TInt vol = (TInt)(gain * iStream->MaxVolume() + 0.5);
        iStream->SetVolume(vol);
    }

    void StartStream()
    {
        s60_debug_print("rockbox: audio stream start\n");
        iPlaying = ETrue;
        for (TInt i = 0; i < S60_AUDIO_BUFFERS; i++)
            Feed(i);
    }

    void StopStream()
    {
        if (!iPlaying)
            return;
        iPlaying = EFalse;
        iStream->Stop();  /* queued buffers come back with KErrAbort */
    }

    void Feed(TInt aIndex)
    {
        /* The stream keeps a reference to the descriptor object we pass
         * until MaoscBufferCopied, so it must outlive this call: pass the
         * HBufC8 itself (it lives on the heap), never a TPtr8 on the
         * stack. */
        HBufC8* buf = iBuf[aIndex];
        TPtr8 p = buf->Des();
        p.SetLength(S60_AUDIO_BUFFER_BYTES);
        s60_audio_fill((void*)p.Ptr(), S60_AUDIO_BUFFER_BYTES);
        TRAPD(err, iStream->WriteL(*buf));
        if (err != KErrNone)
            iPlaying = EFalse;
    }

    /* MMdaAudioOutputStreamCallback */
    void MaoscOpenComplete(TInt aError)
    {
        if (aError != KErrNone)
        {
            s60_logf("rockbox: audio stream open failed: %d\n", aError);
            return;
        }
        s60_debug_print("rockbox: audio stream open\n");

        TRAP_IGNORE(iStream->SetAudioPropertiesL(
            TMdaAudioDataSettings::ESampleRate44100Hz,
            TMdaAudioDataSettings::EChannelsStereo));
        iStream->SetPriority(EMdaPriorityMax, EMdaPriorityPreferenceTime);

        iOpen = ETrue;
        iAppliedDb = 1;          /* force */
        ApplyVolume();

        if (gWantPlay)
            StartStream();
    }

    void MaoscBufferCopied(TInt aError, const TDesC8& aBuffer)
    {
        if (aError != KErrNone || !iPlaying)
            return;

        for (TInt i = 0; i < S60_AUDIO_BUFFERS; i++)
        {
            if (iBuf[i] == &aBuffer || iBuf[i]->Ptr() == aBuffer.Ptr())
            {
                Feed(i);
                break;
            }
        }
    }

    void MaoscPlayComplete(TInt aError)
    {
        /* KErrUnderflow: we were too slow (or the phone was busy).
         * KErrCancel: our own Stop(). Anything else: e.g. a call took
         * the audio. Restart if Rockbox still wants to play. */
        s60_logf("rockbox: audio play complete: %d\n", aError);
        iPlaying = EFalse;
        if (gWantPlay && aError != KErrCancel && iOpen)
            StartStream();
    }

private:
    CMdaAudioOutputStream* iStream;
    TMdaAudioDataSettings  iSettings;
    CCrossThreadSignal*    iCommand;
    HBufC8*                iBuf[S60_AUDIO_BUFFERS];
    TBool                  iOpen;
    TBool                  iPlaying;
    TInt                   iAppliedDb;
};

static TInt AudioThreadMain(TAny* /*aArg*/)
{
    s60_trap_exceptions();
    s60_debug_print("rockbox: audio thread running\n");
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
        gEngine = CAudioEngine::NewL();
        gAudioReady.Signal();
        CActiveScheduler::Start();
    );

    if (err != KErrNone)
    {
        s60_debug_print("rockbox: audio engine failed to start\n");
        gAudioReady.Signal();   /* don't leave the creator waiting */
    }

    delete gEngine;
    gEngine = NULL;
    delete scheduler;
    delete cleanup;
    return err;
}

/* ---- C interface (s60glue.h) ------------------------------------------ */

extern "C" void s60_audio_init(void)
{
    if (gAudioStarted)
        return;

    if (gAudioReady.CreateLocal(0) != KErrNone)
        return;

    _LIT(KAudioThreadName, "rb-audio");
    /* NULL heap: share the process heap */
    TInt err = gAudioThread.Create(KAudioThreadName, AudioThreadMain,
                                   0x10000, NULL, NULL, EOwnerProcess);
    if (err != KErrNone)
    {
        s60_debug_print("rockbox: cannot create audio thread\n");
        return;
    }

    gAudioThread.SetPriority(EPriorityMore);
    gAudioThread.Resume();
    gAudioReady.Wait();
    gAudioStarted = (gEngine != NULL);
}

extern "C" void s60_audio_play(void)
{
    gWantPlay = 1;
    if (gEngine)
        gEngine->Poke();
}

extern "C" void s60_audio_stop(void)
{
    gWantPlay = 0;
    if (gEngine)
        gEngine->Poke();
}

extern "C" void s60_audio_set_volume(int db)
{
    gVolumeDb = db;
    if (gEngine)
        gEngine->Poke();
}

extern "C" void s60_audio_shutdown(void)
{
    if (!gAudioStarted)
        return;
    gAudioStarted = EFalse;

    TRequestStatus status;
    gAudioThread.Logon(status);
    gShutdown = 1;
    if (gEngine)
        gEngine->Poke();
    User::WaitForRequest(status);

    gAudioThread.Close();
    gAudioReady.Close();
}
