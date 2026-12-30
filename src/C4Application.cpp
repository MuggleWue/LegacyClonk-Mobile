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

/* Main class to initialize configuration and execute the game */

#include "C4PerformanceMonitor.h"
#include <C4Application.h>
#include <C4Version.h>

#include <C4FullScreen.h>
#include <C4Language.h>
#include <C4Startup.h>
#include <C4Log.h>
#include <C4GamePadCon.h>
#include <C4GameLobby.h>
#include "C4Mobile.h"
#include "C4Toast.h"
#include "C4TouchGestures.h"
#include "StdGL.h"

#ifdef LC_PLATFORM_SAILFISH
#include "C4Sailfish.h"
#endif

#include <cassert>
#include <stdexcept>

constexpr unsigned int defaultGameTickDelay = 16;

C4Sec1TimerCallbackBase::C4Sec1TimerCallbackBase() : pNext(nullptr), iRefs(2)
{
	// register into engine callback stack
	Application.AddSec1Timer(this);
}

C4Application::C4Application() :
	UseStartupDialog(true),
	restartAtEnd(false), pGamePadControl(nullptr),
	iLastGameTick(0), iGameTickDelay(defaultGameTickDelay), iExtraGameTickDelay(0), DDraw(nullptr),
	AppState(C4AS_None) {}

C4Application::~C4Application()
{
	// clear gamepad
	delete pGamePadControl;
	LogSystem.CloseLog();
	// flush loggers
	spdlog::apply_all([](const auto &logger) { logger->flush(); });
}

void C4Application::DoInit()
{
	assert(AppState == C4AS_None);
	// Config overwrite by parameter
	StdStrBuf sConfigFilename;
	bool verbose{false};
	char szParameter[_MAX_PATH + 1];
	for (int32_t iPar = 0; SGetParameter(GetCommandLine(), iPar, szParameter, _MAX_PATH); iPar++)
	{
		if (SEqual2NoCase(szParameter, "/config:"))
		{
			sConfigFilename.Copy(szParameter + 8);
		}
		else if (!verbose && SEqualNoCase(szParameter, "/verbose"))
		{
			verbose = true;
		}
	}
	// Config check
	Config.Init();
	Config.Load(true, sConfigFilename.getData());
	Config.Save();
	// sometimes, the configuration can become corrupted due to loading errors or w/e
	// check this and reset defaults if necessary
	if (Config.IsCorrupted())
	{
		if (sConfigFilename)
		{
			// custom config corrupted: Fail
			throw StartupException{"Warning: Custom configuration corrupted - program abort!"};
		}
		else
		{
			// default config corrupted: Restore default
			spdlog::warn("Configuration corrupted - restoring default!");
			Config.Default();
			Config.Save();
			Config.Load();
		}
	}

	// Init C4Group
	C4Group_SetMaker(Config.General.Name);
	C4Group_SetTempPath(Config.General.TempPath);
	C4Group_SetSortList(C4CFN_FLS);

	// Open log
	LogSystem.OpenLog(verbose);
	C4PerformanceMonitor::LogDevice();
#ifndef USE_CONSOLE
	C4Mobile::SetActiveLogPath(GetLogFilePath());
	// While the event is added, because the system may suspend the app right afterwards
	SDL_AddEventWatch([](void *, SDL_Event *const event)
	{
		switch (event->type)
		{
		case SDL_APP_WILLENTERBACKGROUND:
			// iOS ends apps that draw in the background
			Application.Active = false;
#ifdef LC_PLATFORM_IOS
			// The system ends large apps in the background first. This is the last moment to use the graphics chip.
			if (pGL && Application.IsMainThread()) pGL->FreeMemory(false);
#endif
			break;
		case SDL_APP_DIDENTERBACKGROUND:
			spdlog::info(LogAppPaused);
			break;
		case SDL_APP_DIDENTERFOREGROUND:
			Application.Active = true;
			spdlog::info(LogAppResumed);
			break;
		}
		return 0;
	}, nullptr);
#endif

	// init system group
	if (!SystemGroup.Open(C4CFN_System))
	{
		// Error opening system group - no LogFatal, because it needs language table.
		// This will *not* use the FatalErrors stack, but this will cause the game
		// to instantly halt, anyway.
		throw StartupException{"Error opening system group file (System.c4g)!"};
	}

	// Language override by parameter
	const char *pLanguage;
	if ((pLanguage = SSearchNoCase(GetCommandLine(), "/Language:")))
		SCopyUntil(pLanguage, Config.General.LanguageEx, ' ', CFG_MaxString);

	// Init external language packs
	Languages.Init();
	// Load language string table
	if (!Languages.LoadLanguage(Config.General.LanguageEx))
		// No language table was loaded - bad luck...
		if (!ResStrTable)
			spdlog::warn("No language string table loaded!");

	// Init game loggers
	Game.InitLogger();

	// Parse command line
	Game.ParseCommandLine(GetCommandLine());

	C4ThreadPool::Global = std::make_shared<C4ThreadPool>(Config.General.ThreadPoolThreadCount, Config.General.ThreadPoolThreadCount);

	// Initialize curl
	CurlSystem.emplace();

	// activate
	Active = true;

	// Init carrier window
	if (!FullScreen.Init(this))
	{
		Clear(); return;
	}
	pWindow = &FullScreen;
#if defined(LC_PLATFORM_ANDROID) || defined(LC_PLATFORM_IOS) || defined(LC_PLATFORM_SAILFISH)
	// The window always covers the whole display
	C4Rect display;
	pWindow->GetSize(display);
	SetResolution(display.Wdt, display.Hgt);
#else
	pWindow->SetSize(static_cast<int32_t>(Config.Graphics.ResX * GetScale()), static_cast<int32_t>(Config.Graphics.ResY * GetScale()));
	SetDisplayMode(Config.Graphics.UseDisplayMode);
#endif

	// init timers (needs window)
	if (!InitTimer())
	{
		LogFatal(C4ResStrTableKey::IDS_ERR_TIMER);
		Clear(); throw StartupException{LogSystem.GetFatalErrorString()};
	}

	// Engine header message
	spdlog::info(C4ENGINEINFOLONG);
	spdlog::info("Version: " C4VERSION " " C4_OS);

	// Initialize OpenGL
	DDraw = DDrawInit(this, LogSystem, Config.Graphics.Engine);
	if (!DDraw) { LogFatal(C4ResStrTableKey::IDS_ERR_DDRAW); Clear(); throw StartupException{LogSystem.GetFatalErrorString()}; }

#ifndef USE_CONSOLE
	// The system may only know the final size and borders now that the window is there. Nothing has been drawn yet.
	FullScreen.FollowDisplay();
#endif

	// Initialize gamepad
	if (!pGamePadControl && Config.General.GamepadEnabled)
		pGamePadControl = new C4GamePadControl();

	AppState = C4AS_PreInit;
}

