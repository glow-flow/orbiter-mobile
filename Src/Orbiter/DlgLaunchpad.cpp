// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "DlgLaunchpad.h"
#include "TextPathUtils.hpp"
#include "Orbiter.h"
#include "Controller.h"
#include "font_awesome_5.h"
#include "imgui_md.h"
#include "GUIManager.h"
#ifdef __ANDROID__
#include "../../android/src/AndroidTouchUI.h"
#include "../../android/src/MissionDirectorLogic.hpp"
#include "../../android/src/CareerAndAutopilotLogic.hpp"
#endif

#include <filesystem>

namespace fs = std::filesystem;

extern Orbiter *g_pOrbiter;
const std::string DlgLaunchpad::etype = "DlgLaunchpad";

struct my_markdown : public imgui_md
{
	ImFont* get_font() const override
	{

		switch (m_hlevel)
		{
		case 1:
			return g_pOrbiter->m_pGUIManager->fontH1;
		case 2:
			return g_pOrbiter->m_pGUIManager->fontH2;
		case 3:
			return g_pOrbiter->m_pGUIManager->fontH3;
		default:
            if(m_is_em || m_is_strong || m_is_table_header)
                return g_pOrbiter->m_pGUIManager->fontBold;
            else
                return g_pOrbiter->m_pGUIManager->fontDefault;
		}
	};
    ImVec4 get_color() const
    {
        if (!m_href.empty()) {
            return ImVec4{86.0/255.0,180.0/255.0,233.0/255.0,1.0};
        }

        return  ImGui::GetStyle().Colors[ImGuiCol_Text];
    }

	void open_url() const override
	{
#ifndef __ANDROID__
        char cmd[256];
        snprintf(cmd, sizeof(cmd), "xdg-open %s", m_href.c_str());
        system(cmd);
#endif
	}

	bool get_image(image_info& nfo) const override
	{
		SURFHANDLE s;
		if(m_textureCache.count(m_href)) {
			s = m_textureCache[m_href];
		} else {
			oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient();
			s = gc->clbkLoadTexture (m_href.c_str(), 4);
			if(!s) return false;
			m_textureCache[m_href] = s;
		}
		int w, h;
		oapiIncrTextureRef(s);
		oapiGetTextureSize(s, &w, &h);
		nfo.texture_id = s;
		nfo.size = { (float)w, (float)h };
		nfo.uv0 = { 0, 0 };
		nfo.uv1 = { 1, 1 };
		nfo.col_tint = { 1,1,1,1 };
		nfo.col_border = { 0,0,0,0 };
		return true;
	}

	mutable std::map<std::string, SURFHANDLE> m_textureCache;
	/*
	void html_div(const std::string& dclass, bool e) override
	{
		if (dclass == "red") {
			if (e) {
				m_table_border = false;
				ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(255, 0, 0, 255));
			} else {
				ImGui::PopStyleColor();
				m_table_border = true;
			}
		}
	}*/
};

DlgLaunchpad::DlgLaunchpad(const std::string &name) : GUIElement(name, "DlgLaunchpad") {
    show = true;
    //m_SelectedScenario = "./Scenarios//Demo/DG ISS Approach.scn";
}

void DlgLaunchpad::DrawVideo() {
	g_pOrbiter->m_pGUIManager->VideoTab();
}

