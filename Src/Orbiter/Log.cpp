// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#define __LOG_CPP

#include <string.h>
#include <fstream>
#include "Log.h"
#include "Orbiter.h"
#include <unistd.h>
#include <stdarg.h>
#ifdef __ANDROID__
#include <android/log.h>
#endif
using namespace std;

extern char DBG_MSG[256];
extern TimeData td;

#ifdef __ANDROID__
char logname[256] = "Orbiter.log";
#else
char logname[256] = "/tmp/Orbiter.log";
#endif
char logs[256] = "";
bool finelog = false;

LogOutFunc logOut = 0;

void InitLog (const char *logfile, bool append)
{
	strcpy (logname, logfile);
	ofstream ofs (logname, append ? ios::app : ios::out);
	ofs << "**** " << logname << endl;
}

void SetLogOutFunc(LogOutFunc func)
{
	logOut = func;
}

void SetLogVerbosity (bool verbose)
{
	finelog = verbose;
}

void LogOut (const char *msg, ...)
{
	va_list ap;
	va_start (ap, msg);
	LogOutVA(msg, ap);
	va_end (ap);
}

void LogOutVA(const char *format, va_list ap)
{
	extern TimeData td;
	va_list ap_copy;
	va_copy(ap_copy, ap);
	vsnprintf(logs, sizeof(logs), format, ap_copy);
	va_end(ap_copy);

#ifdef __ANDROID__
	__android_log_print(ANDROID_LOG_INFO, "Orbiter", "%010.3f: %s", td.SysT0, logs);
#endif

	FILE *f = fopen(logname, "a");
	if (f != NULL) {
		fprintf(f, "%010.3f: %s\n", td.SysT0, logs);
		fclose(f);
	} else {
		fprintf(stderr, "LogOutVA: failed to open %s: %s\n", logname, logs);
	}
	if (logOut) {
		(*logOut)(logs);
	}
}

void LogOutFine (const char *msg, ...)
{
	if (finelog) {
		va_list ap;
		va_start (ap, msg);
		LogOutVA(msg, ap);
		va_end (ap);
	}
}

void LogOut ()
{
	LogOut (logs);
}

void LogOut_Error (const char *func, const char *file, int line, const char *msg, ...)
{
	va_list ap;
	va_start (ap, msg);
	LogOut_ErrorVA(func, file, line, msg, ap);
	va_end(ap);
}

void LogOut_Error_Start()
{
	LogOut("============================ ERROR: ===========================");
}

void LogOut_Error_End()
{
	LogOut("===============================================================");
}

void LogOut_Location(const char* func, const char* file, int line)
{
	LogOut("[%s | %s | %d]", func, file, line);

}

void LogOut_ErrorVA(const char *func, const char *file, int line, const char *msg, va_list ap)
{
	LogOut_Error_Start();
	LogOutVA(msg, ap);
	LogOut_Location(func, file, line);
	LogOut_Error_End();
}

void LogOut_LastError (const char *func, const char *file, int line)
{/*
	int err = GetLastError();
	LPTSTR errString = NULL;
	FormatMessage (FORMAT_MESSAGE_FROM_SYSTEM|FORMAT_MESSAGE_ALLOCATE_BUFFER|FORMAT_MESSAGE_IGNORE_INSERTS,NULL,err,MAKELANGID(LANG_NEUTRAL,SUBLANG_DEFAULT),(LPTSTR)&errString,0,NULL);
	LogOut_Error (func, file, line, errString);
	if (errString) LocalFree(errString);*/
}

void LogOut_Obsolete (const char *func, const char *msg)
{
	LogOut ("---------------------------------------------------------------");
	strcpy (logs, ">>> WARNING: Obsolete API function used: ");
	strcat (logs, func);
	LogOut ();
	if (msg) LogOut (msg);
	else {
		LogOut ("At least one active module is accessing an obsolete interface function.");
		LogOut ("Addons which rely on obsolete functions may not be compatible with");
		LogOut ("future versions of Orbiter.");
	}
	LogOut ("---------------------------------------------------------------");
}

void LogOut_Warning (const char *func, const char *file, int line, const char *msg, ...)
{
	va_list ap;
	char warnbuf[512];
	va_start (ap, msg);
	vsnprintf(warnbuf, sizeof(warnbuf), msg, ap);
	va_end(ap);

#ifdef __ANDROID__
	__android_log_print(ANDROID_LOG_WARN, "Orbiter", "WARNING: %s [%s | %s | %d]", warnbuf, func, file, line);
#endif

	FILE *f = fopen (logname, "a");
	if (f != NULL) {
		fputs ("--------------------------- WARNING: --------------------------\n>>> ", f);
		fputs (warnbuf, f);
		fprintf (f, "\n>>> [%s | %s | %d]\n", func, file, line);
		fputs ("---------------------------------------------------------------\n", f);
		fclose (f);
	}
}

void tracenew (char *fname, int line)
{
#define TESTALLOC 2
#if TESTALLOC == 1
	ofstream ofs("tracenew.txt", ios::app);
	sprintf (DBG_MSG, "T=%f, %s: %d", SimT, fname, line);
	ofs << DBG_MSG << endl;
	ofs.close();
#elif TESTALLOC == 2
	sprintf (DBG_MSG, "T=%f, %s: %d", td.SimT0, fname, line);
#else
	MessageBeep (-1);
#endif
}
