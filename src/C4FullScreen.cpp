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

/* Main class to execute the game fullscreen mode */

#include <C4FullScreen.h>

#include <C4Application.h>
#include <C4Viewport.h>
#include <C4Gui.h>
#include <C4Network2.h>
#include <C4GameDialogs.h>
#include <C4GamePadCon.h>
#include <C4Player.h>
#include <C4GameOverDlg.h>
#include "C4Mobile.h"
#include "C4SaveGameDlg.h"
#include "C4TextEncoding.h"
#include "C4TouchGestures.h"

#ifdef LC_PLATFORM_SAILFISH
#include "C4Sailfish.h"
#endif

#include <format>

#if defined(USE_SDL_MAINLOOP)
// SDL version

namespace
{
	void sdlToC4MCBtn(const SDL_MouseButtonEvent &e,
		int32_t &button)
	{
		static int lastLeftClick = 0, lastRightClick = 0;

		button = C4MC_Button_None;

		switch (e.button)
		{
		case SDL_BUTTON_LEFT:
			if (e.state == SDL_PRESSED)
				if (timeGetTime() - lastLeftClick < 400)
				{
					lastLeftClick = 0;
					button = C4MC_Button_LeftDouble;
				}
				else
				{
					lastLeftClick = timeGetTime();
					button = C4MC_Button_LeftDown;
				}
			else
				button = C4MC_Button_LeftUp;
			break;
		case SDL_BUTTON_RIGHT:
			if (e.state == SDL_PRESSED)
				if (timeGetTime() - lastRightClick < 400)
				{
					lastRightClick = 0;
					button = C4MC_Button_RightDouble;
				}
				else
				{
					lastRightClick = timeGetTime();
					button = C4MC_Button_RightDown;
				}
			else
				button = C4MC_Button_RightUp;
			break;
		case SDL_BUTTON_MIDDLE:
			if (e.state == SDL_PRESSED)
				button = C4MC_Button_MiddleDown;
			else
				button = C4MC_Button_MiddleUp;
			break;
		}
	}
}

#include "StdGL.h"

namespace
{
	// Events carry the time at which they happened. The game uses another clock.
	uint32_t GetEventTime(const uint32_t timestamp)
	{
		return timeGetTime() - (SDL_GetTicks() - timestamp);
	}

	int32_t mouseMotions{0}; // since the last touch

	void HandleFinger(const uint32_t type, const int64_t id, const float x, const float y, const uint32_t timestamp)
	{
		C4Mobile::SetTouchInput(true);
		mouseMotions = 0;
		const uint32_t time{GetEventTime(timestamp)};
		if (type == SDL_FINGERDOWN)
			TouchGestures.Down(id, x, y, time);
		else if (type == SDL_FINGERMOTION)
			TouchGestures.Move(id, x, y, time);
		else
			TouchGestures.Up(id, x, y, time);
	}

	// Whether the event of a mouse has been used up as a touch
	bool HandleMouseAsFinger(const SDL_Event &e, const float scale)
	{
		if (!C4Mobile::IsTouchSimulated())
		{
			// SDL reports a single motion when a window appears, also without a mouse
			constexpr int32_t MinMotions{3};
			if (e.type != SDL_MOUSEMOTION || ++mouseMotions >= MinMotions) C4Mobile::SetTouchInput(false);
			return false;
		}

		static bool pressed{false};
		const auto position = [scale](const int32_t value) { return value * scale / Application.GetScale(); };
		switch (e.type)
		{
		case SDL_MOUSEBUTTONDOWN:
			if (e.button.button != SDL_BUTTON_LEFT) return false;
			pressed = true;
			HandleFinger(SDL_FINGERDOWN, 0, position(e.button.x), position(e.button.y), e.button.timestamp);
			return true;
		case SDL_MOUSEBUTTONUP:
			if (e.button.button != SDL_BUTTON_LEFT) return false;
			pressed = false;
			HandleFinger(SDL_FINGERUP, 0, position(e.button.x), position(e.button.y), e.button.timestamp);
			return true;
		case SDL_MOUSEMOTION:
			if (pressed) HandleFinger(SDL_FINGERMOTION, 0, position(e.motion.x), position(e.motion.y), e.motion.timestamp);
			return true;
		default:
			return false;
		}
	}
}

void C4FullScreen::UpdateResolution()
{
	C4Rect size;
	GetSize(size);
	Application.SetResolution(size.Wdt, size.Hgt);
}