void DlgLaunchpad::DrawExtra() {
    ImGuiWindowFlags window_flags = ImGuiWindowFlags_HorizontalScrollbar;
    static float sz1 = 0.0;
    float sz2;
#ifdef __ANDROID__
    ImGui::Splitter(true, 0.42f, 28.0f, &sz1, &sz2, 8, 8, ImGui::GetContentRegionAvail().y);
#else
    ImGui::Splitter(true, 0.3f, 8.0f, &sz1, &sz2, 8, 8, ImGui::GetContentRegionAvail().y);
#endif
    ImGui::BeginChild("ChildL", ImVec2(sz1, ImGui::GetContentRegionAvail().y), true, window_flags);

	LaunchpadItem *lpi = nullptr;

	for(auto kv = m_extraItems.begin(); kv != m_extraItems.end(); kv = m_extraItems.upper_bound(kv->first)) {
		const char *category = kv->first.c_str();
		if(category[0] == '\0')
			category = "Misc";

		if(ImGui::CollapsingHeader(category)) {
			auto items = m_extraItems.equal_range(kv->first);
			for (auto &it = items.first; it != items.second; ++it) {
				const char *name = it->second->Name();
				const bool is_selected = m_extraSelected == name;
                if (ImGui::Selectable(name, is_selected))
                    m_extraSelected = name;
				const char *desc = it->second->Description();
				if (strlen(desc) > 0 && ImGui::IsItemHovered())
                	ImGui::SetTooltip("%s", desc);

				if(is_selected)
					lpi = it->second;
			}
		}
	}
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("ChildR", ImVec2(sz2, ImGui::GetContentRegionAvail().y), true, window_flags);
	if(lpi) {
		lpi->Draw();
		if(ImGui::Button("Save"))
			lpi->clbkWriteConfig();
	}
    ImGui::EndChild();

}

void DlgLaunchpad::Show() {
	if(show) {
#ifdef __ANDROID__
        const char *tabs[] = {
            ICON_FA_ROCKET" Quick Play", ICON_FA_USER_ASTRONAUT" Career", ICON_FA_GLOBE" Scenarios", ICON_FA_TOOLS" Parameters", ICON_FA_TACHOMETER_ALT" Visual Effects",
			ICON_FA_PUZZLE_PIECE" Modules", ICON_FA_DESKTOP" Video", ICON_FA_GAMEPAD" Joystick", ICON_FA_TASKS" Extra",
			ICON_FA_QUESTION_CIRCLE" About"
        };

        void (DlgLaunchpad::* func[])() = {
            &DlgLaunchpad::DrawQuickPlay, &DlgLaunchpad::DrawCareer, &DlgLaunchpad::DrawScenarios, &DlgLaunchpad::DrawParameters, &DlgLaunchpad::DrawVisualEffects, &DlgLaunchpad::DrawModules,
            &DlgLaunchpad::DrawVideo, &DlgLaunchpad::DrawJoystick, &DlgLaunchpad::DrawExtra, &DlgLaunchpad::DrawAbout
        };
#else
        const char *tabs[] = {
            ICON_FA_GLOBE" Scenarios", ICON_FA_TOOLS" Parameters", ICON_FA_TACHOMETER_ALT" Visual Effects",
			ICON_FA_PUZZLE_PIECE" Modules", ICON_FA_DESKTOP" Video", ICON_FA_GAMEPAD" Joystick", ICON_FA_TASKS" Extra",
			ICON_FA_QUESTION_CIRCLE" About"
        };

        void (DlgLaunchpad::* func[])() = {
            &DlgLaunchpad::DrawScenarios, &DlgLaunchpad::DrawParameters, &DlgLaunchpad::DrawVisualEffects, &DlgLaunchpad::DrawModules,
            &DlgLaunchpad::DrawVideo, &DlgLaunchpad::DrawJoystick, &DlgLaunchpad::DrawExtra, &DlgLaunchpad::DrawAbout
        };
#endif

        auto *viewport = ImGui::GetMainViewport();
        ImVec2 s = viewport->Size;
#ifdef __ANDROID__
        ImVec2 size{s.x * 0.94f, s.y * 0.90f};
#else
        ImVec2 size{s.x * 0.8f, s.y * 0.8f};
#endif
        ImGui::SetNextWindowSize(size);
        ImGui::SetNextWindowViewport(viewport->ID);
        ImVec2 center = ImGui::GetMainViewport()->GetCenter();
        ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5f, 0.55f));

        ImGui::Begin("Launchpad", &show, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize);
        if(!show)
            g_pOrbiter->m_pGUIManager->CloseWindow();

        ImGuiTabBarFlags tab_bar_flags = ImGuiTabBarFlags_None;
        if (ImGui::BeginTabBar("MyTabBar", tab_bar_flags))
        {
            for(size_t i = 0; i<sizeof(tabs)/sizeof(tabs[0]);i++) {
                if(ImGui::BeginTabItem(tabs[i])) {
                    (this->*func[i])();
                    ImGui::EndTabItem();
                }
            }
            ImGui::EndTabBar();
        }
        ImGui::End();
    }
}

