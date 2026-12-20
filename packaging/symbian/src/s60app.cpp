/*
 * Rockbox for Symbian S60 - application shell
 * Copyright (C) 2026 Kevin LeBlanc (eggplant48)
 * GPL v2 or later, see the Rockbox COPYING file.
 *
 * The Avkon application: a full-screen window that shows the Rockbox
 * framebuffer, forwards keys and media keys, keeps the backlight awake
 * on request, and starts/stops the Rockbox thread.
 */
#include <eikstart.h>
#include <aknapp.h>
#include <akndoc.h>
#include <aknappui.h>
#include <eikbtgpc.h>
#include <eikspane.h>
#include <avkon.hrh>
#include <coecntrl.h>
#include <fbs.h>
#include <w32std.h>
#include <e32keys.h>

#include <remconcoreapitargetobserver.h>
#include <remconcoreapitarget.h>
#include <remconinterfaceselector.h>

#include "s60config.h"
#include "s60signal.h"
#include "s60glue.h"

const TUid KUidRockbox = { S60_APP_UID };

/* ---- framebuffer shared with the Rockbox thread ----------------------- */

static TUint16 gShadow[S60_LCD_WIDTH * S60_LCD_HEIGHT];
static RMutex  gFbLock;
static TRect   gDirty;             /* empty when nothing to show */
static CCrossThreadSignal* gRedrawSignal;
static CCrossThreadSignal* gExitSignal;
static volatile TInt gBacklightOn = 1;

enum { KSignalRedraw = 1, KSignalExit };

extern "C" void s60_lcd_present(const unsigned short *fb, int fb_width,
                                int x, int y, int w, int h)
{
    if (!gRedrawSignal)
        return;

    gFbLock.Wait();
    for (int row = y; row < y + h; row++)
        Mem::Copy(&gShadow[row * S60_LCD_WIDTH + x],
                  &fb[row * fb_width + x], w * sizeof(TUint16));

    TRect r(TPoint(x, y), TSize(w, h));
    if (gDirty.IsEmpty())
        gDirty = r;
    else
        gDirty.BoundingRect(r);
    gFbLock.Signal();

    gRedrawSignal->Signal();
}

extern "C" void s60_backlight_set(int on)
{
    gBacklightOn = on;
}

extern "C" void s60_rockbox_exited(void)
{
    if (gExitSignal)
        gExitSignal->Signal();
}

/* ---- the window ------------------------------------------------------- */

class CRockboxContainer : public CCoeControl
{
public:
    void ConstructL(const TRect& aRect)
    {
        CreateWindowL();
        iBitmap = new (ELeave) CFbsBitmap;
        User::LeaveIfError(iBitmap->Create(
            TSize(S60_LCD_WIDTH, S60_LCD_HEIGHT), EColor64K));
        SetRect(aRect);
        ActivateL();
    }

    ~CRockboxContainer()
    {
        delete iBitmap;
    }

    /* UI thread: pull the dirty rectangle from the shadow buffer */
    void Refresh()
    {
        gFbLock.Wait();
        TRect r = gDirty;
        gDirty = TRect();
        if (!r.IsEmpty())
        {
            iBitmap->LockHeap();
            TUint8* base = (TUint8*)iBitmap->DataAddress();
            TInt stride = CFbsBitmap::ScanLineLength(S60_LCD_WIDTH, EColor64K);
            for (TInt row = r.iTl.iY; row < r.iBr.iY; row++)
                Mem::Copy(base + row * stride + r.iTl.iX * 2,
                          &gShadow[row * S60_LCD_WIDTH + r.iTl.iX],
                          r.Width() * 2);
            iBitmap->UnlockHeap();
        }
        gFbLock.Signal();

        if (!r.IsEmpty())
        {
            r.Move(Origin());       /* LCD -> window coordinates */
            DrawRect(r);
        }
    }

    void RefreshAll()
    {
        gFbLock.Wait();
        gDirty = TRect(0, 0, S60_LCD_WIDTH, S60_LCD_HEIGHT);
        gFbLock.Signal();
        Refresh();
        DrawNow();      /* borders too */
    }

private:
    /* top-left of the Rockbox screen in the window (centred) */
    TPoint Origin() const
    {
        TSize s = Size();
        return TPoint((s.iWidth  - S60_LCD_WIDTH)  / 2,
                      (s.iHeight - S60_LCD_HEIGHT) / 2);
    }

    /* redraw just this part of the window, right now */
    void DrawRect(const TRect& aWinRect)
    {
        Window().Invalidate(aWinRect);
        ActivateGc();
        Window().BeginRedraw(aWinRect);
        Draw(aWinRect);
        Window().EndRedraw();
        DeactivateGc();
    }

