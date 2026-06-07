#include "MyPathsRenderer.h"
#include "MyPathsEngine.h"

#include <mq/Plugin.h>
#include "mq/base/String.h"
#include <imgui/imgui.h>

#include <string>
#include <vector>

namespace
{
    const char* kModeNames[] = { "Normal", "Loop", "Reverse", "Reverse Loop", "Ping Pong", "Single" };
    const char* kChainTypes[] = { "Normal", "Loop", "Reverse", "PingPong" };

    void ModeToFlags(int modeIdx, bool& loop, bool& reverse, bool& pingpong, bool& single)
    {
        loop = reverse = pingpong = single = false;
        switch (modeIdx)
        {
        case 1: loop = true; break;
        case 2: reverse = true; break;
        case 3: loop = true; reverse = true; break;
        case 4: pingpong = true; break;
        case 5: single = true; break;
        default: break;
        }
    }

    ImVec4 StatusColor(const std::string& status)
    {
        if (mq::ci_find_substr(status, "Idle") != -1)
        {
            return ImVec4(0.0f, 1.0f, 1.0f, 1.0f);
        }
        if (mq::ci_find_substr(status, "Arrived") != -1)
        {
            return ImVec4(0.3f, 1.0f, 0.3f, 1.0f);
        }
        if (mq::ci_find_substr(status, "Recording") != -1)
        {
            return ImVec4(0.3f, 1.0f, 0.3f, 1.0f);
        }
        if (mq::ci_find_substr(status, "Interrupt") != -1)
        {
            return ImVec4(1.0f, 0.4f, 0.4f, 1.0f);
        }
        if (mq::ci_find_substr(status, "Paused") != -1)
        {
            return ImVec4(1.0f, 0.6f, 0.2f, 1.0f);
        }
        if (mq::ci_find_substr(status, "Waiting") != -1)
        {
            return ImVec4(1.0f, 0.6f, 0.2f, 1.0f);
        }
        if (mq::ci_find_substr(status, "Nav to WP") != -1)
        {
            return ImVec4(1.0f, 1.0f, 0.2f, 1.0f);
        }
        return ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
    }

    std::string NavTypeLabel(MyPathsEngine& engine)
    {
        if (!engine.navActiveRequested && !engine.chainActive)
        {
            return "None";
        }
        if (engine.doPingPong)
        {
            return "Ping Pong";
        }
        if (engine.doSingle)
        {
            return "Single";
        }
        if (engine.doLoop)
        {
            return fmt::format("Loop ({})", engine.loopCount);
        }
        return "Normal";
    }
}