#ifdef __ANDROID__
void DlgLaunchpad::DrawQuickPlay() {
    using namespace orbiter_mission;
    const float availW = ImGui::GetContentRegionAvail().x;
    const int streak = AndroidTouchUI::GetPilotStreak();

    ImGui::Spacing();
    if (streak > 0) {
        ImGui::TextColored(ImVec4(1.0f, 0.78f, 0.22f, 1.0f),
            "PILOT STREAK: %dx  |  Pilih misi cepat 2-5 menit atau langsung terbang!", streak);
    } else {
        ImGui::TextColored(ImVec4(0.55f, 0.85f, 1.0f, 1.0f),
            "Pilih misi cepat 2-5 menit dengan panduan objektif & penilaian Rank S-D!");
    }
    ImGui::Spacing();

    // Giant emerald Quick Play CTA
    const MissionMeta &m1 = GetMissionMeta(MissionId::QuickPlayFirstFlight);
    char r1 = AndroidTouchUI::GetMissionBestRank(static_cast<int>(MissionId::QuickPlayFirstFlight));
    int s1  = AndroidTouchUI::GetMissionBestScore(static_cast<int>(MissionId::QuickPlayFirstFlight));
    char heroLabel[160];
    if (r1 != '-') {
        std::snprintf(heroLabel, sizeof(heroLabel),
            ICON_FA_ROCKET"  QUICK PLAY: %s  [Rank %c | %d]", m1.title, r1, s1);
    } else {
        std::snprintf(heroLabel, sizeof(heroLabel),
            ICON_FA_ROCKET"  QUICK PLAY: %s  (MULAI DI SINI!)", m1.title);
    }

    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.11f, 0.58f, 0.34f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.16f, 0.68f, 0.42f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.08f, 0.46f, 0.27f, 1.0f));
    if (ImGui::Button(heroLabel, ImVec2(availW, 108.0f))) {
        AndroidTouchUI::StartMission(static_cast<int>(MissionId::QuickPlayFirstFlight));
        g_pOrbiter->Launch(m1.scenarioPath);
    }
    ImGui::PopStyleColor(3);

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    ImGui::TextUnformatted("TANTANGAN CEPAT (2-5 MENIT):");
    ImGui::Spacing();

    static constexpr MissionId kChallenges[4] = {
        MissionId::EmergencyDocking,
        MissionId::DeadStickLanding,
        MissionId::LunarHoverHop,
        MissionId::FuelSaverSprint
    };

    if (ImGui::BeginTable("QuickChallenges", 2, ImGuiTableFlags_SizingStretchSame)) {
        for (int i = 0; i < 4; ++i) {
            ImGui::TableNextColumn();
            const MissionMeta &cm = GetMissionMeta(kChallenges[i]);
            char bestR = AndroidTouchUI::GetMissionBestRank(static_cast<int>(kChallenges[i]));
            int bestS  = AndroidTouchUI::GetMissionBestScore(static_cast<int>(kChallenges[i]));
            char cardLabel[220];
            if (bestR != '-') {
                std::snprintf(cardLabel, sizeof(cardLabel), "%s  [Rank %c | %d]\n%s##m%d",
                    cm.title, bestR, bestS, cm.subtitle, i);
            } else {
                std::snprintf(cardLabel, sizeof(cardLabel), "%s  [BARU]\n%s##m%d",
                    cm.title, cm.subtitle, i);
            }
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.23f, 0.36f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.33f, 0.50f, 1.0f));
            if (ImGui::Button(cardLabel, ImVec2(ImGui::GetContentRegionAvail().x, 94.0f))) {
                AndroidTouchUI::StartMission(static_cast<int>(kChallenges[i]));
                g_pOrbiter->Launch(cm.scenarioPath);
            }
            ImGui::PopStyleColor(2);
        }
        ImGui::EndTable();
    }
}