    void Draw(const TRect& aRect) const
    {
        CWindowGc& gc = SystemGc();
        TPoint o = Origin();

        /* borders, if the screen is bigger than the Rockbox LCD */
        TRect lcd(o, TSize(S60_LCD_WIDTH, S60_LCD_HEIGHT));
        if (!lcd.Contains(aRect.iTl) || !lcd.Contains(aRect.iBr - TPoint(1, 1)))
        {
            gc.SetBrushColor(KRgbBlack);
            gc.SetBrushStyle(CGraphicsContext::ESolidBrush);
            gc.SetPenStyle(CGraphicsContext::ENullPen);
            gc.DrawRect(aRect);
        }

        TRect src = aRect;
        src.Intersection(lcd);
        if (src.IsEmpty())
            return;
        gc.BitBlt(src.iTl, iBitmap, TRect(src.iTl - o, src.Size()));
    }

    TKeyResponse OfferKeyEventL(const TKeyEvent& aKeyEvent, TEventCode aType)
    {
        int key = MapScanCode(aKeyEvent.iScanCode);
        if (key == S60_KEY_NONE)
            return EKeyWasNotConsumed;

        if (aType == EEventKeyDown)
            s60_key_event(key, 1);
        else if (aType == EEventKeyUp)
            s60_key_event(key, 0);
        return EKeyWasConsumed;
    }

    static int MapScanCode(TInt aScanCode)
    {
        switch (aScanCode)
        {
        case EStdKeyUpArrow:    return S60_KEY_UP;
        case EStdKeyDownArrow:  return S60_KEY_DOWN;
        case EStdKeyLeftArrow:  return S60_KEY_LEFT;
        case EStdKeyRightArrow: return S60_KEY_RIGHT;
        case EStdKeyDevice3:
        case EStdKeyEnter:      return S60_KEY_SELECT;
        case EStdKeyDevice0:    return S60_KEY_LSK;
        case EStdKeyDevice1:    return S60_KEY_RSK;
        case EStdKeyYes:        return S60_KEY_CALL;
        case EStdKeyBackspace:  return S60_KEY_CLEAR;
        case EStdKeySpace:      return S60_KEY_SPACE;
        case EStdKeyComma:      return S60_KEY_PREV;
        case EStdKeyFullStop:   return S60_KEY_NEXT;
        default:                return S60_KEY_NONE;
        }
    }

    CFbsBitmap* iBitmap;
};

/* ---- the AppUi -------------------------------------------------------- */

