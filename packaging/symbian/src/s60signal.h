/*
 * Rockbox for Symbian S60 - application shell
 * Copyright (C) 2026 Kevin LeBlanc (eggplant48)
 * GPL v2 or later, see the Rockbox COPYING file.
 *
 * CCrossThreadSignal: an active object owned by one thread that any
 * other thread can "poke" to make it run RunL() in the owner thread.
 * Pokes that arrive while one is already pending are merged.
 */
#ifndef S60SIGNAL_H
#define S60SIGNAL_H

#include <e32base.h>

class MSignalObserver
{
public:
    virtual void Signalled(TInt aId) = 0;
};

class CCrossThreadSignal : public CActive
{
public:
    static CCrossThreadSignal* NewL(MSignalObserver& aObserver, TInt aId,
                                    TInt aPriority = EPriorityStandard);
    ~CCrossThreadSignal();

    /* Any thread. Never blocks for long. */
    void Signal();

private:
    CCrossThreadSignal(MSignalObserver& aObserver, TInt aId, TInt aPriority);
    void ConstructL();
    void Arm();

    void RunL();
    void DoCancel();

    MSignalObserver& iObserver;
    TInt    iId;
    RThread iOwner;     /* process-owned handle: usable from any thread */
    RMutex  iLock;
    TBool   iArmed;     /* iStatus is pending and nobody completed it */
    TBool   iPending;   /* a Signal() came while not armed */
};

#endif
