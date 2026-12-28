/*
 * LegacyClonk
 *
 * Copyright (c) 2026, The OpenClonk Team and contributors
 * Copyright (c) 2026, The LegacyClonk Team and contributors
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

/* Control by fingers: turns touches into the commands that keys send, and into menu input */

#include "C4TouchGestures.h"

#include "C4Application.h"
#include "C4ChatDlg.h"
#include "C4Config.h"
#include "C4FullScreen.h"
#include "C4Game.h"
#include "C4Gui.h"
#include "C4GuiDesign.h"
#include "C4Mobile.h"
#include "C4MouseControl.h"
#include "C4Object.h"
#include "C4ObjectCom.h"
#include "C4ObjectMenu.h"
#include "C4Player.h"
#include "C4Viewport.h"
#include "C4Wrappers.h"

#include <algorithm>
#include <cmath>

C4TouchGestures TouchGestures;

namespace
{
// Distances in density-independent points, times in milliseconds
constexpr float RestPt{12};
constexpr float StickRadiusPt{64};
constexpr float FlingPt{36};
constexpr float FlingRestPt{8};
constexpr float JumpRadiusPt{34};
constexpr float JumpMarginPt{76};
constexpr float JumpSlackPt{10};
constexpr float MovementMaxPt{400};
constexpr float MovementPart{0.38f};
constexpr float MovementTopPart{0.28f};

constexpr std::uint32_t TapMs{280};
constexpr std::uint32_t UseDelayMs{170};
constexpr std::uint32_t FlingMs{350};
constexpr std::uint32_t FlingRestMs{90};
constexpr std::uint32_t PairMs{160};
constexpr std::uint32_t DoubleTapMs{400};
constexpr std::uint32_t PeekDelayMs{480};
constexpr std::uint32_t DownTwiceMs{500};
// A Clonk needs some frames to turn round.
constexpr std::uint32_t TurnMs{110};
constexpr std::uint32_t PressMs{60};

float Points(const float points)
{
	return points * C4Mobile::GetDisplayScale() / Application.GetScale();
}

float Distance(const float x1, const float y1, const float x2, const float y2)
{
	return std::hypot(x2 - x1, y2 - y1);
}
}

C4TouchGestures::Finger *C4TouchGestures::FindFinger(const std::int64_t id)
{
	for (Finger &finger : fingers)
		if (finger.role != Role::None && finger.id == id) return &finger;
	return nullptr;
}

C4TouchGestures::Finger *C4TouchGestures::FindRole(const Role role)
{
	for (Finger &finger : fingers)
		if (finger.role == role) return &finger;
	return nullptr;
}

/* Player */

C4Player *C4TouchGestures::GetPlayer(C4Viewport **const viewport)
{
	if (!Game.IsRunning) return nullptr;
	C4Player *const player{Game.Players.GetLocalByIndex(0)};
	if (!player) return nullptr;
	C4Viewport *const found{Game.GraphicsSystem.GetViewport(player->Number)};
	if (!found) return nullptr;
	if (viewport) *viewport = found;
	return player;
}

std::int32_t C4TouchGestures::GetPointerPlayer()
{
	if (C4Mobile::IsTouchInput())
	{
		const C4Player *const player{Game.Players.GetLocalByIndex(0)};
		return player ? player->Number : NO_OWNER;
	}
	return Game.MouseControl.GetPlayer();
}

bool C4TouchGestures::IsTouchPlayer(const std::int32_t player)
{
	return C4Mobile::IsTouchInput() && ValidPlr(player) && GetPointerPlayer() == player;
}

bool C4TouchGestures::IsAutoStop()
{
	const C4Player *const player{GetPlayer()};
	return player && player->ControlStyle;
}

void C4TouchGestures::Send(const int com, const int data)
{
	C4Player *const player{GetPlayer()};
	if (!player) return;
	if (com == COM_Contents)
		Game.Input.Add(CID_PlrControl, new C4ControlPlayerControl(player->Number, com, data));
	else
		Game.LocalPlayerControl(player->Number, com);
}