void DlgLaunchpad::DrawCareer() {
    using namespace orbiter_career;
    using namespace orbiter_mission;

    const int xp = AndroidTouchUI::GetPilotXp();
    const int credits = AndroidTouchUI::GetPilotCredits();
    const int tier = AndroidTouchUI::GetPilotLicenseTier();
    const int streak = AndroidTouchUI::GetPilotStreak();
    const char *licenseTitle = GetLicenseTitle(tier);
    const int nextXp = GetNextLicenseXp(tier);
    const float prog = GetLicenseProgress01(xp);

    ImGui::Spacing();
    ImGui::TextColored(ImVec4(1.0f, 0.82f, 0.25f, 1.0f),
        "LISENSI PILOT: [%s]   |   XP: %d / %d   |   CREDITS: %d CR   |   STREAK: %dx",
        licenseTitle, xp, nextXp, credits, streak);

    char progBuf[96];
    if (tier >= kLicenseTierCount - 1) {
        std::snprintf(progBuf, sizeof(progBuf), "MAX LICENSE: %s (%d XP)", licenseTitle, xp);
    } else {
        std::snprintf(progBuf, sizeof(progBuf), "Menuju %s (%d / %d XP)", GetLicenseTitle(tier + 1), xp, nextXp);
    }
    ImGui::ProgressBar(prog, ImVec2(ImGui::GetContentRegionAvail().x, 26.0f), progBuf);

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    ImGui::TextUnformatted("KONTRAK KARIER BERTINGKAT (Selesaikan untuk Bonus XP & Credits):");
    ImGui::Spacing();

    if (ImGui::BeginTable("CareerContracts", 2, ImGuiTableFlags_SizingStretchSame)) {
        for (int i = 0; i < kCareerContractCount; ++i) {
            ImGui::TableNextColumn();
            const CareerContract &c = GetCareerContract(i);
            const bool unlocked = IsContractUnlocked(i, xp);
            const bool claimed = AndroidTouchUI::IsContractClaimed(i);
            const MissionMeta &mm = GetMissionMeta(c.targetMission);

            char cardLabel[260];
            if (claimed) {
                std::snprintf(cardLabel, sizeof(cardLabel),
                    "%s  [SELESAI]\n%s\nHadiah: +%d XP | +%d CR##cc%d",
                    c.title, c.brief, c.bonusXp, c.bonusCredits, i);
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.11f, 0.44f, 0.28f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.15f, 0.54f, 0.35f, 1.0f));
            } else if (unlocked) {
                std::snprintf(cardLabel, sizeof(cardLabel),
                    "%s  [TERSEDIA]\n%s\nHadiah: +%d XP | +%d CR##cc%d",
                    c.title, c.brief, c.bonusXp, c.bonusCredits, i);
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.30f, 0.52f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.40f, 0.68f, 1.0f));
            } else {
                std::snprintf(cardLabel, sizeof(cardLabel),
                    "%s  [TERKUNCI: %s]\n%s\nHadiah: +%d XP | +%d CR##cc%d",
                    c.title, GetLicenseTitle(c.requiredLicenseTier), c.brief, c.bonusXp, c.bonusCredits, i);
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.22f, 0.27f, 0.85f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.24f, 0.26f, 0.32f, 0.85f));
            }

            if (ImGui::Button(cardLabel, ImVec2(ImGui::GetContentRegionAvail().x, 112.0f))) {
                if (unlocked) {
                    AndroidTouchUI::StartMission(static_cast<int>(c.targetMission));
                    g_pOrbiter->Launch(mm.scenarioPath);
                }
            }
            ImGui::PopStyleColor(2);
        }
        ImGui::EndTable();
    }
}
#endif

