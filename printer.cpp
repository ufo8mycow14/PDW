//
// Printer.cpp
//

#include <windows.h>
#include <commctrl.h>
#include <mmsystem.h>
#include <stdio.h>
#include <commdlg.h>
#include <string.h>
#include <time.h>

#include "headers\resource.h"
#include "headers\PDW.h"
#include "headers\slicer.h"
#include "headers\toolbar.h"
#include "headers\gfx.h"
#include "headers\initapp.h"
#include "headers\sigind.h"
#include "headers\decode.h"
#include "headers\sound_in.h"
#include "headers\printer.h"

PRINTDLG printdlg; 
DOCINFO docinfo;
int printOK = 1;
HWND PrtCancel_hDlg = NULL;


// Print out buffer, 
// Seperate each line if '\n' is detected.
//
void PrintBuffer(LPSTR lpBuffer)
{
	TEXTMETRIC tm;
	LPSTR s;
	int i, copies;
	int prtX = 0;       // current X output location
	int prtY = 0;       // current Y output location

	/* initialize PRINTDLG struct */
	PrintInit(&printdlg, ghWnd);

	if (!PrintDlg(&printdlg))
	{
		if (printdlg.hDevMode) GlobalFree(printdlg.hDevMode);
		if (printdlg.hDevNames) GlobalFree(printdlg.hDevNames);
		return;
	}

	docinfo.cbSize = sizeof(DOCINFO);
	docinfo.lpszDocName = "Print...";
	docinfo.lpszOutput = NULL;
	docinfo.lpszDatatype = NULL;
	docinfo.fwType = 0;

	if (!printdlg.hDC || StartDoc(printdlg.hDC, &docinfo) <= 0)
	{
		if (printdlg.hDC) DeleteDC(printdlg.hDC);
		if (printdlg.hDevMode) GlobalFree(printdlg.hDevMode);
		if (printdlg.hDevNames) GlobalFree(printdlg.hDevNames);
		return;
	}

	/* get text metrics for printer */
	GetTextMetrics(printdlg.hDC, &tm);
	printOK = 1;
	SetAbortProc(printdlg.hDC, (ABORTPROC) AbortFunc);
	PrtCancel_hDlg = CreateDialog(ghInstance, "PrCancel", ghWnd, (DLGPROC) KillPrint);

	for (copies=0; copies<printdlg.nCopies && printOK; copies++)
	{
		if (StartPage(printdlg.hDC) <= 0) { printOK = 0; break; }
		prtX = 0;
		prtY = 0;
		i=0;
		s = lpBuffer;

		while ((*s) && (i < 15000) && printOK)
		{
			if (*s == '\n')
			{
				prtX = 0;
				prtY += tm.tmHeight + tm.tmExternalLeading;
				if (prtY + tm.tmHeight + tm.tmExternalLeading >
					GetDeviceCaps(printdlg.hDC, VERTRES))
				{
					if (EndPage(printdlg.hDC) <= 0 || StartPage(printdlg.hDC) <= 0)
					{
						printOK = 0;
						break;
					}
					prtY = 0;
				}
				s++;
				continue;
			}
			if (((*s != ' ') && ((*s < 0x21) || (*s > 0x7E))))
			{
				s++;
				continue;
			}

			if (!TextOut(printdlg.hDC, prtX, prtY,(LPSTR)s, 1))
			{
				printOK = 0;
				break;
			}

			prtX += tm.tmAveCharWidth + tm.tmExternalLeading;
			s++;
			i++;
		}
		if (printOK && EndPage(printdlg.hDC) <= 0) printOK = 0;
	}

	if (PrtCancel_hDlg)
	{
		DestroyWindow(PrtCancel_hDlg);
		PrtCancel_hDlg = NULL;
	}
	if (printOK) EndDoc(printdlg.hDC);
	else AbortDoc(printdlg.hDC);
	DeleteDC(printdlg.hDC);
	if (printdlg.hDevMode) GlobalFree(printdlg.hDevMode);
	if (printdlg.hDevNames) GlobalFree(printdlg.hDevNames);
}


/* Initialize PRINTDLG structure. */
void PrintInit(PRINTDLG *dialog, HWND hwnd)
{
	dialog->lStructSize = sizeof(PRINTDLG);
	dialog->hwndOwner = hwnd;
	dialog->hDevMode = NULL;
	dialog->hDevNames = NULL;
	dialog->hDC = NULL;
	dialog->Flags = PD_RETURNDC | PD_NOSELECTION | PD_NOPAGENUMS | PD_HIDEPRINTTOFILE;
	dialog->nFromPage = 0;
	dialog->nToPage = 0;
	dialog->nMinPage = 0;
	dialog->nMaxPage = 0;
	dialog->nCopies = 1;
	dialog->hInstance = NULL;
	dialog->lCustData = 0;
	dialog->lpfnPrintHook = NULL;
	dialog->lpfnSetupHook = NULL;
	dialog->lpPrintTemplateName = NULL;
	dialog->lpSetupTemplateName = NULL;
	dialog->hPrintTemplate = NULL;
	dialog->hSetupTemplate = NULL;
}
 

/* Printer abort function. */
BOOL CALLBACK AbortFunc(HDC hdc, int err)
{
	MSG message;

	while (PeekMessage(&message, NULL, 0, 0, PM_REMOVE))
	{
		if (!IsDialogMessage(PrtCancel_hDlg, &message))
		{
			TranslateMessage(&message);
			DispatchMessage(&message);
		}
	}
	return printOK;
}

/* Let user kill print process. */
LRESULT CALLBACK KillPrint(HWND hdwnd, UINT message,
                           WPARAM wParam, LPARAM lParam)
{
	switch (message)
	{
		case WM_INITDIALOG:
			CenterWindow(hdwnd);
		break;

		case WM_COMMAND:
	
		switch (LOWORD(wParam))
		{
			case IDCANCEL:
				printOK = 0;
				DestroyWindow(PrtCancel_hDlg);
				PrtCancel_hDlg = NULL;
			return 1;
		}
		break;
	}
	return 0;
}
