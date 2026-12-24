/***************************************************
 * Filename : ostype.h
 *			  All rights reserved.
 * Started  : 07-Dec-1998 by Herman Withaar
 *			: $Date: 2004/07/13 21:50:02 $	$Revision: 1.1.1.1 $
 * Purpose  :
 * Revision :
 *
 * To do    :
 *
 *********************************************************************
 * COPYRIGHT (c) 1994, 1995 by AT&T.			   All Rights Reserved.
 * COPYRIGHT (c) 1996, 2000 by Lucent Technologies.All Rights Reserved.
 *********************************************************************/
/*********************************************************************
 Log:   V:/dev3dev/wvutil/code/ostype.c_v
*********************************************************************/

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <tchar.h>

#include "debug.h"
#include "ostype.h"

OSVERSIONINFO	OSVersionInfo  = { sizeof(OSVERSIONINFO), 0 } ;
TCHAR			szOSType[128] ;
int 			nOSType ;

// Windows 95 retail, OEM     4.00.950	                         Build 950
// Windows 95 retail, SP1     4.00.950A
// Windows 95 retail, SR2     4.00.950B (4.00.1111)              Build 1111
// Windows 95 retail, SR2.1   4.00.950B (4.03.1212 - 4.03.1214)
// Windows 95 retail, SR2.5   4.00.950C (4.03.1214)
// Windows 98 retail, OEM     4.10.1998
// Windows 98 SE              4.10.2222A
// Windows Millenium          4.90.3000

int GetOSTypeEx(TCHAR *szOS, size_t cchOS)
{
	nOSType = OS_UNKNOWN ;
	memset(&OSVersionInfo, 0, sizeof(OSVersionInfo));
	OSVersionInfo.dwOSVersionInfoSize = sizeof(OSVERSIONINFO) ;

	typedef LONG (WINAPI *RtlGetVersionFn)(PRTL_OSVERSIONINFOW);
	bool gotVersion = false;
	DWORD major = 0, minor = 0, build = 0;
	HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
	if (ntdll)
	{
		RtlGetVersionFn rtlGetVersion = reinterpret_cast<RtlGetVersionFn>(
			GetProcAddress(ntdll, "RtlGetVersion"));
		RTL_OSVERSIONINFOW rtlInfo = {};
		rtlInfo.dwOSVersionInfoSize = sizeof(rtlInfo);
		if (rtlGetVersion && rtlGetVersion(&rtlInfo) == 0)
		{
			major = rtlInfo.dwMajorVersion;
			minor = rtlInfo.dwMinorVersion;
			build = rtlInfo.dwBuildNumber;
			OSVersionInfo.dwMajorVersion = major;
			OSVersionInfo.dwMinorVersion = minor;
			OSVersionInfo.dwBuildNumber = build;
			OSVersionInfo.dwPlatformId = rtlInfo.dwPlatformId;
			gotVersion = true;
		}
	}

	if (gotVersion)
	{
		if (major >= 10)
		{
			nOSType = OS_WINXP;
			_sntprintf_s(szOSType, _countof(szOSType), _TRUNCATE,
				TEXT("%s Version %lu.%02lu Build %lu"),
				build >= 22000 ? TEXT("Windows 11") : TEXT("Windows 10"),
				major, minor, build);
		}
		else if (major >= 6)
		{
			nOSType = OS_WINXP;
			_sntprintf_s(szOSType, _countof(szOSType), _TRUNCATE,
				TEXT("Windows NT %lu.%02lu Build %lu"), major, minor, build);
		}
		else if (major > 4)
		{
			if (minor > 0)
			{
				nOSType = OS_WINXP ;
				_sntprintf_s(szOSType, _countof(szOSType), _TRUNCATE,
					TEXT("WINXP Version %lu.%02lu Build %lu"), major, minor, build) ;
			}
			else
			{
				nOSType = OS_WIN2000 ;
				_sntprintf_s(szOSType, _countof(szOSType), _TRUNCATE,
					TEXT("WIN2000 Version %lu.%02lu Build %lu"), major, minor, build) ;
			}
		}
		else
		{
			nOSType = OS_WINNT ;
			_sntprintf_s(szOSType, _countof(szOSType), _TRUNCATE,
				TEXT("WINNT Version %lu.%02lu Build %lu"), major, minor, build) ;
		}
	}
	else
	{
		_sntprintf_s(szOSType, _countof(szOSType), _TRUNCATE, TEXT("Unknown OS!")) ;
		nOSType = OS_UNKNOWN ;
	}
	if (szOS && cchOS > 0)
	{
		_tcscpy_s(szOS, cchOS, szOSType) ;
	}
	OUTPUTDEBUGMSG((TEXT("OS Type %d String =  >%s<"), nOSType, szOSType)) ;

	return(nOSType) ;
}

int GetOSType(TCHAR *szOS)
{
	return GetOSTypeEx(szOS, szOS ? _countof(szOSType) : 0);
}
