//=============================================================================
//
// Adventure Game Studio (AGS)
//
// Copyright (C) 1999-2011 Chris Jones and 2011-2026 various contributors
// The full list of copyright holders can be found in the Copyright.txt
// file, which is part of this source code distribution.
//
// The AGS source code is provided under the Artistic License 2.0.
// A copy of this license can be found in the file License.txt and at
// https://opensource.org/license/artistic-2-0/
//
//=============================================================================
#include "windialog.h"

#if AGS_PLATFORM_OS_WINDOWS

#include "debug/assert.h"

namespace AGS
{
namespace Engine
{

WinDialog::~WinDialog()
{
    if (_hwnd)
        DestroyWindow(_hwnd);
}

INT_PTR WinDialog::ShowModal(WinDialog *dialog, HWND parent_hwnd)
{
    assert(dialog->_hwnd == NULL);
    if (dialog->_hwnd != nullptr)
        return FALSE;
    return DialogBoxParamW(GetModuleHandleW(nullptr), (LPCWSTR)dialog->GetTemplateID(), parent_hwnd,
                           (DLGPROC)WinDialog::DialogProc, (LONG_PTR)dialog);
}

// Loads and locks a dialog template resource
DLGTEMPLATE *DoLockDlgRes(HINSTANCE hinstance, LPCWSTR resource_name)
{
    HRSRC hrsrc = FindResourceW(nullptr, resource_name, reinterpret_cast<LPCWSTR>(RT_DIALOG));
    HGLOBAL hglb = LoadResource(hinstance, hrsrc);
    return (DLGTEMPLATE *)LockResource(hglb);
}

void WinDialog::CreateModeless(HWND parent_hwnd)
{
    assert(_hwnd == NULL);
    if (_hwnd != nullptr)
        return;

    HINSTANCE hinst = GetModuleHandleW(nullptr);
    DLGTEMPLATE *dialog_template =
        DoLockDlgRes(hinst, reinterpret_cast<LPCWSTR>(static_cast<ULONG_PTR>(GetTemplateID())));
    CreateDialogIndirectParamW(hinst, dialog_template, parent_hwnd, WinDialog::DialogProc,
                               reinterpret_cast<LONG_PTR>(this));
}

void WinDialog::Show(HWND insert_after, const Rect &pos)
{
    ShowWindow(_hwnd, SW_SHOW);
    SetWindowPos(_hwnd, insert_after, pos.Left, pos.Top, 0, 0, SWP_NOSIZE);
}

void WinDialog::Hide()
{
    ShowWindow(_hwnd, SW_HIDE);
}

INT_PTR CALLBACK WinDialog::DialogProc(HWND dialog_hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
    WinDialog *dlg;
    switch (msg)
    {
    case WM_INITDIALOG:
        // Bind a dialog object pointer to HWND (we assume it was passed as lparam)
        assert(lparam != NULL);
        SetWindowLongPtrW(dialog_hwnd, GWLP_USERDATA, lparam);
        if (lparam != NULL)
        {
            dlg = reinterpret_cast<WinDialog *>(lparam);
            dlg->_hwnd = dialog_hwnd;
            return dlg->OnDialogEvent(msg, wparam, lparam);
        }
        return FALSE;
    default:
        // Retrieve a bound dialog object from HWND and call OnDialogEvent()
        dlg = reinterpret_cast<WinDialog *>(GetWindowLongPtrW(dialog_hwnd, GWLP_USERDATA));
        if (dlg)
            return dlg->OnDialogEvent(msg, wparam, lparam);
        return FALSE;
    }
}

INT_PTR WinDialog::OnDialogEvent(UINT msg, WPARAM wparam, LPARAM /*lparam*/)
{
    switch (msg)
    {
    case WM_INITDIALOG: return OnInitDialog();
    case WM_DESTROY: return OnDestroyDialog();
    case WM_COMMAND:
        if (HIWORD(wparam) == CBN_SELCHANGE)
            return OnListSelection(LOWORD(wparam));
        return OnCommand(LOWORD(wparam));
    default: return FALSE;
    }
}

} // namespace Engine
} // namespace AGS

#endif // AGS_PLATFORM_OS_WINDOWS