void C4TouchGestures::Release(const int com)
{
	// Only this control style knows released keys.
	if (IsAutoStop()) Send(com + (COM_ReleaseFirst - COM_Left));
}

void C4TouchGestures::Tap(const int com, const std::uint32_t delay)
{
	if (delay)
		delayed.push_back({eventTime + delay, com});
	else
		Press(com);
	delayed.push_back({eventTime + delay + PressMs, com + (COM_ReleaseFirst - COM_Left)});
}

void C4TouchGestures::RunDelayed()
{
	const std::uint32_t now{static_cast<std::uint32_t>(timeGetTime())};
	while (!delayed.empty())
	{
		const auto next = std::min_element(delayed.begin(), delayed.end(), [](const auto &a, const auto &b) { return a.time < b.time; });
		if (static_cast<std::int32_t>(now - next->time) < 0) return;
		const int com{next->com};
		delayed.erase(next);
		if (!Inside<int>(com, COM_ReleaseFirst, COM_ReleaseLast) || IsAutoStop()) Send(com);
	}
}

bool C4TouchGestures::IsMenuOpen()
{
	if (FullScreen.pMenu && FullScreen.pMenu->IsActive()) return true;
	const C4Player *const player{GetPlayer()};
	if (!player) return false;
	return const_cast<C4Player *>(player)->Menu.IsActive() || (player->Cursor && player->Cursor->Menu && player->Cursor->Menu->IsActive());
}

bool C4TouchGestures::CloseMenu()
{
	if (FullScreen.pMenu && FullScreen.pMenu->IsActive())
	{
		FullScreen.CloseMenu();
		return true;
	}
	if (!IsMenuOpen()) return false;
	Send(COM_MenuClose);
	return true;
}

void C4TouchGestures::OpenPlayerMenu()
{
	if (GetPlayer())
		Send(COM_PlayerMenu);
	else if (Game.IsRunning && !CloseMenu())
		FullScreen.ActivateMenuMain();
}

static C4Viewport *GetFirstViewport()
{
	const auto &viewports = Game.GraphicsSystem.GetViewports();
	return viewports.empty() ? nullptr : viewports.front().get();
}

/* Events */

void C4TouchGestures::Down(const std::int64_t id, const float x, const float y, const std::uint32_t time)
{
	eventTime = time;
	if (Finger *const old{FindFinger(id)})
	{
		// The end of the last touch got lost.
		End(*old, true);
		*old = {};
	}
	Finger *const finger{FindRole(Role::None)};
	if (!finger) return;
	*finger = {};
	finger->role = Role::Finished;
	finger->id = id;
	finger->x = finger->startX = finger->travelX = x;
	finger->y = finger->startY = finger->travelY = y;
	finger->downTime = finger->travelTime = time;
	Start(*finger);
}

void C4TouchGestures::Move(const std::int64_t id, const float x, const float y, const std::uint32_t time)
{
	eventTime = time;
	Finger *const finger{FindFinger(id)};
	if (!finger) return;
	finger->x = x;
	finger->y = y;
	if (Distance(finger->startX, finger->startY, x, y) > Points(RestPt)) finger->moved = true;
	if (Distance(finger->travelX, finger->travelY, x, y) > Points(FlingRestPt))
	{
		finger->travelX = x;
		finger->travelY = y;
		finger->travelTime = time;
	}
	MoveFinger(*finger);
}

void C4TouchGestures::Up(const std::int64_t id, const float x, const float y, const std::uint32_t time)
{
	Move(id, x, y, time);
	Finger *const finger{FindFinger(id)};
	if (!finger) return;
	// A button may open a dialog that runs until it is closed. The finger must be free for it.
	Finger ended{*finger};
	*finger = {};
	if (ended.role == Role::Menu)
	{
		if (Finger *const second{FindRole(Role::MenuZoom)}) second->role = Role::Finished;
	}
	End(ended, false);
}

void C4TouchGestures::CancelAll()
{
	for (Finger &finger : fingers)
	{
		if (finger.role != Role::None) End(finger, true);
		finger = {};
	}
	delayed.clear();
	tappedItem = nullptr;
}

