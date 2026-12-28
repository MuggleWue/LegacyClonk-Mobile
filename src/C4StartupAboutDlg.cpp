/*
 * LegacyClonk
 *
 * Copyright (c) 2001-2009, RedWolf Design GmbH, http://www.clonk.de/
 * Copyright (c) 2010-2016, The OpenClonk Team and contributors
 * Copyright (c) 2018-2024, The LegacyClonk Team and contributors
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

// Credits screen

#include "C4GuiListBox.h"
#include "C4GuiResource.h"
#include "C4OpenURL.h"
#include "C4StartupAboutDlg.h"

#include "C4Version.h"
#include "C4GraphicsResource.h"

#include <algorithm>
#include <format>
#include <sstream>
#include <utility>

namespace
{
struct Person
{
	const char *name, *nick;
};

const std::vector<Person>
gameDesign =
{
	{"Matthes Bender", "matthes"},
},
code =
{
	{"Sven Eberhardt", "Sven2"},
	{"Peter Wortmann", "PeterW"},
	{"G\xfcnther Brammer", "G\xfcnther"},
	{"Armin Burgmeier", "Clonk-Karl"},
	{"Julian Raschke", "survivor"},
	{"Alexander Post", "qualle"},
	{"Jan Heberer", "Jan"},
	{"Markus Mittendrein", "Der Tod"},
	{"Dominik Bayerl", "Kanibal"},
	{"George Tokmaji", "Fulgen"},
	{"Martin Plicht", "Mortimer"},
	{"Matthias Brehmer", "Bratkartoffl"},
	{"Tim Kuhrt", "TLK"}
},
scripting =
{
	{"Felix Wagner", "Clonkonaut"},
	{"Richard Gerum", "Randrian"},
	{"Markus Hoppe", "Shamino"},
	{"David Dormagen", "Zapper"},
	{"Florian Gro\xdf", "flgr"},
	{"Tobias Zwick", "Newton"},
	{"Bernhard Bonigl", "boni"},
	{"Viktor Yuschuk", "Viktor"},
	{nullptr, "Raven"}
},
additionalArt =
{
	{"Erik Nitzschke", "DukeAufDune"},
	{"Merten Ehmig", "pluto"},
	{"Matthias Rottl\xe4nder", "Matthi"},
	{"Christopher Reimann", "Benzol"},
	{"Jonathan Veit", "AniProGuy"},
	{"Arthur M\xf6ller", "Aqua"},
	{"Tobias Zwick", "Newton"},
	{nullptr, "Raven"}
},
music =
{
	{"Hans-Christan K\xfchl", "HCK"},
	{"Sebastian Burkhart", "hypo"},
	{"Florian Boos", "Flobby"},
	{"Martin Strohmeier", "K-Pone"}
},
voice =
{
	{"Klemens K\xf6hring", nullptr}
},
web =
{
	{"Markus Wichitill", "mawic"},
	{"Martin Schuster", "knight_k"},
	{"Arne Bochem", "ArneB"},
	{"Lukas Werling", "Luchs"},
	{"Florian Graier", "Nachtfalter"},
	{"Benedict Etzel", "B_E"}
};

struct Credits
{
	const char *title;
	const std::vector<Person> &persons;
};
}

namespace
{
	void AddTextWindowLines(C4GUI::TextWindow *textbox, const std::string &text)
	{
		CStdFont &rUseFont = C4GUI::GetRes()->TextFont;
		std::stringstream str{text};
		for (std::string line; std::getline(str, line, '\n'); )
		{
			textbox->AddTextLine(line.c_str(), &rUseFont, C4GUI_MessageFontClr, false, true);
		}
		textbox->UpdateHeight();
	}

	struct License
	{
		std::string title;
		std::string licenseTitle;
		std::string text;
	};

	// All credits in columns that scroll together, so that no name is cut off
	class CreditsWindow : public C4GUI::Window
	{
	public:
		CreditsWindow(const C4Rect &bounds, const std::vector<Credits> &credits)
		{
			SetBounds(bounds);
			auto *const page = new C4GUI::ScrollWindow{this};
			CStdFont &titleFont{C4GUI::GetRes()->CaptionFont}, &font{C4GUI::GetRes()->TextFont};
			const int32_t titleHgt{titleFont.GetLineHeight() + 4}, lineHgt{font.GetLineHeight() + 2};
			constexpr int32_t columnGap{16}, sectionGap{14};

			const auto getText = [](const Person &person)
			{
				if (!person.name) return std::format("<c a9b8cc>{}</c>", person.nick);
				return person.nick ? std::format("{} <c a9b8cc>({})</c>", person.name, person.nick) : std::string{person.name};
			};
			int32_t maxTextWdt{1};
			for (const auto &section : credits)
			{
				for (const auto &person : section.persons)
				{
					maxTextWdt = std::max(maxTextWdt, font.GetTextWidth(getText(person).c_str(), true));
				}
			}

			const int32_t wdt{page->GetClientRect().Wdt - 14};
			std::vector<int32_t> columns(std::clamp((wdt + columnGap) / (maxTextWdt + columnGap), 1, 3));
			const int32_t columnWdt{(wdt + columnGap) / static_cast<int32_t>(columns.size())};
			for (const auto &section : credits)
			{
				const auto column = std::min_element(columns.begin(), columns.end());
				const int32_t x{static_cast<int32_t>(column - columns.begin()) * columnWdt};
				int32_t &y{*column};
				if (y) y += sectionGap;
				page->AddElement(new C4GUI::Label{section.title, x, y, ALeft, C4GUI_Caption2FontClr, &titleFont});
				y += titleHgt;
				for (const auto &person : section.persons)
				{
					page->AddElement(new C4GUI::Label{getText(person), x, y, ALeft, C4GUI_MessageFontClr, &font});
					y += lineHgt;
				}
			}
			page->SetClientHeight(*std::max_element(columns.begin(), columns.end()));
		}
	};

	std::vector<License> licenses
	{
		#include "generated/licenses.h"
	};

	class LicenseWindow : public C4GUI::Window
	{
	public:
		LicenseWindow(const C4Rect &bounds, const std::vector<License> &licenses)
		{
			SetBounds(bounds);
			C4GUI::ComponentAligner aligner{C4Rect{0, 0, bounds.Wdt, bounds.Hgt}, 0, 0};
			tabList = new C4GUI::ListBox{aligner.GetFromLeft(std::max(aligner.GetWidth() / 5, 150))};
			aligner.ExpandLeft(-8);
			tabList->SetSelectionChangeCallbackFn(new C4GUI::CallbackHandler<LicenseWindow>{this, &LicenseWindow::ChangeTab});
			AddElement(tabList);

			textWindow = new C4GUI::TextWindow{aligner.GetAll(), 0, 0, 0, 1000, 50000, ""};
			AddElement(textWindow);

			for (const auto &license : licenses)
			{
				tabList->AddElement(new LicenseTab{license.title, license.licenseTitle, license.text});
			}
			tabList->SelectFirstEntry(false);
		}

	private:
		void ChangeTab(C4GUI::Element *element)
		{
			if (!element) return;

			const auto *const tab = static_cast<LicenseTab *>(element);
			std::string title{tab->GetTitle()};
			const auto &licenseTitle = tab->GetLicenseTitle();
			if (!licenseTitle.empty())
			{
				title += " (";
				title += licenseTitle;
				title += ")";
			}
			textWindow->ClearText(false);
			textWindow->AddTextLine(title.c_str(), &C4GUI::GetRes()->TitleFont, C4GUI_Caption2FontClr, false, false);
			AddTextWindowLines(textWindow, tab->GetLicenseText());
		}

		C4GUI::ListBox *tabList;
		C4GUI::TextWindow *textWindow;

		class LicenseTab : public C4GUI::Element
		{
		public:
			LicenseTab(std::string title, std::string licenseTitle, std::string licenseText)
			: title{std::move(title)}, licenseTitle{std::move(licenseTitle)}, licenseText{std::move(licenseText)}
			{
				SetBounds({0, 0, 100, 40}); // large enough for a finger; the list sets the width
			}

			void DrawElement(C4FacetEx &cgo) override
			{
				CStdFont &font{C4GUI::GetRes()->TextFont};
				lpDDraw->TextOut(title.c_str(), font, 1.0f, cgo.Surface, cgo.TargetX + rcBounds.x + 8, cgo.TargetY + rcBounds.y + (rcBounds.Hgt - font.GetLineHeight()) / 2, C4GUI::MenuDesign::TextPrimary);
			}

			const std::string &GetTitle() const noexcept { return title; }
			const std::string &GetLicenseTitle() const noexcept { return licenseTitle; }
			const std::string &GetLicenseText() const noexcept { return licenseText; }

		private:
			std::string title;
			std::string licenseTitle;
			std::string licenseText;
		};
	};
}

// C4StartupAboutDlg

C4StartupAboutDlg::C4StartupAboutDlg() : C4StartupDlg(LoadResStr(C4ResStrTableKey::IDS_DLG_ABOUT))
{
	// ctor
	UpdateSize();

	const C4Rect rcClient{GetClientRect()};
	const int32_t gap{C4GUI::MenuDesign::IsCompact() ? 8 : 14}, buttonWdt{(rcClient.Wdt - 3 * gap) / 4}, buttonY{rcClient.Hgt - C4GUI_ButtonHgt};

	// bottom line buttons. The copyright messages are on the home page.
	C4GUI::CallbackButton<C4StartupAboutDlg> *btn;
	AddElement(btn = new C4GUI::CallbackButton<C4StartupAboutDlg>(LoadResStr(C4ResStrTableKey::IDS_BTN_BACK), {0, buttonY, buttonWdt, C4GUI_ButtonHgt}, &C4StartupAboutDlg::OnBackBtn));
	btn->SetToolTip(LoadResStr(C4ResStrTableKey::IDS_DLGTIP_BACKMAIN));
	AddElement(btn = new C4GUI::CallbackButton<C4StartupAboutDlg>(LoadResStr(C4ResStrTableKey::IDS_BTN_PRIVACY), {buttonWdt + gap, buttonY, buttonWdt, C4GUI_ButtonHgt}, &C4StartupAboutDlg::OnPrivacyBtn));
	btn->SetToolTip(LoadResStr(C4ResStrTableKey::IDS_DLGTIP_WEBSITE));
	AddElement(btn = new C4GUI::CallbackButton<C4StartupAboutDlg>(LoadResStr(C4ResStrTableKey::IDS_BTN_SUPPORT), {2 * (buttonWdt + gap), buttonY, buttonWdt, C4GUI_ButtonHgt}, &C4StartupAboutDlg::OnSupportBtn));
	btn->SetToolTip(LoadResStr(C4ResStrTableKey::IDS_DLGTIP_WEBSITE));
	AddElement(btnAdvance = new C4GUI::CallbackButton<C4StartupAboutDlg>(LoadResStr(C4ResStrTableKey::IDS_BTN_LICENSES), {rcClient.Wdt - buttonWdt, buttonY, buttonWdt, C4GUI_ButtonHgt}, &C4StartupAboutDlg::OnAdvanceButton));

	const C4Rect rcMain{0, 0, rcClient.Wdt, buttonY - gap};
	C4GUI::ComponentAligner caMain{{12, 8, rcMain.Wdt - 24, rcMain.Hgt - 16}, 0, 0, false};
	AddElement(new C4GUI::GroupBox{rcMain});

	auto *const creditsWindow = new CreditsWindow{caMain.GetAll(),
	{
		{"Engine and Tools", code},
		{"Scripting", scripting},
		{"Additional Art", additionalArt},
		{"Web", web},
		{"Music", music},
		{"Game Design", gameDesign},
		{"Voice", voice}
	}};
	AddElement(creditsWindow);
	aboutPages.push_back({creditsWindow});

	auto licenseWindow = new LicenseWindow{caMain.GetAll(), licenses};
	AddElement(licenseWindow);
	aboutPages.push_back({licenseWindow});

	for (uint32_t page = 1; page < aboutPages.size(); ++page)
	{
		SetPageVisibility(page, false);
	}
}

void C4StartupAboutDlg::AddLicense(std::string title, std::string licenseTitle, std::string licenseText)
{
	licenses.push_back({std::move(title), std::move(licenseTitle), std::move(licenseText)});
}

void C4StartupAboutDlg::OnPrivacyBtn(C4GUI::Control *)
{
	OpenURL(LoadResStr(C4ResStrTableKey::IDS_URL_PRIVACY));
}

void C4StartupAboutDlg::OnSupportBtn(C4GUI::Control *)
{
	OpenURL(LoadResStr(C4ResStrTableKey::IDS_URL_SUPPORT));
}

void C4StartupAboutDlg::DoBack()
{
	C4Startup::Get()->SwitchDialog(C4Startup::SDID_Main);
}

void C4StartupAboutDlg::DrawElement(C4FacetEx &cgo)
{
	C4StartupDlg::DrawElement(cgo);
}

void C4StartupAboutDlg::SwitchPage(uint32_t number)
{
	SetPageVisibility(currentPage, false);
	currentPage = number;
	SetPageVisibility(currentPage, true);
	btnAdvance->SetVisibility(currentPage != aboutPages.size() - 1);
}

void C4StartupAboutDlg::SetPageVisibility(uint32_t number, bool visible)
{
	for (auto *element : aboutPages[number])
	{
		element->SetVisibility(visible);
	}
}