bool C4Application::PreInit()
{
	SetGameTickDelay(defaultGameTickDelay);

	if (!Game.PreInit()) return false;

	// startup dialog: Only use if no next mission has been provided
	bool fDoUseStartupDialog = UseStartupDialog && !*Game.ScenarioFilename;

	// init loader: default spec
	if (fDoUseStartupDialog)
	{
		if (!Game.GraphicsSystem.InitLoaderScreen(C4CFN_StartupBackgroundMain))
		{
			LogFatal(C4ResStrTableKey::IDS_PRC_ERRLOADER); return false;
		}
	}

	Game.SetInitProgress(fDoUseStartupDialog ? 10.0f : 1.0f);

#ifdef ENABLE_SOUND
	try
	{
		if (!AudioSystem)
		{
			AudioSystem.reset(C4AudioSystem::NewInstance(
				Config.Sound.MaxChannels,
				Config.Sound.PreferLinearResampling
			));
		}
	}
	catch (const std::runtime_error &e)
	{
		spdlog::error(e.what());
		Log(C4ResStrTableKey::IDS_PRC_NOAUDIO);
	}
#endif

	// Music
	MusicSystem.emplace();

	Game.SetInitProgress(fDoUseStartupDialog ? 20.0f : 2.0f);

	// Sound
	SoundSystem.emplace();

	// Toasts
	try
	{
		if (!ToastSystem)
		{
			ToastSystem = C4ToastSystem::NewInstance();
		}
	}
	catch (const std::runtime_error &e)
	{
		spdlog::warn("Failed to initialize toast system: {}", e.what());
	}

	Game.SetInitProgress(fDoUseStartupDialog ? 30.0f : 3.0f);

	AppState = fDoUseStartupDialog ? C4AS_Startup : C4AS_StartGame;

	return true;
}