void C4FullScreen::FollowDisplay()
{
#ifdef LC_PLATFORM_IOS
	// The system only changes the window while it gets time to do so. The events stay in the queue.
	SDL_PumpEvents();
#endif
	UpdateResolution();
}

void C4FullScreen::HandleMessage(SDL_Event &e)
{
	switch (e.type)
	{
	case SDL_TEXTINPUT:
	{
		CharIn(e.text.text);
		break;
	}
	case SDL_FINGERDOWN:
	case SDL_FINGERMOTION:
	case SDL_FINGERUP:
	{
#ifdef LC_PLATFORM_SAILFISH
		C4Sailfish::TurnFinger(e.tfinger);
#endif
		C4Rect size;
		GetSize(size);
		const float scale{Application.GetScale()};
		HandleFinger(e.type, e.tfinger.fingerId, e.tfinger.x * size.Wdt / scale, e.tfinger.y * size.Hgt / scale, e.tfinger.timestamp);
		break;
	}
	case SDL_KEYDOWN:
	{
		// Back button or gesture of the system
		if (e.key.keysym.scancode == SDL_SCANCODE_AC_BACK)
		{
			if (!e.key.repeat && !TouchGestures.Back())
				Game.DoKeyboardInput(SDL_SCANCODE_ESCAPE, KEYEV_Down, false, false, false, false, nullptr);
			break;
		}
		Game.DoKeyboardInput(e.key.keysym.scancode, KEYEV_Down,
			Application.IsAltDown(),
			Application.IsControlDown(),
			Application.IsShiftDown(),
			false, nullptr);
		break;
	}
	case SDL_KEYUP:
		Game.DoKeyboardInput(e.key.keysym.scancode, KEYEV_Up,
			Application.IsAltDown(),
			Application.IsControlDown(),
			Application.IsShiftDown(), false, nullptr);
		break;
	case SDL_MOUSEMOTION:
	{
#ifdef LC_PLATFORM_SAILFISH
		C4Sailfish::TurnMousePosition(e.motion.x, e.motion.y);
#endif
		if (e.motion.which == SDL_TOUCH_MOUSEID || HandleMouseAsFinger(e, GetInputScale())) break;
		const auto scale = GetInputScale();
		Game.GraphicsSystem.MouseMove(C4MC_Button_None, e.motion.x * scale, e.motion.y * scale, Application.GetModifiers(), nullptr);
		break;
	}
	case SDL_MOUSEWHEEL:
	{
		const auto scale = GetInputScale();
		int x, y;
		SDL_GetMouseState(&x, &y);
#ifdef LC_PLATFORM_SAILFISH
		C4Sailfish::TurnMousePosition(x, y);
#endif
		Game.GraphicsSystem.MouseMove(C4MC_Button_Wheel, x * scale, y * scale, (e.wheel.y * 60) << 16, nullptr);
		break;
	}
	case SDL_MOUSEBUTTONUP:
	case SDL_MOUSEBUTTONDOWN:
	{
#ifdef LC_PLATFORM_SAILFISH
		C4Sailfish::TurnMousePosition(e.button.x, e.button.y);
#endif
		if (e.button.which == SDL_TOUCH_MOUSEID || HandleMouseAsFinger(e, GetInputScale())) break;
		const auto scale = GetInputScale();
		int32_t button;
		sdlToC4MCBtn(e.button, button);
		Game.GraphicsSystem.MouseMove(button, e.button.x * scale, e.button.y * scale, Application.GetModifiers(), nullptr);
		break;
	}
	case SDL_APP_DIDENTERFOREGROUND:
		Game.PerformanceMonitor.OnReturn();
		break;
	case SDL_APP_LOWMEMORY:
		if (pGL && Application.Active) pGL->FreeMemory(true);
		break;
	case SDL_USEREVENT:
		if (e.user.code == C4Mobile::DisplayChanged) UpdateResolution();
		break;
	case SDL_JOYAXISMOTION:
	case SDL_JOYHATMOTION:
	case SDL_JOYBALLMOTION:
	case SDL_JOYBUTTONDOWN:
	case SDL_JOYBUTTONUP:
		Application.pGamePadControl->FeedEvent(e);
		break;
	case SDL_WINDOWEVENT:
		switch (e.window.event)
		{
		case SDL_WINDOWEVENT_RESIZED:
			UpdateResolution();
			break;
		case SDL_WINDOWEVENT_MINIMIZED:
		case SDL_WINDOWEVENT_HIDDEN:
			Application.Active = false;
			break;
		case SDL_WINDOWEVENT_SHOWN:
		case SDL_WINDOWEVENT_EXPOSED:
			Application.Active = true;
		}
		break;
	}
}