void DlgLaunchpad::DrawScenarios() {
    auto pCfg = g_pOrbiter->Cfg();
    ImGuiWindowFlags window_flags = ImGuiWindowFlags_HorizontalScrollbar;
    static float sz1 = 0.0;
    float sz2;
    ImGui::Splitter(true, 0.3f, 8.0f, &sz1, &sz2, 8, 8, ImGui::GetContentRegionAvail().y);
    ImGui::BeginChild("ChildL", ImVec2(sz1, ImGui::GetContentRegionAvail().y), true, window_flags);
    DrawDir(pCfg->CfgDirPrm.ScnDir);
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("ChildR", ImVec2(sz2, ImGui::GetContentRegionAvail().y), true, window_flags);
    if(!m_SelectedScenario.empty()) {
#ifdef __ANDROID__
        bool launchClicked = ImGui::Button(ICON_FA_PLAY_CIRCLE" Launch scenario", ImVec2(ImGui::GetContentRegionAvail().x, 96.0f));
#else
        bool launchClicked = ImGui::Button(ICON_FA_PLAY_CIRCLE" Launch scenario");
#endif
        if(launchClicked) {
#ifdef __ANDROID__
            AndroidTouchUI::StartMission(0); // Free Flight from classic Scenarios tab
#endif
            char cbuf[256];
            sprintf(cbuf, "%s", m_SelectedScenario.c_str());
            cbuf[strlen(cbuf)-4]='\0';
            g_pOrbiter->Launch (cbuf+strlen("./Scenarios/"));
        }
        ImGui::Separator();
    }
    std::string desc = GetScenarioDescription();
    const char *dsc = desc.c_str();

	static my_markdown s_printer;

	s_printer.print(dsc, dsc + strlen(dsc));

    ImGui::EndChild();
}

char *ScanFileDesc (std::istream &is, const char *blockname)
{
	char *buf = 0;
	char blockbegin[256] = "BEGIN_";
	char blockend[256] = "END_";
	strncpy (blockbegin+6, blockname, 240);
	strncpy (blockend+4, blockname, 240);

	if (FindLine (is, blockbegin)) {
		int i, len, buflen = 0;
		const int linelen = 256;
		char line[linelen];
		for(i = 0;; i++) {
			if (!is.getline(line, linelen-2)) {
				if (is.eof()) break;
				else is.clear();
			}
			if (_strnicmp (line, blockend, strlen(blockend))) {
				len = strlen(line);
				strcat (line, "\n");
                len++;
				char *tmp = new char[buflen+len+1];
				if (buflen) {
					memcpy (tmp, buf, buflen*sizeof(char));
					delete []buf;
				}
				memcpy (tmp+buflen, line, len*sizeof(char));
				buflen += len;
				tmp[buflen] = '\0';
				buf = tmp;
			} else {
				break;
			}
		}
	}
	return buf;
}


void AppendChar (char *&line, int &linelen, char c, int pos)
{
	if (pos == linelen) {
		char *tmp = new char[linelen+256];
		memcpy (tmp, line, linelen);
		delete []line;
		line = tmp;
		linelen += 256;
	}
	line[pos] = c;
}

struct ReplacementPair {
	const char *src, *tgt;
};