void C4Application::Clear()
{
	Game.Clear();
	NextMission.Clear();
	// close system group (System.c4g)
	SystemGroup.Close();
	// Close timers
	sec1TimerCallbacks.clear();
	// Log
	if (ResStrTable) // Avoid (double and undefined) message on (second?) shutdown...
		Log(C4ResStrTableKey::IDS_PRC_DEINIT);
	// Clear external language packs and string table
	Languages.Clear();
	Languages.ClearLanguage();
	// gamepad clear
	delete pGamePadControl; pGamePadControl = nullptr;
	// music system clear
	SoundSystem.reset();
	MusicSystem.reset();
	AudioSystem.reset();
	ToastSystem.reset();
	// Clear direct draw (late, because it's needed for e.g. Log)
	delete DDraw; DDraw = nullptr;
	// Close window
	FullScreen.Clear();
	// The very final stuff
	CStdApp::Clear();
}

bool C4Application::OpenGame()
{
	return Game.Init();
}

void C4Application::Quit()
{
	// Clear definitions passed by frontend for this round
	Config.General.Definitions[0] = 0;
	// Save config if there was no loading error
	if (Config.fConfigLoaded) Config.Save();
	// quit app
	CStdApp::Quit();
	AppState = C4AS_Quit;
}

void C4Application::QuitGame()
{
	// reinit desired? Do restart
	if (UseStartupDialog || NextMission)
	{
		// backup last start params
		bool fWasNetworkActive = Game.NetworkActive;
		StdStrBuf password;
		if (fWasNetworkActive) password.Copy(Game.Network.GetPassword());
		// the rest isn't changed by Clear()
		decltype(Game.DefinitionFilenames) defs{Game.DefinitionFilenames};
		// stop game
		Game.Clear();
		Game.Default();
		AppState = C4AS_PreInit;
		// if a next mission is desired, set to start it
		if (NextMission)
		{
			SCopy(NextMission.getData(), Game.ScenarioFilename, _MAX_PATH);
			SReplaceChar(Game.ScenarioFilename, '\\', DirSep[0]); // make sure we are using forward slashes
			Game.fLobby = Game.NetworkActive = fWasNetworkActive;
			if (fWasNetworkActive) Game.Network.SetPassword(password.getData());
			Game.DefinitionFilenames = defs;
			Game.FixedDefinitions = true;
			Game.fObserve = false;
			NextMission.Clear();
		}
	}
	else
	{
		Quit();
	}
}

void C4Application::Execute()
{
	CStdApp::Execute();
#ifdef LC_PLATFORM_SAILFISH
	C4Sailfish::Execute(Game.IsRunning && !Game.IsPaused());
	// Nothing goes on in the background, unless others are waiting for this player
	while (C4Sailfish::IsInBackground() && !Game.NetworkActive && !fQuitMsgReceived)
	{
		SDL_Event event;
		if (SDL_WaitEventTimeout(&event, 100)) HandleSDLEvent(event);
		C4Sailfish::Execute(false);
	}
#endif
	// Recursive execution check
	static int32_t iRecursionCount = 0;
	++iRecursionCount;
	UpdateLayout();
	// Exec depending on game state
	switch (AppState)
	{
	case C4AS_Quit:
		// Do nothing, HandleMessage will return HR_Failure soon
		break;
	case C4AS_PreInit:
		if (!PreInit()) Quit();
		break;
	case C4AS_Startup:
		if (pWindow)
		{
			pWindow->SetProgress(100);
		}

#ifdef USE_CONSOLE
		// Console engines just stay in this state until aborted or new commands arrive on stdin
#else
		AppState = C4AS_Game;
		// if no scenario or direct join has been specified, get game startup parameters by startup dialog
		Game.Parameters.ScenarioTitle.CopyValidated(LoadResStr(C4ResStrTableKey::IDS_PRC_INITIALIZE));
		if (!C4Startup::Execute()) { Quit(); --iRecursionCount; return; }
		AppState = C4AS_StartGame;
#endif
		break;
	case C4AS_StartGame:
		// immediate progress to next state; OpenGame will enter HandleMessage-loops in startup and lobby!
		AppState = C4AS_Game;
		// first-time game initialization
		if (!OpenGame())
		{
			// set error flag (unless this was a lobby user abort)
			if (!C4GameLobby::UserAbort)
				Game.fQuitWithError = true;
			// no start: Regular QuitGame; this may reset the engine to startup mode if desired
			QuitGame();
		}
		break;
	case C4AS_Game:
	{
		uint32_t iThisGameTick = timeGetTime();
		// Game (do additional timing check)
		if (Game.IsRunning && iRecursionCount <= 1) if (Game.GameGo || !iExtraGameTickDelay || (iThisGameTick > iLastGameTick + iExtraGameTickDelay))
		{
			// Execute
			const C4PerformanceMonitor::Timer timer{C4PerformanceMonitor::Simulation};
			Game.Execute();
			// Save back time
			iLastGameTick = iThisGameTick;
		}
		// Graphics
		if (!Game.DoSkipFrame)
		{
			uint32_t iPreGfxTime = timeGetTime();
			FullScreen.Execute();
			// Automatic frame skip if graphics are slowing down the game (skip max. every 2nd frame)
			Game.DoSkipFrame = Game.Parameters.AutoFrameSkip && ((iPreGfxTime + iGameTickDelay) < timeGetTime());
		}
		else
			Game.DoSkipFrame = false;
		// Sound
		SoundSystem->Execute();
		// Gamepad
		if (pGamePadControl) pGamePadControl->Execute();
		break;
	}
	case C4AS_None:
		assert(!"Unhandled switch case");
	}

	--iRecursionCount;
}