bool C4TouchGestures::Back()
{
	if (!Game.IsRunning) return false;
	if (Game.pGUI && Game.pGUI->IsExclusive()) return false;
	CancelAll();
	if (!CloseMenu()) OpenPlayerMenu();
	return true;
}

void C4TouchGestures::Start(Finger &finger)
{
	if (StartMenu(finger)) return;
	if (!Game.IsRunning) return;
	// A paused game continues when it is touched.
	if (Game.HaltCount && !Game.Network.isEnabled())
	{
		Game.TogglePause();
		return;
	}

	C4Viewport *viewport{nullptr};
	const C4Player *const player{GetPlayer(&viewport)};
	if (!viewport) viewport = GetFirstViewport();
	if (!viewport) return;

	// The third finger opens the menu.
	if (FindRole(Role::Pair))
	{
		if (!pairMoved)
		{
			EndPair(true);
			OpenPlayerMenu();
		}
		return;
	}

	if (StartRegion(finger, *viewport)) return;

	const C4Rect output{viewport->GetOutputRect()};
	float jumpX, jumpY, jumpRadius;
	// The finger on the jump button never pairs up, so walking and jumping can start at the same time.
	if (player && !player->Eliminated && !IsMenuOpen() && GetJumpButton(output, jumpX, jumpY, jumpRadius)
		&& Distance(finger.x, finger.y, jumpX, jumpY) <= jumpRadius + Points(JumpSlackPt))
	{
		finger.role = Role::Jump;
		Press(COM_Up);
		return;
	}
	// Two fingers that land together move the view.
	for (Finger &other : fingers)
	{
		if (&other == &finger || (other.role != Role::Movement && other.role != Role::Action)) continue;
		if (finger.downTime - other.downTime > PairMs || other.moved || other.digging || other.walking) continue;
		StartPair(other, finger);
		return;
	}
	if (IsMovementArea(output, finger.x, finger.y) && !FindRole(Role::Movement))
		finger.role = Role::Movement;
	else if (!FindRole(Role::Action))
		finger.role = Role::Action;
}

void C4TouchGestures::MoveFinger(Finger &finger)
{
	switch (finger.role)
	{
	case Role::Movement: MoveMovement(finger); break;
	case Role::Pair: MovePair(); break;
	case Role::Menu:
		MoveMenu(finger);
		ZoomMenu();
		break;
	case Role::MenuZoom: ZoomMenu(); break;
	case Role::Region:
		// Moving away does not trigger the element.
		if (finger.moved && !finger.digging && !IsAutoStop()) finger.role = Role::Finished;
		break;
	default: break;
	}
}

void C4TouchGestures::End(Finger &finger, const bool cancel)
{
	switch (finger.role)
	{
	case Role::Menu:
		EndMenu(finger, cancel);
		break;
	case Role::Jump:
		Release(COM_Up);
		break;
	case Role::Region:
		if (finger.digging)
			Release(finger.com);
		else if (!cancel && !finger.moved)
		{
			if (finger.com == COM_Chat) C4ChatDlg::ShowChat();
			else if (finger.com == COM_PlayerMenu) OpenPlayerMenu();
			else Send(finger.com, finger.data);
		}
		break;
	case Role::Movement:
		if (Finger *const action{FindRole(Role::Action)}; finger.walking && action && action->digging && IsAutoStop())
		{
			// The Clonk goes on digging towards the other finger.
			finger.role = Role::Finished;
			DigTowards(*action);
		}
		else if (finger.walking)
			StopMovement();
		else if (!cancel && !finger.moved && eventTime - finger.downTime <= TapMs && !CloseMenu())
			Interact();
		break;
	case Role::Action:
		if (finger.digging)
		{
			if (IsAutoStop())
			{
				Release(COM_Dig);
				if (const Finger *const stick{FindRole(Role::Movement)}; !stick || !stick->walking) SetDirections({});
			}
			else if (C4Player *const player{GetPlayer()}; player && player->Cursor && player->Cursor->GetProcedure() == DFA_DIG)
				Send(COM_Down);
		}
		else if (cancel)
			break;
		else if (finger.moved)
		{
			if (MayFling(finger, eventTime) && Distance(finger.startX, finger.startY, finger.x, finger.y) >= Points(FlingPt) && !IsMenuOpen())
				Fling(finger);
		}
		else if (!CloseMenu())
			Use();
		break;
	case Role::Pair:
		EndPair(cancel);
		break;
	default:
		break;
	}
}