void Html2Text (char **pbuf)
{
	if (!pbuf) return;
	char *buf = *pbuf;
	int i, p;

	// 1. perform subsitutions of known html tags
	const int ntagpair = 4;
	ReplacementPair tagpair[ntagpair] = {
		{"<h1>", "## "},
		{"</h1>", "\r\n\r\n"},
		{"<p>", "\r\n"},
		{"</p>", "\r\n"}
	};
	std::string str(buf);
	delete []buf;
	for (i = 0; i < ntagpair; i++) {
		while ((p = str.find (tagpair[i].src)) != std::string::npos)
			str.replace (p, strlen(tagpair[i].src), tagpair[i].tgt, strlen(tagpair[i].tgt));
	}
	const char *cbuf = str.c_str();

	// 2. remove all remaining tags
	int nbuf = 0, nbuflen = 256;
	char *outbuf = new char[nbuflen];
	bool skip = false;
	for (i = 0; cbuf[i]; i++) {
		if (skip) {
			if (cbuf[i] == '>') skip = false;
		} else if (cbuf[i] == '<') {
			skip = true;
		} else if (nbuf > 0 && outbuf[nbuf-1] == '\n' && cbuf[i] == ' ') {
		} else {
			AppendChar (outbuf, nbuflen, cbuf[i], nbuf++);
		}
	}
	AppendChar (outbuf, nbuflen, '\0', nbuf++);

	// 3. perform subsitutions of known html symbols
	const int nsympair = 5;
	ReplacementPair sympair[nsympair] = {
		{"&gt;", ">"},
		{"&lt;", "<"},
		{"&ge;", ">="},
		{"&le;", "<="},
		{"&amp;", "\001"}
	};
	str = outbuf;
	delete []outbuf;
	for (i = 0; i < nsympair; i++) {
		while ((p = str.find (sympair[i].src) ) != std::string::npos)
			str.replace (p, strlen(sympair[i].src), sympair[i].tgt, strlen(sympair[i].tgt));
	}
	cbuf = str.c_str();

	// 4. remove all remaining sybols
	nbuf = 0, nbuflen = 256;
	outbuf = new char[nbuflen];
	skip = false;
	for (i = 0; cbuf[i]; i++) {
		if (skip) {
			if (cbuf[i] == ';') skip = false;
		} else if (cbuf[i] == '&') {
			skip = true;
		} else if (cbuf[i] == '\001') { // replace the '&' placeholder
			AppendChar (outbuf, nbuflen, '&', nbuf++);
		} else {
			AppendChar (outbuf, nbuflen, cbuf[i], nbuf++);
		}
	}
	AppendChar (outbuf, nbuflen, '\0', nbuf++);

	*pbuf = outbuf;
}