void C4Application::OnNetworkEvents()
{
	InteractiveThread.ProcessEvents();
}

void C4Application::DoSec1Timers()
{
	for (auto it = sec1TimerCallbacks.begin(); it != sec1TimerCallbacks.end(); )
	{
		if ((*it)->IsReleased())
		{
			it = sec1TimerCallbacks.erase(it);
		}
		else
		{
			(*it++)->OnSec1Timer();
		}
	}
}

void C4Application::SetGameTickDelay(int iDelay)
{
	// Remember delay
	iGameTickDelay = iDelay;
	// Smaller than minimum refresh delay?
	if (iDelay < Config.Graphics.MaxRefreshDelay)
	{
		// Set critical timer
		ResetTimer(iDelay);
		// No additional breaking needed
		iExtraGameTickDelay = 0;
	}
	else
	{
		// Do some magic to get as near as possible to the requested delay
		int iGraphDelay = (std::max)(1, iDelay);
		iGraphDelay /= (iGraphDelay + Config.Graphics.MaxRefreshDelay - 1) / Config.Graphics.MaxRefreshDelay;
		// Set critical timer
		ResetTimer(iGraphDelay);
		// Slow down game tick
		iExtraGameTickDelay = iDelay - iGraphDelay / 2;
	}
}

void C4Application::UpdateLayout()
{
#ifndef USE_CONSOLE
	// Screens are built for one size. A dialog on top may still use the screen below it.
	if (!layoutChanged || !Game.pGUI || Game.pGUI->HasDialogAboveScreen()) return;
	if (C4Startup::IsOpen())
	{
		layoutChanged = !C4Startup::Get()->RebuildDialog();
	}
	else
	{
		Game.Network.RebuildLobby();
		layoutChanged = false;
	}
#endif
}

bool C4Application::SetResolution(int32_t iNewResX, int32_t iNewResY)
{
	const C4SafeInsets oldInsets{C4Mobile::GetSafeInsets()};
	const bool scaleChanged{C4Mobile::UpdateDisplayScale()};
	const auto scale = GetScale();
	C4Mobile::UpdateDisplay(scale);
	iNewResX = static_cast<int32_t>(ceilf(iNewResX / scale));
	iNewResY = static_cast<int32_t>(ceilf(iNewResY / scale));

	if (iNewResX != Config.Graphics.ResX || iNewResY != Config.Graphics.ResY || C4Mobile::GetSafeInsets() != oldInsets)
	{
#ifndef USE_CONSOLE
		// The fingers are somewhere else on the new screen
		TouchGestures.CancelAll();
#endif
		layoutChanged = AppState != C4AS_None;
		Config.Graphics.ResX = iNewResX;
		Config.Graphics.ResY = iNewResY;
		const C4SafeInsets &insets{C4Mobile::GetSafeInsets()};
		spdlog::info("Display: {} x {}, {} pixels per unit, borders {} {} {} {}", iNewResX, iNewResY, scale, insets.Left, insets.Top, insets.Right, insets.Bottom);

		// ask graphics system to change it
		if (lpDDraw) lpDDraw->OnResolutionChanged();
		// notify game, unless this is the first size of the display
		if (AppState != C4AS_None) Game.OnResolutionChanged();
	}
	// Letters are drawn for a certain number of pixels
	if (scaleChanged && lpDDraw) SetGameFont(Config.General.RXFontName, Config.General.RXFontSize);
	return true;
}