void C4TouchGestures::Execute()
{
	if (!C4Mobile::IsTouchInput()) return;
	eventTime = std::max<std::uint32_t>(eventTime, timeGetTime());
	RunDelayed();
	for (Finger &finger : fingers)
	{
		const std::uint32_t held{eventTime - finger.downTime};
		if (finger.role == Role::Action && !finger.digging && !MayFling(finger, eventTime))
		{
			if (IsMenuOpen() || !GetPlayer())
				finger.role = Role::Finished;
			else
			{
				finger.digging = true;
				Press(COM_Dig);
			}
		}
		else if (finger.role == Role::Action && finger.digging)
			DigTowards(finger);
		else if (finger.role == Role::Menu && finger.menu == MenuState::Pressed && !finger.moved && held >= PeekDelayMs)
		{
			finger.menu = MenuState::ContextClick;
			MenuPointer(finger, C4MC_Button_RightDown);
			MenuPointer(finger, C4MC_Button_RightUp);
		}
	}
}

/* Elements of the player's display */

bool C4TouchGestures::StartRegion(Finger &finger, C4Viewport &viewport)
{
	const C4Rect output{viewport.GetOutputRect()};
	const C4Region *const region{viewport.Regions.Find(static_cast<int>(finger.x) - output.x, static_cast<int>(finger.y) - output.y)};
	if (!region || !region->Com) return false;
	finger.role = Role::Region;
	finger.com = region->Com;
	finger.data = region->Data;
	// Plain commands can be held, like keys.
	if (IsAutoStop() && Inside<int>(finger.com, COM_Left, COM_Special2))
	{
		finger.digging = true;
		Send(finger.com, finger.data);
	}
	return true;
}

bool C4TouchGestures::GetJumpButton(const C4Rect &output, float &x, float &y, float &radius) const
{
	if (!Config.Controls.TouchButtons) return false;
	const C4SafeInsets &safe{C4Mobile::GetSafeInsets()};
	radius = Points(JumpRadiusPt);
	const float margin{Points(JumpMarginPt)};
	x = Config.Controls.TouchMirrored ? output.x + margin + safe.Left : output.x + output.Wdt - margin - safe.Right;
	y = output.y + output.Hgt - margin - safe.Bottom;
	return true;
}

/* Movement side */

bool C4TouchGestures::IsMovementArea(const C4Rect &output, const float x, const float y) const
{
	if (y < output.y + output.Hgt * MovementTopPart) return false;
	const float width{std::min(output.Wdt * MovementPart, Points(MovementMaxPt))};
	return Config.Controls.TouchMirrored ? x >= output.x + output.Wdt - width : x < output.x + width;
}

void C4TouchGestures::SetDirections(const std::array<bool, DirectionCount> &wanted)
{
	static constexpr std::array<int, DirectionCount> Coms{COM_Left, COM_Right, COM_Up, COM_Down};
	// Digging ends as soon as no direction is held.
	const Finger *const action{FindRole(Role::Action)};
	const C4Player *const player{GetPlayer()};
	const bool digging{action && action->digging && IsAutoStop() && player && player->Cursor && player->Cursor->GetProcedure() == DFA_DIG};
	const bool turning{(directions[Left] && wanted[Right]) || (directions[Right] && wanted[Left]) || (directions[Upward] && wanted[Downward]) || (directions[Downward] && wanted[Upward])};
	const auto letGo = [&]
	{
		for (std::size_t i{0}; i < DirectionCount; ++i)
			if (directions[i] && !wanted[i]) Release(Coms[i]);
	};
	// First let go, so turning round never holds both directions.
	if (!digging || turning) letGo();
	for (std::size_t i{0}; i < DirectionCount; ++i)
	{
		if (directions[i] || !wanted[i]) continue;
		if (i == Downward)
		{
			// Pulling the stick down twice lets go or grabs, like pressing the key twice.
			const bool twice{lastDownTime && eventTime - lastDownTime < DownTwiceMs};
			lastDownTime = twice ? 0 : eventTime;
			if (twice)
			{
				Send(COM_Down | COM_Double);
				continue;
			}
		}
		Press(Coms[i]);
	}
	if (digging && turning) Press(COM_Dig);
	if (digging && !turning) letGo();
	directions = wanted;
}

