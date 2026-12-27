/*
 * LegacyClonk
 *
 * Copyright (c) 1998-2000, Matthes Bender (RedWolf Design)
 * Copyright (c) 2017-2024, The LegacyClonk Team and contributors
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 *
 * "Clonk" is a registered trademark of Matthes Bender, used with permission.
 * See accompanying file "TRADEMARK" for details.
 *
 * To redistribute this file separately, substitute the full license texts
 * for the above references.
 */

/* Main program entry point */

#include <C4Application.h>

#include <C4FullScreen.h>
#include <C4Log.h>

// debug memory management

C4Application Application;
C4FullScreen FullScreen;
C4Game Game;
C4Config Config;

#include <unistd.h>
#include <fcntl.h>
#include <signal.h>

#ifdef LC_PLATFORM_MOBILE
#include "C4Mobile.h"
#endif

#if defined(USE_SDL_MAINLOOP)
// The system starts the app on Android and iOS
#include <SDL_main.h>
#endif

#if !defined(__ANDROID__) || __ANDROID_API__ >= 33
#include <execinfo.h>
#define HAVE_EXECINFO_H
#endif

#ifdef __ANDROID__
// Of the system: they write the crash report that developers and the Play Store get
static struct sigaction systemHandlers[NSIG];
#endif

static void crash_handler(int signo)
{
	int logfd = STDERR_FILENO;
	for (;;)
	{
		// Print out the signal
		write(logfd, C4VERSION ": Caught signal ", sizeof(C4VERSION ": Caught signal ") - 1);
		switch (signo)
		{
		case SIGBUS:  write(logfd, "SIGBUS",  sizeof("SIGBUS")  - 1); break;
		case SIGILL:  write(logfd, "SIGILL",  sizeof("SIGILL")  - 1); break;
		case SIGSEGV: write(logfd, "SIGSEGV", sizeof("SIGSEGV") - 1); break;
		case SIGABRT: write(logfd, "SIGABRT", sizeof("SIGABRT") - 1); break;
		case SIGINT:  write(logfd, "SIGINT",  sizeof("SIGINT")  - 1); break;
		case SIGQUIT: write(logfd, "SIGQUIT", sizeof("SIGQUIT") - 1); break;
		case SIGFPE:  write(logfd, "SIGFPE",  sizeof("SIGFPE")  - 1); break;
		}
		write(logfd, "\n", sizeof("\n") - 1);
		if (logfd == STDERR_FILENO) logfd = GetLogFD();
		else break;
		if (logfd < 0) break;
	}
#ifdef HAVE_EXECINFO_H
	// Get the backtrace
	void *stack[100];
	int count = backtrace(stack, 100);
	// Print it out
	backtrace_symbols_fd(stack, count, STDERR_FILENO);
	// Also to the log file
	if (logfd >= 0)
		backtrace_symbols_fd(stack, count, logfd);
#endif

#ifdef __ANDROID__
	// The instruction that crashed runs again after this, so the report shows the right place
	sigaction(signo, &systemHandlers[signo], nullptr);
	if (signo == SIGABRT) raise(signo);
#else
	signal(signo, SIG_DFL);
	raise(signo);
#endif
}

// Nobody sees the output of an app. Without this, it would seem to crash.
static void ShowStartupError(const std::string &message)
{
	fprintf(stderr, "%s\n", message.c_str());
#if defined(LC_PLATFORM_ANDROID) || defined(LC_PLATFORM_IOS) || defined(LC_PLATFORM_SAILFISH)
	if (!message.empty())
	{
		SDL_LogCritical(SDL_LOG_CATEGORY_APPLICATION, "%s", message.c_str());
		SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, STD_PRODUCT, message.c_str(), nullptr);
	}
#endif
}

static void restart(char *argv[])
{
	// Close all file descriptors except stdin, stdout, stderr
	int open_max = sysconf(_SC_OPEN_MAX);
	for (int fd = 4; fd < open_max; fd++)
		fcntl(fd, F_SETFD, FD_CLOEXEC);
	// Execute the new engine
	execlp(argv[0], argv[0], static_cast<char *>(0));
}

int main(int argc, char *argv[])
{
	if (!geteuid())
	{
		printf("Do not run %s as root!\n", argc ? argv[0] : "this program");
		return C4XRV_Failure;
	}
	// Set up debugging facilities
#ifdef __ANDROID__
	for (const int signo : {SIGBUS, SIGILL, SIGSEGV, SIGABRT, SIGFPE})
	{
		struct sigaction action{};
		action.sa_handler = crash_handler;
		action.sa_flags = SA_ONSTACK;
		sigaction(signo, &action, &systemHandlers[signo]);
	}
#else
	signal(SIGBUS,  crash_handler);
	signal(SIGILL,  crash_handler);
	signal(SIGSEGV, crash_handler);
	signal(SIGABRT, crash_handler);
	signal(SIGINT,  crash_handler);
	signal(SIGQUIT, crash_handler);
	signal(SIGFPE,  crash_handler);
#endif
#ifndef USE_CONSOLE
	if (!C4Mobile::PrepareFolders())
	{
		ShowStartupError(C4Mobile::GetFolderError());
		return C4XRV_Failure;
	}
#endif

	// Init application
	try
	{
		Application.Init(argc, argv);
	}
	catch (const CStdApp::StartupException &e)
	{
		ShowStartupError(e.what());
		Application.Clear();

		return C4XRV_Failure;
	}

	// Execute application
	Application.Run();
	// Something was missing for the start menu
	if (const std::string error{Application.LogSystem.GetFatalErrorString()}; !error.empty()) ShowStartupError(error);
	// free app stuff
	Application.Clear();
	if (Application.restartAtEnd) restart(argv);
	// Return exit code
	return C4XRV_Completed;
}