bool C4Application::SetGameFont(const char *szFontFace, int32_t iFontSize)
{
#ifndef USE_CONSOLE
	// safety
	if (!szFontFace || !*szFontFace || iFontSize < 1 || SLen(szFontFace) >= static_cast<int>(sizeof(Config.General.RXFontName))) return false;
	// first, check if the selected font can be created at all
	// check regular font only - there's no reason why the other fonts couldn't be created
	CStdFont TestFont;
	if (!Game.FontLoader.InitFont(TestFont, szFontFace, C4FontLoader::C4FT_Main, iFontSize, &Game.GraphicsResource.Files))
		return false;
	// OK; reinit all fonts
	StdStrBuf sOldFont; sOldFont.Copy(Config.General.RXFontName);
	int32_t iOldFontSize = Config.General.RXFontSize;
	SCopy(szFontFace, Config.General.RXFontName);
	Config.General.RXFontSize = iFontSize;
	if (!Game.GraphicsResource.InitFonts() || (C4Startup::Get() && !C4Startup::Get()->Graphics.InitFonts()))
	{
		// failed :o
		// shouldn't happen. Better restore config.
		SCopy(sOldFont.getData(), Config.General.RXFontName);
		Config.General.RXFontSize = iOldFontSize;
		return false;
	}
#endif
	// save changes
	return true;
}

void C4Application::AddSec1Timer(C4Sec1TimerCallbackBase *callback)
{
	sec1TimerCallbacks.emplace_back(callback);
}

void C4Application::OnCommand(const char *szCmd)
{
	// Find parameters
	const char *szPar = strchr(szCmd, ' ');
	while (szPar && *szPar == ' ') szPar++;

	if (SEqual(szCmd, "/quit"))
	{
		Quit();
		return;
	}

	switch (AppState)
	{
	case C4AS_Startup:
		// Open a new game
		if (SEqual2(szCmd, "/open "))
		{
			// Try to start the game with given parameters
			AppState = C4AS_Game;
			Game.ParseCommandLine(szPar);
			UseStartupDialog = true;
			if (!Game.Init())
				AppState = C4AS_Startup;
		}

		break;

	case C4AS_Game:
		// Clear running game
		if (SEqual(szCmd, "/close"))
		{
			Game.Clear();
			Game.Default();
			AppState = C4AS_PreInit;
			UseStartupDialog = true;
			return;
		}

		// Lobby commands
		if (Game.Network.isLobbyActive())
		{
			if (SEqual2(szCmd, "/start"))
			{
				// timeout given?
				int32_t iTimeout = Config.Lobby.CountdownTime;
				if (!Game.Network.isHost())
					Log(C4ResStrTableKey::IDS_MSG_CMD_HOSTONLY);
				else if (szPar && (!sscanf(szPar, "%d", &iTimeout) || iTimeout < 0))
					Log(C4ResStrTableKey::IDS_MSG_CMD_START_USAGE);
				else
					// start new countdown (aborts previous if necessary)
					Game.Network.StartLobbyCountdown(iTimeout);
				break;
			}
		}

		// Normal commands
		Game.MessageInput.ProcessInput(szCmd);
		break;

	case C4AS_None: case C4AS_PreInit: case C4AS_StartGame: case C4AS_Quit:
		assert(!"Unhandled switch case");
	}
}

void C4Application::SetNextMission(const char *szMissionFilename)
{
	// set next mission if any is desired
	if (szMissionFilename)
		NextMission.Copy(szMissionFilename);
	else
		NextMission.Clear();
}