void C4TouchGestures::DigTowards(const Finger &finger)
{
	// Only this control style takes directions from keys that are held. The other thumb goes first.
	if (!IsAutoStop()) return;
	if (const Finger *const stick{FindRole(Role::Movement)}; stick && stick->walking) return;
	C4Viewport *viewport{nullptr};
	const C4Player *const player{GetPlayer(&viewport)};
	std::array<bool, DirectionCount> wanted{};
	if (player && player->Cursor && player->Cursor->GetProcedure() == DFA_DIG)
	{
		const C4Rect output{viewport->GetOutputRect()};
		const float dx{finger.x - output.x - (player->Cursor->x - viewport->ViewX) * viewport->GetZoom()};
		const float dy{finger.y - output.y - (player->Cursor->y - viewport->ViewY) * viewport->GetZoom()};
		const float distance{std::hypot(dx, dy)};
		// The Clonk has reached the finger.
		if (distance <= Points(RestPt)) return;
		const auto within = [&](const float part, const Direction direction)
		{ return part > distance * (directions[direction] ? 0.34f : 0.42f); };
		wanted = {within(-dx, Left), within(dx, Right), within(-dy, Upward), within(dy, Downward)};
		// Digging down is no double press, however often the direction changes.
		lastDownTime = 0;
	}
	SetDirections(wanted);
}

void C4TouchGestures::MoveMovement(Finger &finger)
{
	if (!finger.walking)
	{
		if (!finger.moved) return;
		finger.walking = true;
	}
	const float dx{finger.x - finger.startX}, dy{finger.y - finger.startY};
	const float distance{std::hypot(dx, dy)};
	std::array<bool, DirectionCount> wanted{};
	if (distance > Points(RestPt) * 0.8f)
	{
		// Wider sectors for a direction that is already held, so it does not flicker.
		const auto within = [&](const float part, const float limit, const Direction direction)
		{ return part > distance * (directions[direction] ? limit - 0.09f : limit); };
		wanted[Left] = within(-dx, 0.42f, Left);
		wanted[Right] = within(dx, 0.42f, Right);
		wanted[Upward] = within(-dy, 0.52f, Upward);
		wanted[Downward] = within(dy, 0.62f, Downward);
	}
	SetDirections(wanted);
	// Pull the stick along, so turning round never needs more than one stick length.
	const float radius{Points(StickRadiusPt)};
	if (distance > radius)
	{
		finger.startX = finger.x - dx * radius / distance;
		finger.startY = finger.y - dy * radius / distance;
	}
}

void C4TouchGestures::StopMovement()
{
	SetDirections({});
	if (IsAutoStop() || IsMenuOpen()) return;
	// With the classic control, a Clonk goes on until it is told to stop.
	const C4Player *const player{GetPlayer()};
	if (!player || !player->Cursor || player->Cursor->Contained) return;
	switch (player->Cursor->GetProcedure())
	{
	case DFA_WALK: case DFA_PUSH: case DFA_FLIGHT: case DFA_PULL: Send(COM_Down); break;
	case DFA_HANGLE: Send(COM_Up); break;
	case DFA_SCALE: Send(player->Cursor->Action.Dir == DIR_Left ? COM_Left : COM_Right); break;
	default: break;
	}
}

