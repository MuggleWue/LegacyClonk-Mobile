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

// Options page that shows the log or the log of network games and lets it be saved and deleted

#pragma once

#include "C4Gui.h"
#include "C4GuiTabular.h"

#include <string>

class C4LogSheet : public C4GUI::Window
{
public:
	explicit C4LogSheet(const C4Rect &bounds);

	void Reload();

private:
	enum class Filter { All, Errors, Performance, Network };
	enum class Kind { Normal, Crash, Error, Drop, Performance, NetworkGame };

	class FilterButton : public C4GUI::Button
	{
	public:
		FilterButton(const char *text, const C4Rect &bounds, C4LogSheet &page, Filter filter) : Button{text, bounds}, page{page}, filter{filter} {}

	protected:
		void OnPress() override;
		void DrawElement(C4FacetEx &cgo) override;

	private:
		C4LogSheet &page;
		Filter filter;
	};

	static Kind GetKind(std::string_view line, bool network);

	void OnReloadBtn(C4GUI::Control *) { Reload(); }
	void OnDeleteBtn(C4GUI::Control *);
	void OnExportBtn(C4GUI::Control *);

	C4GUI::TextWindow *logText{nullptr};
	C4GUI::Label *summary{nullptr};
	Filter filter{Filter::All};
};
