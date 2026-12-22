// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#define __LOG_CPP

#include <string.h>
#include <stdio.h>
#include <fstream>
#include <mutex>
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

namespace {
std::mutex g_logMutex;
FILE *g_logFile = nullptr;
char g_logFileBuf[8192];

void EnsureLogFileOpenLocked(bool truncate) {
    if (truncate && g_logFile) {
        fclose(g_logFile);
        g_logFile = nullptr;
    }
    if (!g_logFile) {
        g_logFile = fopen(logname, truncate ? "w" : "a");
        if (g_logFile) {
            setvbuf(g_logFile, g_logFileBuf, _IOFBF, sizeof(g_logFileBuf));
        }
    }
}
} // namespace

void InitLog (const char *logfile, bool append)
{
	std::lock_guard<std::mutex> lock(g_logMutex);
	if (logfile) {
		snprintf(logname, sizeof(logname), "%s", logfile);
	}
	EnsureLogFileOpenLocked(!append);
	if (g_logFile) {
		fprintf(g_logFile, "**** %s\n", logname);
		fflush(g_logFile);
	}
}

void SetLogOutFunc(LogOutFunc func)
{
	std::lock_guard<std::mutex> lock(g_logMutex);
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
	char localBuf[512];
	va_list ap_copy;
	va_copy(ap_copy, ap);
	vsnprintf(localBuf, sizeof(localBuf), format ? format : "", ap_copy);
	va_end(ap_copy);

#ifdef __ANDROID__
	__android_log_print(ANDROID_LOG_INFO, "Orbiter", "%010.3f: %s", td.SysT0, localBuf);
#endif

	LogOutFunc cb = nullptr;
	{
		std::lock_guard<std::mutex> lock(g_logMutex);
		snprintf(logs, sizeof(logs), "%s", localBuf);
		EnsureLogFileOpenLocked(false);
		if (g_logFile != NULL) {
			fprintf(g_logFile, "%010.3f: %s\n", td.SysT0, localBuf);
		}
		cb = logOut;
	}
	if (cb) {
		(*cb)(localBuf);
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
	// Safe "%s" prevents format-string vulnerability if logs contains '%'
	char copy[256];
	{
		std::lock_guard<std::mutex> lock(g_logMutex);
		snprintf(copy, sizeof(copy), "%s", logs);
	}
	LogOut("%s", copy);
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
	std::lock_guard<std::mutex> lock(g_logMutex);
	if (g_logFile) fflush(g_logFile);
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
{
	(void)func; (void)file; (void)line;
}

void LogOut_Obsolete (const char *func, const char *msg)
{
	LogOut ("---------------------------------------------------------------");
	LogOut (">>> WARNING: Obsolete API function used: %s", func ? func : "(null)");
	if (msg) LogOut ("%s", msg);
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
	vsnprintf(warnbuf, sizeof(warnbuf), msg ? msg : "", ap);
	va_end(ap);

#ifdef __ANDROID__
	__android_log_print(ANDROID_LOG_WARN, "Orbiter", "WARNING: %s [%s | %s | %d]",
		warnbuf, func ? func : "", file ? file : "", line);
#endif

	std::lock_guard<std::mutex> lock(g_logMutex);
	EnsureLogFileOpenLocked(false);
	if (g_logFile != NULL) {
		fputs ("--------------------------- WARNING: --------------------------\n>>> ", g_logFile);
		fputs (warnbuf, g_logFile);
		fprintf (g_logFile, "\n>>> [%s | %s | %d]\n", func ? func : "", file ? file : "", line);
		fputs ("---------------------------------------------------------------\n", g_logFile);
		fflush (g_logFile);
	}
}

void tracenew (char *fname, int line)
{
	(void)fname; (void)line;
}