void C4TouchGestures::Interact()
{
	const C4Player *const player{GetPlayer()};
	if (!player || !player->Cursor) return;
	C4Object &clonk = *static_cast<C4Object *>(player->Cursor);
	if (clonk.Contained)
	{
		Tap(COM_Down);
		return;
	}
	if (clonk.GetProcedure() == DFA_PUSH)
	{
		Send(COM_Down | COM_Double);
		return;
	}
	std::uint32_t ocf{OCF_Entrance};
	if (clonk.GetProcedure() == DFA_WALK && Game.Objects.AtObject(clonk.x, clonk.y, ocf, &clonk))
	{
		Tap(COM_Up);
		return;
	}
	// Not quite there: go the last steps, so nobody has to stop at the exact spot.
	std::uint32_t reached{OCF_Grab};
	if (clonk.GetProcedure() == DFA_WALK && !Game.Objects.AtObject(clonk.x, clonk.y, reached, &clonk))
	{
		constexpr std::int32_t ReachX{45}, ReachY{25};
		const auto findNearby = [&clonk](const std::uint32_t ocf)
		{
			return Game.FindObject(C4ID_None, clonk.x - ReachX, clonk.y - ReachY, 2 * ReachX, 2 * ReachY, ocf, nullptr, nullptr, &clonk, reinterpret_cast<C4Object *>(NO_CONTAINER));
		};
		C4Object *const grab{findNearby(OCF_Grab)};
		C4Object *const entrance{grab ? nullptr : findNearby(OCF_Entrance)};
		if (grab || entrance)
		{
			Game.Input.Add(CID_PlrCommand, new C4ControlPlayerCommand(player->Number, grab ? C4CMD_Grab : C4CMD_Enter, 0, 0, grab ? grab : entrance, nullptr, 0, C4P_Command_Set));
			return;
		}
	}
	if (IsAutoStop()) Tap(COM_Down);
	else Send(COM_Down | COM_Double);
}

/* Action side */

void C4TouchGestures::Use()
{
	const C4Player *const player{GetPlayer()};
	if (!player || !player->Cursor) return;
	// In buildings and at vehicles, throwing is the main action: put in, take out or fire.
	if (player->Cursor->Contained || player->Cursor->GetProcedure() == DFA_PUSH)
		Tap(COM_Throw);
	else
		Send(COM_Dig | COM_Double);
}

bool C4TouchGestures::MayFling(const Finger &finger, const std::uint32_t time) const
{
	const std::uint32_t held{time - finger.downTime};
	if (held < UseDelayMs) return true;
	if (held >= FlingMs || time - finger.travelTime >= FlingRestMs) return false;
	// Fast enough to get far enough in time?
	return Distance(finger.startX, finger.startY, finger.x, finger.y) >= Points(FlingPt) * held / FlingMs;
}

void C4TouchGestures::Fling(const Finger &finger)
{
	const C4Player *const player{GetPlayer()};
	if (!player || !player->Cursor) return;
	const float dx{finger.x - finger.startX}, dy{finger.y - finger.startY};
	const float distance{std::max(std::hypot(dx, dy), 1.0f)};
	if (dy > distance * 0.85f)
	{
		// Drop
		if (IsAutoStop())
		{
			// Without grabbing a vehicle first
			Game.Input.Add(CID_PlrCommand, new C4ControlPlayerCommand(player->Number, C4CMD_Drop, 0, 0, nullptr, nullptr, 0, C4P_Command_Add | C4P_Command_Range));
		}
		else
		{
			Send(COM_Down);
			Game.Input.Add(CID_PlrCommand, new C4ControlPlayerCommand(player->Number, C4CMD_Drop, 0, 0, nullptr, nullptr, 0, C4P_Command_Add | C4P_Command_Range));
		}
		return;
	}
	const std::int32_t side{std::abs(dx) > distance * 0.35f ? (dx < 0 ? DIR_Left : DIR_Right) : player->Cursor->Action.Dir};
	const bool walking{directions[Left] || directions[Right]};
	if (side != player->Cursor->Action.Dir && !walking && !player->Cursor->Contained)
	{
		const int turn{side == DIR_Left ? COM_Left : COM_Right};
		Press(turn);
		Tap(COM_Throw, TurnMs);
		if (IsAutoStop())
			delayed.push_back({eventTime + TurnMs + PressMs, turn + (COM_ReleaseFirst - COM_Left)});
		else
			delayed.push_back({eventTime + TurnMs + PressMs, COM_Down});
	}
	else
		Tap(COM_Throw);
}

/* Two fingers: view and special action */