void MyPathsRenderer::RenderMainWindow(MyPathsEngine& engine)
{
    if (!engine.showMainWindow)
    {
        return;
    }

    ImGuiWindowFlags flags = ImGuiWindowFlags_None;
    if (engine.settings.locked)
    {
        flags |= ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize;
    }
    if (engine.settings.autoSize)
    {
        flags |= ImGuiWindowFlags_AlwaysAutoResize;
    }

    ImGui::SetNextWindowSize(ImVec2(560, 600), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("MyPaths##Main", &engine.showMainWindow, flags))
    {
        ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * engine.settings.scale);

        ImGui::TextColored(StatusColor(engine.status), "%s", engine.status.c_str());
        ImGui::Separator();

        if (ImGui::BeginTabBar("##MyPathsTabs"))
        {
            if (ImGui::BeginTabItem("Path"))
            {
                DrawPathTab(engine);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Waypoints"))
            {
                DrawWaypointTab(engine);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Settings"))
            {
                DrawSettings(engine);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Interrupts"))
            {
                DrawInterrupts(engine);
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }

        ImGui::PopFont();
    }
    ImGui::End();
}

void MyPathsRenderer::DrawPathTab(MyPathsEngine& engine)
{
    std::string zone = engine.CurrentZone();
    ImGui::Text("Zone: %s", zone.empty() ? "Unknown" : zone.c_str());
    if (!engine.m_navLoaded)
    {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "[MQ2Nav not loaded]");
    }

    ImGui::Separator();

    auto zit = engine.paths.find(zone);

    const char* preview = engine.selectedPath.empty() ? "<select path>" : engine.selectedPath.c_str();
    if (ImGui::BeginCombo("Path", preview))
    {
        if (zit != engine.paths.end())
        {
            for (const auto& [name, wps] : zit->second)
            {
                bool selected = (name == engine.selectedPath);
                if (ImGui::Selectable(name.c_str(), selected))
                {
                    engine.selectedPath = name;
                }
                if (selected)
                {
                    ImGui::SetItemDefaultFocus();
                }
            }
        }
        ImGui::EndCombo();
    }

    ImGui::InputText("##NewPath", m_newPathName, sizeof(m_newPathName));
    ImGui::SameLine();
    if (ImGui::Button("Create") && m_newPathName[0] != '\0')
    {
        engine.CreatePath(m_newPathName);
        engine.selectedPath = m_newPathName;
        m_newPathName[0] = '\0';
    }

    if (!engine.selectedPath.empty())
    {
        ImGui::SameLine();
        if (ImGui::Button("Delete"))
        {
            engine.DeletePath(engine.selectedPath);
            engine.selectedPath.clear();
        }
        ImGui::SameLine();
        if (ImGui::Button("Clear"))
        {
            engine.ClearPath(engine.selectedPath);
        }

        ImGui::InputText("##CopyName", m_copyPathName, sizeof(m_copyPathName));
        ImGui::SameLine();
        if (ImGui::Button("Copy To") && m_copyPathName[0] != '\0')
        {
            engine.CopyPath(engine.selectedPath, m_copyPathName);
            m_copyPathName[0] = '\0';
        }
    }

    ImGui::Separator();
    DrawNavControls(engine);

    ImGui::Separator();
    DrawChainSection(engine);
}

void MyPathsRenderer::DrawNavControls(MyPathsEngine& engine)
{
    ImGui::SetNextItemWidth(160.0f);
    ImGui::Combo("Mode", &m_modeIdx, kModeNames, IM_ARRAYSIZE(kModeNames));
    ImGui::SameLine();
    ImGui::Checkbox("Start at closest", &m_startClosest);

    bool hasPath = !engine.selectedPath.empty();

    if (!engine.navActiveRequested && !engine.chainActive)
    {
        if (ImGui::Button("Start") && hasPath)
        {
            bool loop, reverse, pingpong, single;
            ModeToFlags(m_modeIdx, loop, reverse, pingpong, single);
            engine.StartPath(engine.selectedPath, loop, reverse, pingpong, single, m_startClosest);
        }
    }
    else
    {
        if (ImGui::Button("Stop"))
        {
            engine.StopNav();
        }
        ImGui::SameLine();
        if (!engine.paused)
        {
            if (ImGui::Button("Pause"))
            {
                engine.PauseNav();
            }
        }
        else
        {
            if (ImGui::Button("Resume"))
            {
                engine.ResumeNav(0);
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Back WP"))
        {
            engine.ResumeNav(-1);
        }
        ImGui::SameLine();
        if (ImGui::Button("Next WP"))
        {
            engine.ResumeNav(1);
        }
    }
}

void MyPathsRenderer::DrawChainSection(MyPathsEngine& engine)
{
    ImGui::SeparatorText("Chain");

    bool hasPath = !engine.selectedPath.empty();
    if (hasPath)
    {
        if (ImGui::Button("Add Selected Path to Chain"))
        {
            engine.AddToChain(engine.CurrentZone(), engine.selectedPath, "Normal");
        }
    }

    if (!engine.chain.empty())
    {
        ImGui::Checkbox("Loop Chain", &engine.chainLoop);
        ImGui::SameLine();
        if (!engine.chainActive)
        {
            if (ImGui::Button("Start Chain"))
            {
                engine.StartChain();
            }
        }
        else
        {
            if (ImGui::Button("Stop Chain"))
            {
                engine.StopNav();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Clear Chain"))
        {
            engine.ClearChain();
        }

        ImGui::SetNextItemWidth(120.0f);
        ImGui::InputTextWithHint("##ChainName", "Chain Name", m_chainSaveName, sizeof(m_chainSaveName));
        ImGui::SameLine();
        if (ImGui::Button("Save Chain") && m_chainSaveName[0] != '\0')
        {
            engine.SaveChainAs(m_chainSaveName);
            m_chainSaveName[0] = '\0';
        }
    }

    const char* chainPreview = m_selectedSavedChain.empty() ? "<saved chains>" : m_selectedSavedChain.c_str();
    ImGui::SetNextItemWidth(120.0f);
    if (ImGui::BeginCombo("##SavedChains", chainPreview))
    {
        for (const auto& [name, entries] : engine.savedChains)
        {
            bool selected = (name == m_selectedSavedChain);
            if (ImGui::Selectable(name.c_str(), selected))
            {
                m_selectedSavedChain = name;
            }
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (ImGui::Button("Load") && !m_selectedSavedChain.empty())
    {
        engine.LoadSavedChain(m_selectedSavedChain);
    }
    ImGui::SameLine();
    if (ImGui::Button("Delete##Chain") && !m_selectedSavedChain.empty())
    {
        engine.DeleteSavedChain(m_selectedSavedChain);
        m_selectedSavedChain.clear();
    }

    int pendingRemove = -1;
    int pendingMoveIndex = -1;
    int pendingMoveDir = 0;

    for (int i = 0; i < static_cast<int>(engine.chain.size()); ++i)
    {
        ChainEntry& e = engine.chain[i];
        ImGui::PushID(i);

        int typeIdx = 0;
        for (int t = 0; t < IM_ARRAYSIZE(kChainTypes); ++t)
        {
            if (e.type == kChainTypes[t])
            {
                typeIdx = t;
                break;
            }
        }
        ImGui::SetNextItemWidth(90.0f);
        if (ImGui::Combo("##Type", &typeIdx, kChainTypes, IM_ARRAYSIZE(kChainTypes)))
        {
            engine.SetChainType(i, kChainTypes[typeIdx]);
        }

        ImGui::SameLine();
        bool current = engine.chainActive && i == engine.curChainIndex;
        ImVec4 col = current ? ImVec4(1.0f, 1.0f, 0.2f, 1.0f) : ImVec4(0.3f, 1.0f, 0.3f, 1.0f);
        ImGui::TextColored(col, "%s : %s", e.zone.c_str(), e.path.c_str());

        ImGui::SameLine();
        if (ImGui::SmallButton("Up"))
        {
            pendingMoveIndex = i;
            pendingMoveDir = -1;
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Dn"))
        {
            pendingMoveIndex = i;
            pendingMoveDir = 1;
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("X"))
        {
            pendingRemove = i;
        }

        ImGui::PopID();
    }

    if (pendingRemove >= 0)
    {
        engine.RemoveChainEntry(pendingRemove);
    }
    else if (pendingMoveIndex >= 0)
    {
        engine.MoveChainEntry(pendingMoveIndex, pendingMoveDir);
    }
}

void MyPathsRenderer::DrawWaypointTab(MyPathsEngine& engine)
{
    MyPathsSettings& s = engine.settings;
    bool changed = false;

    bool autoRec = engine.autoRecord;
    if (ImGui::Checkbox("Auto Record", &autoRec))
    {
        engine.autoRecord = autoRec;
    }
    ImGui::SameLine();
    if (ImGui::Button("Record Now") && !engine.selectedPath.empty())
    {
        engine.RecordWaypoint(engine.selectedPath);
    }

    ImGui::SetNextItemWidth(120.0f);
    changed |= ImGui::InputInt("Record Delay (s)", &s.recordDelay);
    ImGui::SetNextItemWidth(120.0f);
    changed |= ImGui::InputInt("Record Min Dist", &s.recordMinDist);
    ImGui::SetNextItemWidth(120.0f);
    changed |= ImGui::InputInt("Stop Distance", &s.stopDistance);
    ImGui::SetNextItemWidth(120.0f);
    changed |= ImGui::InputInt("Global WP Pause (s)", &s.pauseStops);

    if (s.stopDistance < 1)
    {
        s.stopDistance = 1;
    }
    if (s.pauseStops < 0)
    {
        s.pauseStops = 0;
    }
    if (s.recordDelay < 1)
    {
        s.recordDelay = 1;
    }
    if (s.recordMinDist < 1)
    {
        s.recordMinDist = 1;
    }

    if (changed)
    {
        engine.SaveCharacterSettings();
    }

    ImGui::Separator();
    DrawWaypointTable(engine);
}

void MyPathsRenderer::DrawWaypointTable(MyPathsEngine& engine)
{
    if (engine.selectedPath.empty())
    {
        ImGui::TextDisabled("No path selected (Path tab).");
        return;
    }

    std::string zone = engine.CurrentZone();
    WaypointList* wps = engine.GetWaypoints(zone, engine.selectedPath);
    if (!wps || wps->empty())
    {
        ImGui::TextDisabled("Path has no waypoints. Use 'Record Now' or 'Auto Record'.");
        return;
    }

    int pendingRemove = -1;
    int pendingUpdate = -1;
    int pendingMoveStep = -1;
    int pendingMoveDir = 0;
    bool dirty = false;

    ImGuiTableFlags tableFlags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg
        | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable
        | ImGuiTableFlags_Hideable | ImGuiTableFlags_Reorderable;

    if (ImGui::BeginTable("##Waypoints", 8, tableFlags, ImVec2(0.0f, 260.0f)))
    {
        ImGui::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed, 32.0f);
        ImGui::TableSetupColumn("Location");
        ImGui::TableSetupColumn("Delay");
        ImGui::TableSetupColumn("Command");
        ImGui::TableSetupColumn("Door");
        ImGui::TableSetupColumn("DoorR");
        ImGui::TableSetupColumn("Loc");
        ImGui::TableSetupColumn("Order");
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableHeadersRow();

        for (Waypoint& wp : *wps)
        {
            ImGui::PushID(wp.step);
            ImGui::TableNextRow();

            ImGui::TableNextColumn();
            ImGui::Text("%d", wp.step);

            ImGui::TableNextColumn();
            ImGui::Text("%.1f, %.1f, %.1f", wp.y, wp.x, wp.z);

            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(70.0f);
            if (ImGui::InputInt("##delay", &wp.delay, 0, 0))
            {
                if (wp.delay < 0)
                {
                    wp.delay = 0;
                }
            }
            if (ImGui::IsItemDeactivatedAfterEdit())
            {
                dirty = true;
            }

            ImGui::TableNextColumn();
            char cmdBuf[256] = {};
            strncpy_s(cmdBuf, sizeof(cmdBuf), wp.cmd.c_str(), _TRUNCATE);
            ImGui::SetNextItemWidth(160.0f);
            if (ImGui::InputText("##cmd", cmdBuf, sizeof(cmdBuf)))
            {
                wp.cmd = cmdBuf;
            }
            if (ImGui::IsItemDeactivatedAfterEdit())
            {
                dirty = true;
            }

            ImGui::TableNextColumn();
            if (ImGui::Checkbox("##door", &wp.door))
            {
                dirty = true;
            }

            ImGui::TableNextColumn();
            if (ImGui::Checkbox("##doorRev", &wp.doorRev))
            {
                dirty = true;
            }

            ImGui::TableNextColumn();
            if (ImGui::SmallButton("Set"))
            {
                pendingUpdate = wp.step;
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("X"))
            {
                pendingRemove = wp.step;
            }

            ImGui::TableNextColumn();
            if (ImGui::SmallButton("Up"))
            {
                pendingMoveStep = wp.step;
                pendingMoveDir = -1;
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Dn"))
            {
                pendingMoveStep = wp.step;
                pendingMoveDir = 1;
            }

            ImGui::PopID();
        }

        ImGui::EndTable();
    }

    if (pendingRemove >= 0)
    {
        engine.RemoveWaypoint(engine.selectedPath, pendingRemove);
    }
    else if (pendingUpdate >= 0)
    {
        engine.UpdateWaypointToCurrentLoc(engine.selectedPath, pendingUpdate);
    }
    else if (pendingMoveStep >= 0)
    {
        engine.MoveWaypoint(engine.selectedPath, pendingMoveStep, pendingMoveDir);
    }
    else if (dirty)
    {
        engine.PersistPath(engine.selectedPath);
    }
}

void MyPathsRenderer::DrawSettings(MyPathsEngine& engine)
{
    MyPathsSettings& s = engine.settings;
    bool changed = false;

    ImGui::SetNextItemWidth(120.0f);
    if (ImGui::SliderFloat("Scale", &s.scale, 0.5f, 2.0f, "%.2f"))
    {
        changed = true;
    }

    if (ImGui::Checkbox("Lock Window", &s.locked))
    {
        changed = true;
    }
    ImGui::SameLine();
    if (ImGui::Checkbox("Auto Size", &s.autoSize))
    {
        changed = true;
    }

    if (ImGui::Checkbox("Show Status Window", &s.showStatusWindow))
    {
        changed = true;
    }

    if (changed)
    {
        engine.SaveCharacterSettings();
    }
}

void MyPathsRenderer::DrawInterrupts(MyPathsEngine& engine)
{
    MyPathsSettings& s = engine.settings;
    bool changed = false;

    changed |= ImGui::Checkbox("Enable Interrupts", &s.interruptsOn);

    ImGui::SetNextItemWidth(120.0f);
    changed |= ImGui::InputInt("Resume Delay (s)", &s.interruptDelay);
    ImGui::SetNextItemWidth(120.0f);
    changed |= ImGui::InputInt("Invis Delay (s)", &s.invisDelay);
    if (s.interruptDelay < 0)
    {
        s.interruptDelay = 0;
    }
    if (s.invisDelay < 0)
    {
        s.invisDelay = 0;
    }

    ImGui::Separator();
    ImGui::TextDisabled("Pause navigation for:");

    struct Toggle
    {
        const char* label;
        bool*       val;
    };
    const Toggle flags[] = {
        { "Combat", &s.stopForCombat },   { "XTarget", &s.stopForXtarget },
        { "Casting", &s.stopForCasting }, { "Sitting", &s.stopForSitting },
        { "Mez", &s.stopForMez },         { "Root", &s.stopForRoot },
        { "Fear", &s.stopForFear },       { "Charm", &s.stopForCharm },
        { "Looting", &s.stopForLoot },    { "GM", &s.stopForGM },
        { "Lost Invis", &s.stopForInvis },{ "Lost Dbl Invis", &s.stopForDblInvis },
    };

    if (ImGui::BeginTable("##InterruptFlags", 4, ImGuiTableFlags_SizingStretchSame))
    {
        for (const Toggle& f : flags)
        {
            ImGui::TableNextColumn();
            changed |= ImGui::Checkbox(f.label, f.val);
        }
        ImGui::EndTable();
    }

    ImGui::Separator();
    ImGui::TextDisabled("Group / Raid:");

    if (ImGui::BeginTable("##WatchFlags", 4, ImGuiTableFlags_SizingStretchSame))
    {
        ImGui::TableNextColumn(); changed |= ImGui::Checkbox("Group Watch", &s.groupWatch);
        ImGui::TableNextColumn(); changed |= ImGui::Checkbox("Raid Watch", &s.raidWatch);
        ImGui::TableNextColumn(); changed |= ImGui::Checkbox("Party Corpse", &s.stopForPartyCorpse);
        ImGui::TableNextColumn(); changed |= ImGui::Checkbox("Raid Corpse", &s.stopForRaidCorpse);
        ImGui::EndTable();
    }

    const char* watchTypes[] = { "None", "All", "Healer", "Self" };
    int watchIdx = 0;
    for (int i = 0; i < IM_ARRAYSIZE(watchTypes); ++i)
    {
        if (s.watchType == watchTypes[i])
        {
            watchIdx = i;
            break;
        }
    }
    ImGui::SetNextItemWidth(120.0f);
    if (ImGui::Combo("Watch Type", &watchIdx, watchTypes, IM_ARRAYSIZE(watchTypes)))
    {
        s.watchType = watchTypes[watchIdx];
        changed = true;
    }

    ImGui::SetNextItemWidth(120.0f);
    changed |= ImGui::InputInt("Watch Health %", &s.watchHealth);
    ImGui::SetNextItemWidth(120.0f);
    changed |= ImGui::InputInt("Watch Mana %", &s.watchMana);
    ImGui::SetNextItemWidth(120.0f);
    changed |= ImGui::InputInt("Raid Watch Health %", &s.raidWatchHealth);

    auto clampPct = [](int& v)
    {
        if (v < 0)
        {
            v = 0;
        }
        if (v > 100)
        {
            v = 100;
        }
    };
    clampPct(s.watchHealth);
    clampPct(s.watchMana);
    clampPct(s.raidWatchHealth);
    if (s.groupDist < 0)
    {
        s.groupDist = 0;
    }
    if (s.raidDist < 0)
    {
        s.raidDist = 0;
    }

    changed |= ImGui::Checkbox("Stop for Group Distance", &s.stopForGroupDist);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(100.0f);
    changed |= ImGui::InputInt("##GroupDist", &s.groupDist);

    changed |= ImGui::Checkbox("Stop for Raid Distance", &s.stopForRaidDist);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(100.0f);
    changed |= ImGui::InputInt("##RaidDist", &s.raidDist);

    ImGui::SetNextItemWidth(100.0f);
    changed |= ImGui::InputInt("Corpse Distance", &s.corpseDist);
    if (s.corpseDist < 1)
    {
        s.corpseDist = 1;
    }

    if (changed)
    {
        engine.SaveCharacterSettings();
    }
}

void MyPathsRenderer::DrawStatusContent(MyPathsEngine& engine)
{
    const ImVec4 kLabel = ImVec4(0.65f, 0.65f, 0.65f, 1.0f);
    const ImVec4 kCyan = ImVec4(0.0f, 1.0f, 1.0f, 1.0f);
    const ImVec4 kGreen = ImVec4(0.3f, 1.0f, 0.3f, 1.0f);
    const ImVec4 kYellow = ImVec4(1.0f, 1.0f, 0.2f, 1.0f);
    const ImVec4 kWhite = ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
    const ImVec4 kGray = ImVec4(0.6f, 0.6f, 0.6f, 1.0f);

    auto field = [&](const char* label, const ImVec4& valColor, const std::string& value)
    {
        ImGui::TextColored(kLabel, "%s:", label);
        ImGui::SameLine();
        ImGui::TextColored(valColor, "%s", value.c_str());
    };

    std::string zone = engine.CurrentZone();
    field("Zone", kCyan, zone.empty() ? "Unknown" : zone);
    field("Path", kGreen, engine.selectedPath.empty() ? "None" : engine.selectedPath);

    if (pLocalPlayer)
    {
        field("Loc", kWhite, fmt::format("{:.1f}, {:.1f}, {:.1f}", pLocalPlayer->Y, pLocalPlayer->X, pLocalPlayer->Z));
    }

    ImGui::TextColored(kLabel, "Type:");
    ImGui::SameLine();
    ImGui::TextColored(kCyan, "%s", NavTypeLabel(engine).c_str());
    ImGui::SameLine();
    ImGui::TextColored(kLabel, "Reverse:");
    ImGui::SameLine();
    ImGui::TextColored(engine.doReverse ? kGreen : kGray, "%s", engine.doReverse ? "Yes" : "No");

    if (engine.navActiveRequested && !engine.sortedWaypoints.empty())
    {
        int total = static_cast<int>(engine.sortedWaypoints.size());
        field("Waypoint", kYellow, fmt::format("{} / {}", engine.currentStepIndex + 1, total));
    }

    if (engine.chainActive)
    {
        field("Chain", kCyan, fmt::format("entry {} / {}{}", engine.curChainIndex + 1,
            static_cast<int>(engine.chain.size()), engine.chainLoop ? " (loop)" : ""));
    }

    if (engine.navActiveRequested || engine.chainActive)
    {
        int secs = engine.ElapsedSeconds();
        field("Elapsed", kWhite, fmt::format("{}:{:02d}", secs / 60, secs % 60));
    }

    ImGui::Separator();
    ImGui::TextColored(StatusColor(engine.status), "%s", engine.status.c_str());
}

void MyPathsRenderer::RenderStatusWindow(MyPathsEngine& engine)
{
    ImGui::SetNextWindowSize(ImVec2(260, 0), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowBgAlpha(0.70f);

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize;
    if (ImGui::Begin("MyPaths Status##Status", &engine.settings.showStatusWindow, flags))
    {
        ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * engine.settings.scale);
        DrawStatusContent(engine);
        ImGui::PopFont();
    }
    ImGui::End();
}

void MyPathsRenderer::RenderSettingsPanel(MyPathsEngine& engine)
{
    DrawSettings(engine);
}