std::string DlgLaunchpad::GetScenarioDescription()
{
    std::string key = !m_SelectedDirectory.empty() ? m_SelectedDirectory : m_SelectedScenario;
    if (key == m_cachedDescKey) {
        return m_cachedDescText;
    }
    m_cachedDescKey = key;
    m_cachedDescText.clear();

    std::string path;
    if (!m_SelectedDirectory.empty()) {
        path = m_SelectedDirectory + "/Description.txt";
    } else if (!m_SelectedScenario.empty()) {
        path = m_SelectedScenario;
    } else {
        return m_cachedDescText;
    }

    std::ifstream ifs(path, std::ios::binary);
    if (!ifs.is_open()) return m_cachedDescText;
    std::string content((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
    if (content.empty()) return m_cachedDescText;

    std::string desc = orbiter_utils::ScanFileDescFromString(content, "HYPERDESC");
    if (desc.empty()) {
        desc = orbiter_utils::ScanFileDescFromString(content, "DESC");
    }
    if (!desc.empty()) {
        m_cachedDescText = orbiter_utils::Html2TextSafe(desc.c_str());
    }
    return m_cachedDescText;
}

bool alphanum_sort (fs::path &i, fs::path &j) {
    return i < j;
}

struct CachedDirEntries {
    std::vector<fs::directory_entry> dirs;
    std::vector<fs::directory_entry> scns;
};
static std::map<std::string, CachedDirEntries> s_dirCache;

void DlgLaunchpad::DrawDir(const char *path) {
    if (!path) return;
    std::string key(path);
    auto it = s_dirCache.find(key);
    if (it == s_dirCache.end()) {
        CachedDirEntries entries;
        std::error_code ec;
        if (fs::exists(path, ec)) {
            for (const auto &entry : fs::directory_iterator(path, ec)) {
                if (ec) break;
                if (entry.is_directory(ec)) {
                    entries.dirs.push_back(entry);
                } else if (entry.path().extension() == ".scn") {
                    entries.scns.push_back(entry);
                }
            }
            auto byName = [](const fs::directory_entry &a, const fs::directory_entry &b) {
                return a.path().filename().string() < b.path().filename().string();
            };
            std::sort(entries.dirs.begin(), entries.dirs.end(), byName);
            std::sort(entries.scns.begin(), entries.scns.end(), byName);
        }
        it = s_dirCache.emplace(key, std::move(entries)).first;
    }

    const auto &cached = it->second;
    for (const auto &entry : cached.dirs) {
        std::string name = entry.path().filename().string();
        ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;
#ifdef __ANDROID__
        flags |= ImGuiTreeNodeFlags_OpenOnDoubleClick;
#endif
        if (m_SelectedDirectory == entry.path().string())
            flags |= ImGuiTreeNodeFlags_Selected;
        bool open = ImGui::TreeNodeEx(name.c_str(), flags);
        if (ImGui::IsItemClicked()) {
            m_SelectedDirectory = entry.path().string();
            m_SelectedScenario.clear();
        }
        if (open) {
            DrawDir(entry.path().string().c_str());
            ImGui::TreePop();
        }
    }
    for (const auto &entry : cached.scns) {
        std::string name = entry.path().stem().string();
        ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_SpanAvailWidth;
        if (m_SelectedScenario == entry.path().string())
            flags |= ImGuiTreeNodeFlags_Selected;
        ImGui::TreeNodeEx(name.c_str(), flags);
        if (ImGui::IsItemClicked()) {
            m_SelectedScenario = entry.path().string();
            m_SelectedDirectory.clear();
        }
    }
}
void DlgLaunchpad::DrawParameters() {
    ImGui::Text("DrawParameters");
}
void DlgLaunchpad::DrawVisualEffects() {
    ImGui::Text("DrawVisualEffects");
}

void DlgLaunchpad::DrawModules() {
    std::vector<std::string> moduleFiles;
    if (!fs::exists("Modules/Plugin")) {
        ImGui::TextDisabled("No optional plugin modules directory found.");
        return;
    }

    for (auto &file : fs::directory_iterator("Modules/Plugin")) {
        if(file.path().extension() == ".so") {
            moduleFiles.push_back(file.path().stem().c_str() + 3);
        }
    }

    std::sort(moduleFiles.begin(), moduleFiles.end());

    Config *pCfg = g_pOrbiter->Cfg();
    for (auto &filename : moduleFiles) {

        bool checked = pCfg->HasModule(filename.c_str());

        if(ImGui::Checkbox(filename.c_str(), &checked)) {
            if(checked) {
                pCfg->AddModule(filename.c_str());
				if(filename.c_str() == pCfg->m_videoPlugin) {
					oapiAddNotification(OAPINOTIF_INFO, "Changing video plugin requires a restart",filename.c_str());
				} else {
					g_pOrbiter->LoadModule ("Modules/Plugin", filename.c_str(), false);
				}
			} else {
                pCfg->DelModule(filename.c_str());
				if(filename.c_str() == pCfg->m_videoPlugin) {
					oapiAddNotification(OAPINOTIF_INFO, "Changing video plugin requires a restart",filename.c_str());
				} else {
					g_pOrbiter->UnloadModule (filename.c_str());
				}
			}
        }
    }
}

void DlgLaunchpad::DrawJoystick() {
    InputController::DrawEditor(false);
}

void DlgLaunchpad::DrawAbout() {
    const char aboutText[] = u8R"(
## xorbiter
[xorbiter](https://github.com/TheGondos/orbiter) is a linux port of the [Orbiter Space Flight Simulator](http://orbit.medphys.ucl.ac.uk/) forked from its [github repo](https://github.com/orbitersim/orbiter).
More information can be found on the [Orbiter forum](https://www.orbiter-forum.com/threads/linux-playground.40476/).

## Credits
* [Orbiter](https://github.com/orbitersim/orbiter) : *a spaceflight simulator based on Newtonian mechanics* by Dr Martin Schweiger
* [Dear ImGui](https://github.com/ocornut/imgui) : *a bloat-free graphical user interface library for C++* by Omar Cornut
* [md4c](https://github.com/mity/md4c) : *Markdown for C* by Martin Mitáš
* [imgui_md](https://github.com/mekhontsev/imgui_md) : *Markdown renderer for Dear ImGui* by Dmitry Mekhontsev
* [imgui-node-editor](https://github.com/thedmd/imgui-node-editor) : *Node Editor in ImGui* by Michał Cichoń
* [imgui-knobs](https://github.com/altschuler/imgui-knobs) : knobs widget by Simon Altschuler
* [libnsbmp](https://www.netsurf-browser.org/projects/libnsbmp/) : *BMP Decoding Library* from the [NetSurf](https://www.netsurf-browser.org/) project
* [GLFW](https://www.glfw.org/) : *An OpenGL Library*
* [imgui-notify](https://github.com/patrickcjk/imgui-notify) : *a (very) simple notification wrapper for Dear ImGui* by Deathstroke aka patrickcjk
* [Font Awesome](https://fontawesome.com/) : icon library
* [nanovg](https://github.com/memononen/nanovg) : *2D vector drawing library on top of OpenGL* by Mikko Mononen
* [SOIL2](https://github.com/alelievr/SOIL2) : *Simple OpenGL Image Library 2* originally from [Martín Lucas Golini](https://github.com/SpartanJ/soil2) and forked by Antoine Lelievre
* [lua-5.1.5](https://www.lua.org/) : *a powerful, efficient, lightweight, embeddable scripting language* by [PUC-Rio](https://www.puc-rio.br/index.html)
* [glad](https://github.com/Dav1dde/glad) : *GL/GLES/EGL/GLX/WGL Loader-Generator based on the official specs* by David Herberth
* [SDL_GameControllerDB](https://github.com/gabomdq/SDL_GameControllerDB) : database of game controller mappings by Gabriel Jacobo

## Addons
In the interest of having some more variety, several add-ons are made compatible with this linux build.
* [AeroBrakeMFD](https://www.orbiter-forum.com/resources/aerobrakemfd.1171/) by Jarmo Nikkanen
* [Deepstar](https://www.orbiter-forum.com/threads/deepstar-development.26879/) by Alain Hosking and Abdullah Radwan
* [G42-200](https://www.orbiter-forum.com/showthread.php?t=41302) by Abdullah Radwan
* [NASSP](https://nassp.space/index.php/Main_Page) by the NASSP team
* [UCSO](https://www.orbiter-forum.com/threads/ucso-development-thread.37374/) by Abdullah Radwan
* [XRVessels](https://github.com/dbeachy1/XRVessels) by Doug Beachy

If you have any feedback or feel that you have been mispresented in the credits, please do leave a message in [the orbiter forum](https://www.orbiter-forum.com/threads/linux-playground.40476/) or file a PR in the github project to remedy the situation.

## License
In keeping with the spirit of Orbiter, every file residing inside the main git repo (i.e. not a submodule) is licensed under the MIT license unless stated otherwise into the file itself.

Addons present as submodules may be licensed under different terms so beware : if you want to package xorbiter along with these addons and redistribute the result, you will need to do so under a license complying with everyone of them (GPLv3 will most likely be the result).

)";

	static my_markdown s_printer;

    ImGuiWindowFlags window_flags = ImGuiWindowFlags_HorizontalScrollbar;
    ImGui::BeginChild("Child", ImVec2(ImGui::GetContentRegionAvail().x, ImGui::GetContentRegionAvail().y), true, window_flags);

	s_printer.print(aboutText, aboutText + sizeof(aboutText));

    ImGui::EndChild();
}

bool DlgLaunchpad::RegisterExtraItem(LaunchpadItem *item, const char *category) {
	m_extraItems.emplace(std::make_pair(std::string(category), item));
	return true;
}
bool DlgLaunchpad::UnregisterExtraItem(LaunchpadItem *item) {
	for(auto &kv: m_extraItems) {
		auto items = m_extraItems.equal_range(kv.first);
		for (auto it = items.first; it != items.second; ) {
			if (it->second == item) {
				it = m_extraItems.erase(it);
				return true;
			} else {
				++it;
			}
		}
	}
	return false;
}