void C4TouchGestures::StartPair(Finger &a, Finger &b)
{
	a.role = b.role = Role::Pair;
	pairMoved = false;
	pairX = (a.x + b.x) / 2;
	pairY = (a.y + b.y) / 2;
	pairDistance = std::max(Distance(a.x, a.y, b.x, b.y), 1.0f);
}

void C4TouchGestures::MovePair()
{
	const Finger *const a{FindRole(Role::Pair)}, *b{nullptr};
	for (const Finger &finger : fingers)
		if (&finger != a && finger.role == Role::Pair) b = &finger;
	if (!a || !b || (!pairMoved && !a->moved && !b->moved)) return;
	C4Viewport *viewport{nullptr};
	C4Player *const player{GetPlayer(&viewport)};
	if (!viewport) viewport = GetFirstViewport();
	if (!viewport) return;
	const float x{(a->x + b->x) / 2}, y{(a->y + b->y) / 2};
	const float distance{std::max(Distance(a->x, a->y, b->x, b->y), 1.0f)};
	if (pairMoved)
	{
		const float zoom{viewport->GetZoom()};
		const auto moveX = static_cast<std::int32_t>(std::lround((pairX - x) / zoom));
		const auto moveY = static_cast<std::int32_t>(std::lround((pairY - y) / zoom));
		if (player)
			player->ScrollView(moveX, moveY, viewport->GetWorldWdt(), viewport->GetWorldHgt());
		else
		{
			viewport->ViewX += moveX;
			viewport->ViewY += moveY;
			viewport->UpdateViewPosition();
		}
		viewport->SetZoom(zoom * distance / pairDistance);
	}
	pairMoved = true;
	pairX = x;
	pairY = y;
	pairDistance = distance;
}

void C4TouchGestures::EndPair(const bool cancel)
{
	for (Finger &finger : fingers)
		if (finger.role == Role::Pair) finger.role = Role::Finished;
	if (!cancel && !pairMoved && !CloseMenu()) Tap(COM_Special);
}

/* Menus */

void C4TouchGestures::MenuPointer(const Finger &finger, const std::int32_t button, const std::uint32_t flags) const
{
	if (Game.pGUI) Game.pGUI->MouseInput(button, static_cast<std::int32_t>(finger.x), static_cast<std::int32_t>(finger.y), flags, nullptr, nullptr);
}

bool C4TouchGestures::StartMenu(Finger &finger)
{
	if (!Game.pGUI || !Game.pGUI->IsActive()) return false;
	if (!Game.pGUI->IsTouchTarget(static_cast<std::int32_t>(finger.x), static_cast<std::int32_t>(finger.y))) return false;
	// One finger for the menu, except for zooming
	if (Finger *const first{FindRole(Role::Menu)})
	{
		if (!FindRole(Role::MenuZoom) && (first->menu == MenuState::Pressed || first->menu == MenuState::Dragging) && Game.pGUI->TouchZoom(1.0f))
		{
			finger.role = Role::MenuZoom;
			pairDistance = std::max(Distance(first->x, first->y, finger.x, finger.y), 1.0f);
			// Lifting the first finger is no tap any more.
			first->moved = true;
			MoveMenu(*first);
		}
		return true;
	}
	finger.role = Role::Menu;
	finger.scrolledY = finger.y;
	// Show what is being touched.
	MenuPointer(finger, C4MC_Button_None);
	return true;
}

void C4TouchGestures::MoveMenu(Finger &finger)
{
	switch (finger.menu)
	{
	case MenuState::Pressed:
	{
		if (!finger.moved) return;
		Finger start{finger};
		start.x = finger.startX;
		start.y = finger.startY;
		if (Game.pGUI->IsTouchScrollable() && std::abs(finger.y - finger.startY) >= std::abs(finger.x - finger.startX))
		{
			finger.menu = MenuState::Scrolling;
			MoveMenu(finger);
			return;
		}
		finger.menu = MenuState::Dragging;
		MenuPointer(start, C4MC_Button_LeftDown);
		MenuPointer(finger, C4MC_Button_None);
		return;
	}
	case MenuState::Scrolling:
	{
		// The list stays under the finger.
		const auto amount = static_cast<std::int32_t>(finger.y - finger.scrolledY);
		if (!amount) return;
		finger.scrolledY += amount;
		Finger at{finger};
		at.x = finger.startX;
		at.y = finger.startY;
		MenuPointer(at, C4MC_Button_Wheel, static_cast<std::uint32_t>(std::clamp(amount, -32000, 32000)) << 16);
		return;
	}
	case MenuState::Dragging:
		MenuPointer(finger, C4MC_Button_None);
		return;
	case MenuState::ContextClick:
		return;
	}
}