class CRockboxAppUi : public CAknAppUi,
                      public MSignalObserver,
                      public MRemConCoreApiTargetObserver
{
public:
    void ConstructL()
    {
        s60_trap_exceptions();
        s60_debug_print("rockbox: AppUi::ConstructL\n");
        BaseConstructL(EAknEnableSkin | EAppOrientationLandscape);
        s60_debug_print("rockbox: BaseConstructL done\n");

        /* full screen: no status pane, no softkey labels */
        if (StatusPane())
            StatusPane()->MakeVisible(EFalse);
        if (Cba())
            Cba()->MakeVisible(EFalse);

        User::LeaveIfError(gFbLock.CreateLocal());
        gRedrawSignal = CCrossThreadSignal::NewL(*this, KSignalRedraw);
        gExitSignal   = CCrossThreadSignal::NewL(*this, KSignalExit);

        iContainer = new (ELeave) CRockboxContainer;
        iContainer->SetMopParent(this);
        iContainer->ConstructL(ApplicationRect());
        AddToStackL(iContainer);
        s60_debug_print("rockbox: window created\n");

        /* side volume keys and headset buttons */
        TRAPD(err,
            iRemConSelector = CRemConInterfaceSelector::NewL();
            iRemConTarget = CRemConCoreApiTarget::NewL(*iRemConSelector, *this);
            iRemConSelector->OpenTargetL();
        );
        if (err != KErrNone)
            s60_debug_print("rockbox: RemCon not available\n");

        /* keep the backlight awake while Rockbox asks for it */
        iKeepAwake = CPeriodic::NewL(CActive::EPriorityLow);
        iKeepAwake->Start(4000000, 4000000, TCallBack(KeepAwake, this));
        s60_debug_print("rockbox: starting the Rockbox thread\n");

        if (s60_rockbox_start() != 0)
        {
            s60_debug_print("rockbox: cannot start the Rockbox thread\n");
            User::Leave(KErrGeneral);
        }
        iRockboxRunning = ETrue;
        s60_debug_print("rockbox: AppUi::ConstructL done\n");
    }

    ~CRockboxAppUi()
    {
        delete iKeepAwake;
        delete iRemConSelector;   /* owns iRemConTarget */
        if (iContainer)
        {
            RemoveFromStack(iContainer);
            delete iContainer;
        }
        delete gRedrawSignal;
        gRedrawSignal = NULL;
        delete gExitSignal;
        gExitSignal = NULL;
        gFbLock.Close();
    }

private:
    void Signalled(TInt aId)
    {
        if (aId == KSignalRedraw)
        {
            if (iForeground)
                iContainer->Refresh();
        }
        else if (aId == KSignalExit)
        {
            s60_debug_print("rockbox: Rockbox exited, closing the app\n");
            iRockboxRunning = EFalse;
            Exit();
        }
    }

    void HandleCommandL(TInt aCommand)
    {
        if (aCommand == EEikCmdExit || aCommand == EAknSoftkeyExit)
            s60_debug_print("rockbox: exit requested by the system\n");
        switch (aCommand)
        {
        case EEikCmdExit:
        case EAknSoftkeyExit:
            /* let Rockbox save its settings and stop; it calls
             * s60_rockbox_exited() when done */
            if (iRockboxRunning)
                s60_rockbox_request_exit();
            else
                Exit();
            break;
        default:
            break;
        }
    }

    void HandleForegroundEventL(TBool aForeground)
    {
        s60_debug_print(aForeground ? "rockbox: foreground\n" : "rockbox: background\n");
        CAknAppUi::HandleForegroundEventL(aForeground);
        iForeground = aForeground;
        s60_focus_changed(aForeground ? 1 : 0);
        if (aForeground)
            iContainer->RefreshAll();
    }

    /* MRemConCoreApiTargetObserver */
    void MrccatoCommand(TRemConCoreApiOperationId aOperationId,
                        TRemConCoreApiButtonAction aButtonAct)
    {
        int key;
        switch (aOperationId)
        {
        case ERemConCoreApiVolumeUp:         key = S60_MEDIA_VOL_UP;     break;
        case ERemConCoreApiVolumeDown:       key = S60_MEDIA_VOL_DOWN;   break;
        case ERemConCoreApiPausePlayFunction:
        case ERemConCoreApiPlay:
        case ERemConCoreApiPause:            key = S60_MEDIA_PLAY_PAUSE; break;
        case ERemConCoreApiStop:             key = S60_MEDIA_STOP;       break;
        case ERemConCoreApiForward:          key = S60_MEDIA_NEXT;       break;
        case ERemConCoreApiBackward:         key = S60_MEDIA_PREV;       break;
        default:                             return;
        }

        switch (aButtonAct)
        {
        case ERemConCoreApiButtonPress:
            s60_media_key(key, 1);
            break;
        case ERemConCoreApiButtonRelease:
            s60_media_key(key, 0);
            break;
        case ERemConCoreApiButtonClick:
        default:
            s60_media_key(key, 1);
            s60_media_key(key, 0);
            break;
        }
        /* TODO: send the matching *Response() so held volume keys keep
         * repeating on every phone; the 6790 seems not to need it. */
    }

    static TInt KeepAwake(TAny* aSelf)
    {
        CRockboxAppUi* self = static_cast<CRockboxAppUi*>(aSelf);
        if (gBacklightOn && self->iForeground)
            User::ResetInactivityTime();
        return 1; /* keep the timer running */
    }

    CRockboxContainer*        iContainer;
    CRemConInterfaceSelector* iRemConSelector;
    CRemConCoreApiTarget*     iRemConTarget;
    CPeriodic*                iKeepAwake;
    TBool                     iForeground;
    TBool                     iRockboxRunning;
};

/* ---- document and application ----------------------------------------- */

class CRockboxDocument : public CAknDocument
{
public:
    CRockboxDocument(CEikApplication& aApp) : CAknDocument(aApp) {}
    CEikAppUi* CreateAppUiL() { return new (ELeave) CRockboxAppUi; }
};

class CRockboxApplication : public CAknApplication
{
    TUid AppDllUid() const { return KUidRockbox; }
    CApaDocument* CreateDocumentL() { return new (ELeave) CRockboxDocument(*this); }
};

LOCAL_C CApaApplication* NewApplication()
{
    return new CRockboxApplication;
}

GLDEF_C TInt E32Main()
{
    s60_debug_print("rockbox: ------ E32Main\n");
    return EikStart::RunApplication(NewApplication);
}
