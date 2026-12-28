/*
 * LegacyClonk
 *
 * Copyright (c) RedWolf Design
 * Copyright (c) 2005, Günther
 * Copyright (c) 2017-2026, The LegacyClonk Team and contributors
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

#include "StdApp.h"
#include "StdSync.h"
#include "spdlog/common.h"

#include <array>
#include <string>

#include <poll.h>
#include <sys/time.h>
#include <unistd.h>

#include "C4Log.h"

CStdApp::CStdApp()
	: mainThread{std::this_thread::get_id()}
{
}

CStdApp::~CStdApp()
{
}

void CStdApp::Init(const int argc, char **const argv)
{
	// On Android, the app is loaded in another thread than the one that runs the game
	mainThread = std::this_thread::get_id();

	setlocale(LC_ALL, "");
	setlocale(LC_NUMERIC, "C");

	this->argc = argc;
	this->argv = argv;

	static char dir[PATH_MAX];
	SCopy(argv[0], dir);

#ifndef USE_SDL_MAINLOOP
	if (dir[0] != '/')
	{
		SInsert(dir, "/");
		SInsert(dir, GetWorkingDirectory());
	}
#endif

	Location = dir;

	// Build command line.
	static std::string s("\"");
	for (int i = 1; i < argc; ++i)
	{
		s.append(argv[i]);
		s.append("\" \"");
	}
	s.append("\"");
	szCmdLine = s.c_str();

#if defined(USE_SDL_MAINLOOP)
	SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
	SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");
	// Tilting the device is not a game controller
	SDL_SetHint(SDL_HINT_ACCELEROMETER_AS_JOYSTICK, "0");
	// The strip for the way to the home screen gets less visible, and needs two swipes
	SDL_SetHint(SDL_HINT_IOS_HIDE_HOME_INDICATOR, "2");
	try
	{
		sdlVideoSubSys.emplace(SDL_INIT_VIDEO);
	}
	catch (const std::runtime_error &)
	{
		throw StartupException{"Error initializing SDL."};
	}
#endif

	if (pipe(Pipe) != 0)
	{
		throw StartupException{"Error creating Pipe"};
	}

	DoInit();
}

bool CStdApp::InitTimer()
{
	gettimeofday(&LastExecute, nullptr);
	return true;
}

void CStdApp::Clear()
{
	close(Pipe[0]);
	close(Pipe[1]);

#ifdef USE_SDL_MAINLOOP
	sdlVideoSubSys.reset();
	SDL_Quit();
#endif
}

void CStdApp::Quit()
{
	fQuitMsgReceived = true;
}

void CStdApp::Execute()
{
	const time_t seconds{LastExecute.tv_sec};
	timeval tv;
	gettimeofday(&tv, nullptr);

	if (DoNotDelay)
	{
		DoNotDelay = false;
		LastExecute = tv;
	}
	else if (LastExecute.tv_sec < tv.tv_sec - 2)
	{
		LastExecute = tv;
	}
	else
	{
		LastExecute.tv_usec += Delay;
		if (LastExecute.tv_usec > 1000000)
		{
			++LastExecute.tv_sec;
			LastExecute.tv_usec -= 1000000;
		}
	}

	// This will make the FPS look "prettier" in some situations
	// But who cares...
	if (seconds != LastExecute.tv_sec)
	{
		pWindow->Sec1Timer();
	}
}

void CStdApp::NextTick(bool)
{
	DoNotDelay = true;
}

void CStdApp::Run()
{
	while (HandleMessage(StdSync::Infinite, true) != HR_Failure)
	{
	}
}

void CStdApp::ResetTimer(const unsigned int d)
{
	Delay = d * 1000;
}

C4AppHandleResult CStdApp::HandleMessage(const unsigned int timeout, const bool checkTimer)
{
	// quit check for nested HandleMessage-calls
	if (fQuitMsgReceived) return HR_Failure;

	bool doExecute{checkTimer};

	timeval tv;
	if (DoNotDelay)
	{
		tv = {0, 0};
	}
	else if (checkTimer)
	{
		gettimeofday(&tv, nullptr);
		tv.tv_usec = LastExecute.tv_usec - tv.tv_usec + Delay - 1000000 * (tv.tv_sec - LastExecute.tv_sec);

		// Check if the given timeout comes first
		// (don't call Execute then, because it assumes it has been called because of a timer event!)
		if (timeout != StdSync::Infinite && timeout * 1000 < tv.tv_usec)
		{
			tv.tv_usec = timeout * 1000;
			doExecute = false;
		}

		if (tv.tv_usec < 0)
		{
			tv.tv_usec = 0;
		}
	}
	else
	{
		tv.tv_usec = timeout * 1000;
	}

	tv.tv_sec = 0;

#if defined(USE_SDL_MAINLOOP)
	SDL_Event event;
	while (SDL_PollEvent(&event))
	{
		HandleSDLEvent(event);
	}
#endif

	std::array<pollfd, 3> fds;
	fds.fill({.fd = -1, .events = POLLIN});

	fds[0].fd = Pipe[0];

#ifdef USE_CONSOLE
	fds[2].fd = STDIN_FILENO;
#endif

	switch (StdSync::Poll(fds, (checkTimer || timeout != StdSync::Infinite) ? tv.tv_usec / 1000 : StdSync::Infinite))
	{
	case -1:
		LogNTr(spdlog::level::err, "poll error: {}", std::strerror(errno));
		return HR_Failure;

	// timeout
	case 0:
		if (doExecute)
		{
			Execute();
			return HR_Timer;
		}

		return HR_Timeout;

	default:
		if (fds[0].revents & POLLIN)
		{
			OnPipeInput();
		}

#ifdef USE_CONSOLE
		if (fds[2].revents & POLLIN)
		{
			if (!ReadStdInCommand())
			{
				return HR_Failure;
			}
		}
#endif

		return HR_Message;
	}
}

bool CStdApp::SignalNetworkEvent()
{
	char c{1};
	write(Pipe[1], &c, 1);
	return true;
}

bool CStdApp::Copy(const std::string_view text, const bool clipboard)
{
#if defined(USE_SDL_MAINLOOP)
	return !SDL_SetClipboardText(std::string{text}.c_str());
#elif defined(USE_CONSOLE)
	return false;
#endif
}

std::string CStdApp::Paste(const bool clipboard)
{
#if defined(USE_SDL_MAINLOOP)
	char *const text{SDL_GetClipboardText()};
	if (text)
	{
		std::string ret{text};
		free(text);
		return ret;
	}
#endif
	return "";
}

bool CStdApp::IsClipboardFull(const bool clipboard)
{
#if defined(USE_SDL_MAINLOOP)
	return SDL_HasClipboardText() == SDL_TRUE;
#elif defined(USE_CONSOLE)
	return false;
#endif
}

void CStdApp::OnPipeInput()
{
	char c;
	read(Pipe[0], &c, 1);
	OnNetworkEvents();
}

bool CStdApp::ReadStdInCommand()
{
	// Surely not the most efficient way to do it, but we won't have to read much data anyway.
	char c;
	if (read(STDIN_FILENO, &c, 1) != 1)
	{
		return false;
	}

	if (c == '\n')
	{
		if (!CmdBuf.isNull())
		{
			OnCommand(CmdBuf.getData());
			CmdBuf.Clear();
		}
	}
	else if (C4Strings::IsPrint(c))
	{
		CmdBuf.AppendChar(c);
	}

	return true;
}

#if defined(USE_SDL_MAINLOOP)
void CStdApp::HandleSDLEvent(SDL_Event &event)
{
	switch (event.type)
	{
	case SDL_QUIT:
		Quit();
		return;

	case SDL_KEYDOWN:
	case SDL_KEYUP:
	{
		KeyMask = event.key.keysym.mod;
		break;
	}
	}

	if (pWindow)
	{
		pWindow->HandleMessage(event);
	}
}
#endif