#endif // USE_SDL_MAINLOOP

void C4FullScreen::CharIn(const char *c)
{
	if (Game.pGUI)
	{
		Game.pGUI->CharIn(TextEncodingConverter.SystemToClonk(c).c_str());
	}
}

C4FullScreen::C4FullScreen()
{
	pMenu = nullptr;
}

C4FullScreen::~C4FullScreen()
{
	delete pMenu;
}

bool C4FullScreen::Init(CStdApp *const app)
{
	return CStdWindow::Init(app, STD_PRODUCT);
}

void C4FullScreen::Close()
{
	if (Game.IsRunning)
		ShowAbortDlg();
	else
		Application.Quit();
}

void C4FullScreen::Execute()
{
	// Execute menu
	if (pMenu) pMenu->Execute();
	TouchGestures.Execute();
	// Draw
	Game.GraphicsSystem.Execute();
}

bool C4FullScreen::ViewportCheck()
{
	int iPlrNum; C4Player *pPlr;
	// Not active
	if (!Active) return false;
	// Determine film mode
	bool fFilm = (Game.C4S.Head.Replay && Game.C4S.Head.Film);
	// Check viewports
	switch (Game.GraphicsSystem.GetViewportCount())
	{
	// No viewports: create no-owner viewport
	case 0:
		iPlrNum = NO_OWNER;
		// Film mode: create viewport for first player (instead of no-owner)
		if (fFilm)
			if ((pPlr = Game.Players.First))
				iPlrNum = pPlr->Number;
		// Create viewport
		Game.CreateViewport(iPlrNum, iPlrNum == NO_OWNER);
		// Non-film (observer mode)
		if (!fFilm)
		{
			// Activate mouse control
			Game.MouseControl.Init(iPlrNum);
			// Display message for how to open observer menu (this message will be cleared if any owned viewport opens)
			const std::string key{std::format("<c ffff00><{}></c>", Game.KeyboardInput.GetKeyCodeNameByKeyName("FullscreenMenuOpen", false))};
			Game.GraphicsSystem.FlashMessage(LoadResStr(C4ResStrTableKey::IDS_MSG_PRESSORPUSHANYGAMEPADBUTT, key).c_str());
		}
		break;
	// One viewport: do nothing
	case 1:
		break;
	// More than one viewport: remove all no-owner viewports
	default:
		Game.GraphicsSystem.CloseViewport(NO_OWNER, true);
		break;
	}
	// Look for no-owner viewport
	C4Viewport *pNoOwnerVp = Game.GraphicsSystem.GetViewport(NO_OWNER);
	// No no-owner viewport found
	if (!pNoOwnerVp)
	{
		// Close any open fullscreen menu
		CloseMenu();
	}
	// No-owner viewport present
	else
	{
		// movie mode: player present, and no valid viewport assigned?
		if (Game.C4S.Head.Replay && Game.C4S.Head.Film && (pPlr = Game.Players.First))
			// assign viewport to joined player
			pNoOwnerVp->Init(pPlr->Number, true);
	}
	// Done
	return true;
}

bool C4FullScreen::ShowSaveDlg()
{
	if (!Game.pGUI || C4SaveGameDlg::IsShown() || C4GameOverDlg::IsShown()) return false;
	if (!Game.CanQuickSave()) return false;
	return Game.pGUI->ShowRemoveDlg(new C4SaveGameDlg());
}

bool C4FullScreen::ShowAbortDlg()
{
	// no gui?
	if (!Game.pGUI) return false;
	// abort dialog already shown
	if (C4AbortGameDialog::IsShown()) return false;
	// not while game over dialog is open
	if (C4GameOverDlg::IsShown()) return false;
	// show abort dialog
	return Game.pGUI->ShowRemoveDlg(new C4AbortGameDialog());
}

bool C4FullScreen::ActivateMenuMain()
{
	// Not during game over dialog
	if (C4GameOverDlg::IsShown()) return false;
	// Close previous
	CloseMenu();
	// Open menu
	pMenu = new C4MainMenu();
	return pMenu->ActivateMain(NO_OWNER);
}

void C4FullScreen::CloseMenu()
{
	if (pMenu && pMenu->IsActive()) pMenu->Close(false);
	delete pMenu;
	pMenu = nullptr;
}

bool C4FullScreen::MenuKeyControl(uint8_t byCom)
{
	if (pMenu) return pMenu->KeyControl(byCom);
	return false;
}
