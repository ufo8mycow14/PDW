// filename:		helper_funcs.cpp
// Description:		Implementation  of commonly used functions in helper_funcs.h
// Author:			Andreas Verhoeven
// Last modified:	19 January 2004, 20:00
// Version:			1
// Comments:
//					<none>
// Notes:
//					<none>
// 
//	(c) copyright Andreas Verhoeven 2004
//	Do not modify, reproduce or use this file without my permission!
//
//

#include "headers\helper_funcs.h"
#include <windows.h>
#include <stdio.h>
#include "utils\debug.h"


void GetFileName(const char* filepath, char* buffer, int buffersize)
{
	if (!filepath || !buffer || buffersize <= 0) return;

	const char* slash1 = strrchr(filepath, '\\');
	const char* slash2 = strrchr(filepath, '/');
	const char* base = slash1 > slash2 ? (slash1 + 1) : (slash2 ? (slash2 + 1) : filepath);
	strncpy_s(buffer, static_cast<size_t>(buffersize), base, _TRUNCATE);
}
//--------------------------------------------------------------------------------------------

void GetFilePath(const char* filepath, char* buffer, int buffersize)
{
	if (!filepath || !buffer || buffersize <= 0) return;

	if ((filepath[0] != '\0' && filepath[1] == ':') || (filepath[0] == '\\' && filepath[1] == '\\'))
	{
		const char* slash = strrchr(filepath, '\\');
		if (!slash) slash = strrchr(filepath, '/');
		if (slash && slash > filepath)
		{
			const size_t len = static_cast<size_t>(slash - filepath);
			const size_t copyLen = len < static_cast<size_t>(buffersize - 1) ? len : static_cast<size_t>(buffersize - 1);
			memcpy(buffer, filepath, copyLen);
			buffer[copyLen] = '\0';
			return;
		}
	}
	buffer[0] = '\0';
}
//--------------------------------------------------------------------------------------------

void GetFileNameWithoutExtension(char* filepath)
{
	if (!filepath) return;

	const char* slash1 = strrchr(filepath, '\\');
	const char* slash2 = strrchr(filepath, '/');
	const char* base = slash1 > slash2 ? (slash1 + 1) : (slash2 ? (slash2 + 1) : filepath);
	const char* dot = strrchr(base, '.');
	const size_t len = (dot && dot > base) ? static_cast<size_t>(dot - base) : strlen(base);
	memmove(filepath, base, len);
	filepath[len] = '\0';
}

bool FileExists(const char* file)
{
	if (!file || !file[0]) return false;
	return GetFileAttributesA(file) != INVALID_FILE_ATTRIBUTES;
}
//--------------------------------------------------------------------------------------------

char* lowercase(char* str)
{
	if (!str) return 0;

	for (size_t i = 0; str[i] != '\0'; ++i)
		str[i] = static_cast<char>(tolower(static_cast<unsigned char>(str[i])));

	return str;
}


void ChangeFileExtension(char* filename, char* extension)
{
	char* temp = &filename[0];

	if (temp=strrchr(filename, '.')) *temp=0;
	strcat(filename, extension);
}

// Look in str for '.'.
// Return TRUE if found else FALSE.
BOOL Need_Ext(char *filename)
{
	unsigned int i=0;

	if (strstr(filename, ".") == 0) return (TRUE);

	if (strstr(filename, "\\") != 0)
	{
		i=strrchr(filename, '\\') - filename+1;

		while (i < strlen(filename))
		{
			if (filename[i] == '.') return(FALSE);
			i++;
		}
	}
	else if (strstr(filename, ".") != 0) return (FALSE);

	return(TRUE);
}

char *GetRightMostChars(char* string, char* right_string, int num)
{
	if (!string || !right_string) return right_string;
	if (num <= 0)
	{
		right_string[0] = '\0';
		return right_string;
	}
	const int length = static_cast<int>(strlen(string));
	const int count = num < length ? num : length;
	memcpy(right_string, string + (length - count), static_cast<size_t>(count));
	right_string[count] = '\0';
	return right_string;
}
