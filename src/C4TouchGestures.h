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

#pragma once

#include "C4ForwardDeclarations.h"
#include "C4Rect.h"

#include <array>
#include <cstdint>
#include <vector>

class C4Viewport;

namespace C4GUI { class Element; }

class C4TouchGestures
{
public:
	// Positions are logical units, like everywhere in the menus. Time is in milliseconds.
	void Down(std::int64_t id, float x, float y, std::uint32_t time);
	void Move(std::int64_t id, float x, float y, std::uint32_t time);
	void Up(std::int64_t id, float x, float y, std::uint32_t time);
	// The system took the touches away, or the game does not take them any more
	void CancelAll();
	// Back button or gesture of the system
	bool Back();

	void Execute();
	// Stick and buttons of the player in this viewport
	void Draw(C4FacetEx &cgo, C4Viewport &viewport);
	// Where the buttons for the player are, to keep other elements away from them
	bool GetJumpButton(const C4Rect &output, float &x, float &y, float &radius) const;

	// The player whose menus are touched or clicked
	static std::int32_t GetPointerPlayer();
	static bool IsTouchPlayer(std::int32_t player);

private:
	enum class Role { None, Finished, Movement, Action, Jump, Pair, Region, Menu, MenuZoom };
	enum class MenuState { Pressed, Scrolling, Dragging, ContextClick };
	enum Direction { Left, Right, Upward, Downward, DirectionCount };

	struct Finger
	{
		Role role{Role::None};
		std::int64_t id{0};
		float x{0}, y{0}, startX{0}, startY{0};
		float travelX{0}, travelY{0}; // where it rested last
		float scrolledY{0};
		std::uint32_t downTime{0}, travelTime{0};
		bool moved{false};
		bool walking{false};
		bool digging{false};
		MenuState menu{MenuState::Pressed};
		// touched HUD element
		int com{0}, data{0};
	};

	struct DelayedCom
	{
		std::uint32_t time;
		int com;
	};

	Finger *FindFinger(std::int64_t id);
	Finger *FindRole(Role role);
	const Finger *FindRole(Role role) const { return const_cast<C4TouchGestures *>(this)->FindRole(role); }

	static class C4Player *GetPlayer(C4Viewport **viewport = nullptr);
	static bool IsAutoStop();
	static void Send(int com, int data = 0);
	static void Press(int com) { Send(com); }
	static void Release(int com);
	void Tap(int com, std::uint32_t delay = 0);
	void RunDelayed();
	static bool IsMenuOpen();
	static bool CloseMenu();
	static void OpenPlayerMenu();

	void Start(Finger &finger);
	void MoveFinger(Finger &finger);
	void End(Finger &finger, bool cancel);

	bool StartMenu(Finger &finger);
	void MoveMenu(Finger &finger);
	void ZoomMenu(); // after one of two fingers on a picture has moved
	void EndMenu(Finger &finger, bool cancel);
	void MenuPointer(const Finger &finger, std::int32_t button, std::uint32_t flags = 0) const;
	bool StartRegion(Finger &finger, C4Viewport &viewport);

	bool IsMovementArea(const C4Rect &output, float x, float y) const;
	void MoveMovement(Finger &finger);
	void SetDirections(const std::array<bool, DirectionCount> &wanted);
	void DigTowards(const Finger &finger);
	void StopMovement();
	void Interact();

	void Use();
	bool MayFling(const Finger &finger, std::uint32_t time) const;
	void Fling(const Finger &finger);

	void StartPair(Finger &a, Finger &b);
	void MovePair();
	void EndPair(bool cancel);

	std::array<Finger, 10> fingers{};
	std::array<bool, DirectionCount> directions{};
	std::vector<DelayedCom> delayed;
	std::uint32_t eventTime{0};
	std::uint32_t lastDownTime{0};
	const C4GUI::Element *tappedItem{nullptr};
	std::uint32_t tappedTime{0};
	bool pairMoved{false};
	float pairX{0}, pairY{0}, pairDistance{1};
};

extern C4TouchGestures TouchGestures;
