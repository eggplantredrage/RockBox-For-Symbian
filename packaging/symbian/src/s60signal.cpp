/*
 * Rockbox for Symbian S60 - application shell
 * Copyright (C) 2026 Kevin LeBlanc (eggplant48)
 * GPL v2 or later, see the Rockbox COPYING file.
 */
#include "s60signal.h"

CCrossThreadSignal* CCrossThreadSignal::NewL(MSignalObserver& aObserver,
                                             TInt aId, TInt aPriority)
{
    CCrossThreadSignal* self =
        new (ELeave) CCrossThreadSignal(aObserver, aId, aPriority);
    CleanupStack::PushL(self);
    self->ConstructL();
    CleanupStack::Pop(self);
    return self;
}

CCrossThreadSignal::CCrossThreadSignal(MSignalObserver& aObserver, TInt aId,
                                       TInt aPriority)
    : CActive(aPriority), iObserver(aObserver), iId(aId)
{
    CActiveScheduler::Add(this);
}

void CCrossThreadSignal::ConstructL()
{
    User::LeaveIfError(iLock.CreateLocal());
    /* a handle owned by the process can be used by the other threads */
    User::LeaveIfError(iOwner.Open(RThread().Id(), EOwnerProcess));
    Arm();
}

CCrossThreadSignal::~CCrossThreadSignal()
{
    Cancel();
    iOwner.Close();
    iLock.Close();
}

void CCrossThreadSignal::Arm()
{
    iLock.Wait();
    iStatus = KRequestPending;
    SetActive();
    if (iPending)
    {
        iPending = EFalse;
        TRequestStatus* status = &iStatus;
        User::RequestComplete(status, KErrNone);
    }
    else
    {
        iArmed = ETrue;
    }
    iLock.Signal();
}

void CCrossThreadSignal::Signal()
{
    iLock.Wait();
    if (iArmed)
    {
        iArmed = EFalse;
        TRequestStatus* status = &iStatus;
        iOwner.RequestComplete(status, KErrNone);
    }
    else
    {
        iPending = ETrue;
    }
    iLock.Signal();
}

void CCrossThreadSignal::RunL()
{
    if (iStatus.Int() == KErrCancel)
        return;
    Arm();                      /* re-arm first so no poke is lost */
    iObserver.Signalled(iId);
}

void CCrossThreadSignal::DoCancel()
{
    iLock.Wait();
    if (iArmed)
    {
        iArmed = EFalse;
        TRequestStatus* status = &iStatus;
        User::RequestComplete(status, KErrCancel);
    }
    iLock.Signal();
}