void C4TouchGestures::ZoomMenu()
{
	const Finger *const first{FindRole(Role::Menu)}, *const second{FindRole(Role::MenuZoom)};
	if (!first || !second || !Game.pGUI) return;
	const float distance{std::max(Distance(first->x, first->y, second->x, second->y), 1.0f)};
	Game.pGUI->TouchZoom(distance / pairDistance);
	pairDistance = distance;
}

void C4TouchGestures::EndMenu(Finger &finger, const bool cancel)
{
	const C4GUI::Element *const tapped{std::exchange(tappedItem, nullptr)};
	// The menu may close and delete the touched element at any of these calls.
	if (finger.menu == MenuState::Dragging)
		MenuPointer(finger, C4MC_Button_LeftUp);
	else if (finger.menu == MenuState::Pressed && !cancel)
	{
		// The second tap on the same element opens it, like a double click.
		const C4GUI::Element *const item{Game.pGUI ? Game.pGUI->GetDoubleTapTarget() : nullptr};
		const bool opens{item && item == tapped && finger.downTime <= tappedTime + DoubleTapMs};
		if (!opens)
		{
			tappedItem = item;
			tappedTime = eventTime;
		}
		MenuPointer(finger, opens ? C4MC_Button_LeftDouble : C4MC_Button_LeftDown);
		MenuPointer(finger, C4MC_Button_LeftUp);
	}
	// Nothing stays highlighted where no finger is.
	if (finger.menu != MenuState::ContextClick)
	{
		Finger away{finger};
		away.x = away.y = -1000;
		MenuPointer(away, C4MC_Button_None);
	}
}

/* Drawing */

void C4TouchGestures::Draw(C4FacetEx &cgo, C4Viewport &viewport)
{
	using namespace C4GUI;
	if (!C4Mobile::IsTouchInput()) return;
	const C4Player *const player{Game.Players.Get(viewport.GetPlayer())};
	if (!player || player->Eliminated || !IsTouchPlayer(player->Number)) return;
	if (IsMenuOpen()) return;
	const auto circle = [&cgo](const float x, const float y, const float radius, const std::uint32_t tint, const std::uint32_t rim)
	{ MenuDesign::DrawGlass(cgo.Surface, x - radius, y - radius, 2 * radius, 2 * radius, tint, rim, radius); };
	float x, y, radius;
	if (GetJumpButton(viewport.GetOutputRect(), x, y, radius))
	{
		const bool pressed{FindRole(Role::Jump) != nullptr};
		circle(x, y, radius, pressed ? MenuDesign::Selection : MenuDesign::Panel, pressed ? MenuDesign::Accent : MenuDesign::Stroke);
		// Arrow that leaves the ground
		const float size{radius * 0.42f}, thickness{radius * 0.11f};
		const auto stroke = [&](const float x1, const float y1, const float x2, const float y2)
		{ MenuDesign::DrawStroke(cgo.Surface, x + x1 * size, y + y1 * size, x + x2 * size, y + y2 * size, thickness, MenuDesign::TextPrimary); };
		stroke(0, -1, 0, 0.55f);
		stroke(-0.65f, -0.35f, 0, -1);
		stroke(0.65f, -0.35f, 0, -1);
		stroke(-0.75f, 1, 0.75f, 1);
	}
	if (const Finger *const finger{FindRole(Role::Movement)}; finger && finger->walking)
	{
		circle(finger->startX, finger->startY, Points(StickRadiusPt), 0x26ffffff, 0x80ffffff);
		circle(finger->x, finger->y, Points(28), 0x40ffffff, 0xffffffff);
	}
}
