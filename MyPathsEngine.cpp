#include "MyPathsEngine.h"
#include "MyPathsDatabase.h"
#include "Nav_PluginAPI.h"
#include "ChatBridge.h"

#include <mq/Plugin.h>
#include "mq/base/String.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>

MyPathsEngine* g_pathsEngine = nullptr;

void MyPathsEngine::Initialize()
{
    database = std::make_unique<MyPathsDatabase>();

    dbPath = fmt::format("{}\\MQMyPaths\\MyPaths.db", gPathConfig);
    std::filesystem::path dbDir = std::filesystem::path(dbPath).parent_path();
    std::filesystem::create_directories(dbDir);

    bool freshDb = !std::filesystem::exists(dbPath);
    if (freshDb)
    {
        std::string luaDbPath = fmt::format("{}\\MyUI\\MyPaths\\MyPaths.db", gPathConfig);
        if (std::filesystem::exists(luaDbPath))
        {
            std::error_code ec;
            std::filesystem::copy_file(luaDbPath, dbPath, ec);
            if (!ec)
            {
                mypaths::Output("\ag[MyPaths]\ax Imported existing path database from Lua MyPaths.");
            }
        }
    }

    database->Open(dbPath);
    database->InitSchema();
    database->LoadAllPaths(paths);

    if (freshDb)
    {
        ImportLuaChains(fmt::format("{}\\MyUI\\MyPaths\\MyPaths_Chains.lua", gPathConfig));
    }

    database->LoadAllChains(savedChains);

    RefreshNavApi();
}

void MyPathsEngine::Shutdown()
{
    StopNav();

    if (!charName.empty())
    {
        SaveCharacterSettings();
    }

    if (database)
    {
        database->Close();
    }
}

bool MyPathsEngine::RefreshNavApi()
{
    m_navLoaded = IsPluginLoaded("MQ2Nav");
    if (m_navLoaded)
    {
        m_nav = static_cast<nav::NavAPI*>(GetPluginInterface("MQ2Nav"));
    }
    else
    {
        m_nav = nullptr;
    }
    return m_navLoaded && m_nav != nullptr;
}

bool MyPathsEngine::IsNavReady(bool warn)
{
    if (!m_navLoaded || !m_nav)
    {
        if (warn)
        {
            mypaths::Output("\ar[MyPaths]\ax MQ2Nav is not loaded. Load it with \at/plugin MQ2Nav\ax to navigate.");
        }
        return false;
    }

    if (!m_nav->IsNavMeshLoaded())
    {
        if (warn)
        {
            mypaths::Output("\ar[MyPaths]\ax No navigation mesh is loaded for this zone.");
        }
        return false;
    }

    return true;
}

std::string MyPathsEngine::CurrentZone() const
{
    if (pZoneInfo && pZoneInfo->ShortName[0] != '\0')
    {
        return pZoneInfo->ShortName;
    }
    return "";
}

WaypointList* MyPathsEngine::GetWaypoints(const std::string& zone, const std::string& pathName)
{
    auto zit = paths.find(zone);
    if (zit == paths.end())
    {
        return nullptr;
    }
    auto pit = zit->second.find(pathName);
    if (pit == zit->second.end())
    {
        return nullptr;
    }
    return &pit->second;
}

void MyPathsEngine::ReloadPaths()
{
    if (database)
    {
        database->LoadAllPaths(paths);
    }
}

void MyPathsEngine::LoadCharacterSettings()
{
    if (!pLocalPlayer)
    {
        return;
    }

    std::string newChar = pLocalPlayer->Name;
    std::string newServer = GetServerShortName();

    if (newChar.empty() || newServer.empty())
    {
        return;
    }

    if (!charName.empty() && charName == newChar && serverName == newServer)
    {
        return;
    }

    charName = newChar;
    serverName = newServer;

    MyPathsSettings loaded;
    if (database->LoadSettings(serverName, charName, loaded))
    {
        settings = loaded;
    }
    else
    {
        settings = MyPathsSettings{};
        database->SaveSettings(serverName, charName, settings);
    }

    showMainWindow = settings.showMainWindow;
    m_lastSavedShowMain = showMainWindow;
}

void MyPathsEngine::SaveCharacterSettings()
{
    if (charName.empty() || !database)
    {
        return;
    }

    settings.showMainWindow = showMainWindow;
    database->SaveSettings(serverName, charName, settings);
    m_lastSavedShowMain = showMainWindow;
}

void MyPathsEngine::UnloadCharacterSettings()
{
    if (!charName.empty())
    {
        SaveCharacterSettings();
    }
    charName.clear();
    serverName.clear();
}

float MyPathsEngine::DistanceToWp(const Waypoint& wp) const
{
    if (!pLocalPlayer)
    {
        return 999999.0f;
    }
    float dy = pLocalPlayer->Y - wp.y;
    float dx = pLocalPlayer->X - wp.x;
    return std::sqrt(dy * dy + dx * dx);
}

int MyPathsEngine::FindClosestWaypointIndex(const WaypointList& wps) const
{
    int closestIdx = 0;
    float closest = 999999.0f;
    for (int i = 0; i < static_cast<int>(wps.size()); ++i)
    {
        float dist = DistanceToWp(wps[i]);
        if (dist < closest)
        {
            closest = dist;
            closestIdx = i;
        }
    }
    return closestIdx;
}

WaypointList MyPathsEngine::BuildSortedWaypoints(const std::string& pathName, bool reverseDir) const
{
    WaypointList result;
    auto zit = paths.find(navZone);
    if (zit == paths.end())
    {
        return result;
    }
    auto pit = zit->second.find(pathName);
    if (pit == zit->second.end())
    {
        return result;
    }

    result = pit->second;
    std::sort(result.begin(), result.end(), [reverseDir](const Waypoint& a, const Waypoint& b)
    {
        return reverseDir ? a.step > b.step : a.step < b.step;
    });
    return result;
}

void MyPathsEngine::IssueNavCommand(const Waypoint& wp)
{
    if (!m_nav)
    {
        return;
    }

    std::string command = fmt::format("locyxz {:.2f} {:.2f} {:.2f} dist={} log=off",
        wp.y, wp.x, wp.z, settings.stopDistance);
    m_nav->ExecuteNavCommand(command);

    m_lastIssueTime = std::chrono::steady_clock::now();
    status = fmt::format("Nav to WP #{}", wp.step);
}

void MyPathsEngine::ToggleDoor()
{
    DoCommand("/squelch /multiline ; /doortarget; /timed 15, /click left door; /timed 25, /doortarget clear");
}

void MyPathsEngine::StartPath(const std::string& pathName, bool loop, bool reverseDir, bool pingpong, bool single, bool startClosest)
{
    if (!IsNavReady(true))
    {
        return;
    }

    navZone = CurrentZone();

    WaypointList* wps = GetWaypoints(navZone, pathName);
    if (!wps || wps->empty())
    {
        mypaths::Output(fmt::format("\ar[MyPaths]\ax Path '{}' has no waypoints in this zone.", pathName));
        return;
    }

    selectedPath = pathName;
    doLoop = loop || pingpong;
    doReverse = reverseDir;
    doPingPong = pingpong;
    doSingle = single;

    sortedWaypoints = BuildSortedWaypoints(pathName, doReverse);
    currentStepIndex = startClosest ? FindClosestWaypointIndex(sortedWaypoints) : 0;

    navActiveRequested = true;
    paused = false;
    loopCount = 0;
    chainActive = false;
    chainWaitingZone = false;
    m_pathStartTime = std::chrono::steady_clock::now();
    state = NavState::NavStarting;

    mypaths::Output(fmt::format("\ag[MyPaths]\ax Navigating path '{}'{}{}.", pathName,
        doReverse ? " (reverse)" : "", doLoop ? " (loop)" : ""));
}

void MyPathsEngine::StopNav()
{
    navActiveRequested = false;
    paused = false;
    doSingle = false;
    chainActive = false;
    chainWaitingZone = false;
    state = NavState::Idle;
    status = "Idle";

    if (m_nav)
    {
        m_nav->ExecuteNavCommand("stop log=off");
    }
}

void MyPathsEngine::PauseNav()
{
    if (!navActiveRequested)
    {
        return;
    }
    paused = true;
    status = "Paused";
    if (m_nav)
    {
        m_nav->ExecuteNavCommand("stop log=off");
    }
}

void MyPathsEngine::ResumeNav(int stepDelta)
{
    if (!navActiveRequested || sortedWaypoints.empty())
    {
        return;
    }

    currentStepIndex += stepDelta;
    if (currentStepIndex < 0)
    {
        currentStepIndex = 0;
    }
    if (currentStepIndex >= static_cast<int>(sortedWaypoints.size()))
    {
        currentStepIndex = static_cast<int>(sortedWaypoints.size()) - 1;
    }

    paused = false;

    IssueNavCommand(sortedWaypoints[currentStepIndex]);
    state = NavState::NavToWp;
}

void MyPathsEngine::ProcessNavState()
{
    switch (state)
    {
    case NavState::Idle:
        return;

    case NavState::NavStarting:
    {
        if (sortedWaypoints.empty())
        {
            navActiveRequested = false;
            state = NavState::Idle;
            status = "Idle";
            return;
        }

        if (currentStepIndex < 0 || currentStepIndex >= static_cast<int>(sortedWaypoints.size()))
        {
            currentStepIndex = 0;
        }

        IssueNavCommand(sortedWaypoints[currentStepIndex]);
        state = NavState::NavToWp;
        break;
    }

    case NavState::NavToWp:
    {
        if (!navActiveRequested)
        {
            state = NavState::Idle;
            return;
        }

        if (!m_nav)
        {
            mypaths::Output("\ar[MyPaths]\ax MQ2Nav is no longer available. Stopping navigation.");
            StopNav();
            return;
        }

        if (currentStepIndex < 0 || currentStepIndex >= static_cast<int>(sortedWaypoints.size()))
        {
            navActiveRequested = false;
            state = NavState::Idle;
            status = "Idle";
            return;
        }

        const Waypoint& wp = sortedWaypoints[currentStepIndex];
        float dist = DistanceToWp(wp);
        bool active = m_nav->IsNavPathActive();

        auto sinceIssue = std::chrono::steady_clock::now() - m_lastIssueTime;
        bool settled = sinceIssue > std::chrono::milliseconds(250);

        if (dist <= settings.stopDistance && !active && settled)
        {
            state = NavState::ArrivedAtWp;
            return;
        }

        if (!active && dist > settings.stopDistance
            && sinceIssue > std::chrono::seconds(1))
        {
            IssueNavCommand(wp);
        }

        status = fmt::format("Nav to WP #{}  dist {:.1f}", wp.step, dist);
        break;
    }

    case NavState::ArrivedAtWp:
    {
        if (!navActiveRequested)
        {
            state = NavState::Idle;
            return;
        }

        Waypoint wp = sortedWaypoints[currentStepIndex];

        if (doSingle)
        {
            navActiveRequested = false;
            doSingle = false;
            loopCount = 0;
            status = "Idle - Arrived at destination";
            state = NavState::Idle;
            return;
        }

        if (!wp.cmd.empty())
        {
            if (mq::ci_find_substr(wp.cmd, "/mypaths stop") != -1)
            {
                navActiveRequested = false;
            }
            DoCommand(wp.cmd.c_str());
            if (!navActiveRequested)
            {
                state = NavState::Idle;
                return;
            }
        }

        if ((wp.door && !doReverse) || (wp.doorRev && doReverse))
        {
            ToggleDoor();
        }

        int pauseSecs = 0;
        if (wp.delay > 0)
        {
            pauseSecs = wp.delay;
        }
        else if (settings.pauseStops > 0)
        {
            pauseSecs = settings.pauseStops;
        }

        if (pauseSecs > 0)
        {
            m_pauseSeconds = pauseSecs;
            m_pauseStart = std::chrono::steady_clock::now();
            status = fmt::format("Paused {}s at WP #{}", pauseSecs, wp.step);
            state = NavState::WpPause;
        }
        else
        {
            state = NavState::NextWp;
        }
        break;
    }

    case NavState::WpPause:
    {
        if (!navActiveRequested)
        {
            state = NavState::Idle;
            return;
        }

        auto elapsed = std::chrono::steady_clock::now() - m_pauseStart;
        if (std::chrono::duration_cast<std::chrono::seconds>(elapsed).count() >= m_pauseSeconds)
        {
            state = NavState::NextWp;
        }
        break;
    }

    case NavState::NextWp:
    {
        if (!navActiveRequested)
        {
            state = NavState::Idle;
            return;
        }

        int nextIdx = currentStepIndex + 1;
        if (nextIdx >= static_cast<int>(sortedWaypoints.size()))
        {
            if (doLoop || doPingPong)
            {
                ++loopCount;
                bool flipped = false;
                if (doPingPong)
                {
                    doReverse = !doReverse;
                    flipped = true;
                }

                sortedWaypoints = BuildSortedWaypoints(selectedPath, doReverse);
                if (sortedWaypoints.empty())
                {
                    navActiveRequested = false;
                    state = NavState::Idle;
                    status = "Idle";
                    return;
                }

                currentStepIndex = (flipped && sortedWaypoints.size() > 1) ? 1 : 0;
                IssueNavCommand(sortedWaypoints[currentStepIndex]);
                state = NavState::NavToWp;
            }
            else
            {
                navActiveRequested = false;
                loopCount = 0;
                status = "Idle - Arrived at destination";
                state = NavState::Idle;
            }
        }
        else
        {
            currentStepIndex = nextIdx;
            IssueNavCommand(sortedWaypoints[nextIdx]);
            state = NavState::NavToWp;
        }
        break;
    }

    case NavState::Interrupted:
    {
        if (!navActiveRequested)
        {
            state = NavState::Idle;
            return;
        }

        InterruptResult ir = CheckInterrupts();
        if (ir.active)
        {
            m_interruptClearing = false;
            interruptReason = ir.reason;
            status = "Interrupted: " + ir.reason;
            return;
        }

        auto now = std::chrono::steady_clock::now();
        if (!m_interruptClearing)
        {
            m_interruptClearing = true;
            m_interruptClearTime = now;
            status = fmt::format("Interrupt cleared, resuming in {}s", m_interruptResumeDelay);
            return;
        }

        if (std::chrono::duration_cast<std::chrono::seconds>(now - m_interruptClearTime).count() >= m_interruptResumeDelay)
        {
            m_interruptClearing = false;
            interruptReason.clear();

            if (m_previousState == NavState::WpPause)
            {
                m_pauseStart = now;
                status = "Resuming waypoint pause";
                state = NavState::WpPause;
            }
            else
            {
                if (currentStepIndex >= 0 && currentStepIndex < static_cast<int>(sortedWaypoints.size()))
                {
                    IssueNavCommand(sortedWaypoints[currentStepIndex]);
                }
                state = NavState::NavToWp;
            }
        }
        break;
    }
    }
}

void MyPathsEngine::Pulse()
{
    if (GetGameState() != GAMESTATE_INGAME || !pLocalPlayer)
    {
        return;
    }

    if (autoRecord && !selectedPath.empty())
    {
        auto now = std::chrono::steady_clock::now();
        if (now - m_lastRecordTime > std::chrono::seconds(settings.recordDelay))
        {
            RecordWaypoint(selectedPath);
            m_lastRecordTime = now;
        }
    }

    if (navActiveRequested && !paused)
    {
        bool justInterrupted = false;
        if (settings.interruptsOn
            && (state == NavState::NavToWp || state == NavState::WpPause))
        {
            InterruptResult ir = CheckInterrupts();
            if (ir.active)
            {
                if (m_nav)
                {
                    m_nav->ExecuteNavCommand("stop log=off");
                }
                m_previousState = state;
                m_interruptResumeDelay = ir.isInvis ? settings.invisDelay : settings.interruptDelay;
                m_interruptClearing = false;
                interruptReason = ir.reason;
                status = "Interrupted: " + ir.reason;
                state = NavState::Interrupted;
                justInterrupted = true;
            }
        }

        if (!justInterrupted)
        {
            ProcessNavState();
        }
    }

    if (chainActive && !navActiveRequested && !chainWaitingZone && !paused)
    {
        AdvanceChain();
    }
}

void MyPathsEngine::PersistPath(const std::string& pathName)
{
    std::string zone = CurrentZone();
    WaypointList* wps = GetWaypoints(zone, pathName);
    if (wps && database)
    {
        database->SavePath(zone, pathName, *wps);
    }
}

void MyPathsEngine::RecordWaypoint(const std::string& pathName)
{
    if (!pLocalPlayer || pathName.empty())
    {
        return;
    }

    std::string zone = CurrentZone();
    WaypointList& wps = paths[zone][pathName];

    float curY = pLocalPlayer->Y;
    float curX = pLocalPlayer->X;
    float curZ = pLocalPlayer->Z;

    if (autoRecord && m_haveLastRecorded)
    {
        float dy = curY - m_lastRecY;
        float dx = curX - m_lastRecX;
        float distToLast = std::sqrt(dy * dy + dx * dx);
        if (distToLast < settings.recordMinDist)
        {
            return;
        }
    }

    if (!wps.empty())
    {
        const Waypoint& last = wps.back();
        if (last.y == curY && last.x == curX && last.z == curZ)
        {
            return;
        }
    }

    Waypoint wp;
    wp.step = static_cast<int>(wps.size()) + 1;
    wp.y = curY;
    wp.x = curX;
    wp.z = curZ;
    wps.push_back(wp);

    m_haveLastRecorded = true;
    m_lastRecY = curY;
    m_lastRecX = curX;

    PersistPath(pathName);

    if (autoRecord)
    {
        status = fmt::format("Recording: Waypoint #{} added", wp.step);
    }
}

void MyPathsEngine::RemoveWaypoint(const std::string& pathName, int step)
{
    std::string zone = CurrentZone();
    WaypointList* wps = GetWaypoints(zone, pathName);
    if (!wps)
    {
        return;
    }

    wps->erase(std::remove_if(wps->begin(), wps->end(),
        [step](const Waypoint& wp) { return wp.step == step; }), wps->end());

    std::sort(wps->begin(), wps->end(), [](const Waypoint& a, const Waypoint& b) { return a.step < b.step; });
    for (int i = 0; i < static_cast<int>(wps->size()); ++i)
    {
        (*wps)[i].step = i + 1;
    }

    PersistPath(pathName);
}

void MyPathsEngine::ClearPath(const std::string& pathName)
{
    std::string zone = CurrentZone();
    WaypointList* wps = GetWaypoints(zone, pathName);
    if (wps)
    {
        wps->clear();
    }
    if (database)
    {
        database->ClearWaypoints(zone, pathName);
    }
}

void MyPathsEngine::CreatePath(const std::string& pathName)
{
    if (pathName.empty())
    {
        return;
    }
    std::string zone = CurrentZone();
    paths[zone][pathName];
}

void MyPathsEngine::DeletePath(const std::string& pathName)
{
    std::string zone = CurrentZone();
    auto zit = paths.find(zone);
    if (zit != paths.end())
    {
        zit->second.erase(pathName);
    }
    if (database)
    {
        database->DeletePath(zone, pathName);
    }
}

void MyPathsEngine::CopyPath(const std::string& fromPath, const std::string& toPath)
{
    std::string zone = CurrentZone();
    WaypointList* src = GetWaypoints(zone, fromPath);
    if (!src || toPath.empty())
    {
        return;
    }

    WaypointList& dst = paths[zone][toPath];
    dst = *src;
    PersistPath(toPath);
}

void MyPathsEngine::UpdateWaypointToCurrentLoc(const std::string& pathName, int step)
{
    if (!pLocalPlayer)
    {
        return;
    }

    std::string zone = CurrentZone();
    WaypointList* wps = GetWaypoints(zone, pathName);
    if (!wps)
    {
        return;
    }

    for (Waypoint& wp : *wps)
    {
        if (wp.step == step)
        {
            wp.y = pLocalPlayer->Y;
            wp.x = pLocalPlayer->X;
            wp.z = pLocalPlayer->Z;
            break;
        }
    }

    PersistPath(pathName);
}

void MyPathsEngine::MoveWaypoint(const std::string& pathName, int step, int direction)
{
    std::string zone = CurrentZone();
    WaypointList* wps = GetWaypoints(zone, pathName);
    if (!wps || wps->size() < 2)
    {
        return;
    }

    std::sort(wps->begin(), wps->end(), [](const Waypoint& a, const Waypoint& b) { return a.step < b.step; });

    int idx = -1;
    for (int i = 0; i < static_cast<int>(wps->size()); ++i)
    {
        if ((*wps)[i].step == step)
        {
            idx = i;
            break;
        }
    }

    if (idx < 0)
    {
        return;
    }

    int swapIdx = idx + direction;
    if (swapIdx < 0 || swapIdx >= static_cast<int>(wps->size()))
    {
        return;
    }

    std::swap((*wps)[idx], (*wps)[swapIdx]);
    for (int i = 0; i < static_cast<int>(wps->size()); ++i)
    {
        (*wps)[i].step = i + 1;
    }

    PersistPath(pathName);
}

void MyPathsEngine::ApplyChainType(const std::string& type)
{
    doSingle = false;
    if (mq::ci_equals(type, "Loop"))
    {
        doLoop = true;
        doReverse = false;
        doPingPong = false;
    }
    else if (mq::ci_equals(type, "PingPong"))
    {
        doPingPong = true;
        doLoop = true;
        doReverse = false;
    }
    else if (mq::ci_equals(type, "Reverse"))
    {
        doReverse = true;
        doLoop = false;
        doPingPong = false;
    }
    else
    {
        doLoop = false;
        doReverse = false;
        doPingPong = false;
    }
}

void MyPathsEngine::StartChainEntryNav(const ChainEntry& entry)
{
    WaypointList* wps = GetWaypoints(CurrentZone(), entry.path);
    if (!wps || wps->empty())
    {
        mypaths::Output(fmt::format("\ar[MyPaths]\ax Chain entry '{}' has no waypoints here. Stopping chain.", entry.path));
        chainActive = false;
        chainWaitingZone = false;
        navActiveRequested = false;
        state = NavState::Idle;
        status = "Chain stopped: no waypoints";
        return;
    }

    selectedPath = entry.path;
    navZone = CurrentZone();
    ApplyChainType(entry.type);

    sortedWaypoints = BuildSortedWaypoints(entry.path, doReverse);
    currentStepIndex = 0;
    navActiveRequested = true;
    paused = false;
    loopCount = 0;
    chainWaitingZone = false;
    m_pathStartTime = std::chrono::steady_clock::now();
    state = NavState::NavStarting;
    status = fmt::format("Chain: navigating '{}'", entry.path);
}

void MyPathsEngine::StartChain()
{
    if (!IsNavReady(true))
    {
        return;
    }
    if (chain.empty())
    {
        mypaths::Output("\ar[MyPaths]\ax Chain is empty.");
        return;
    }

    chainActive = true;
    chainWaitingZone = false;
    curChainIndex = 0;

    const ChainEntry& first = chain[0];
    if (mq::ci_equals(first.zone, CurrentZone()))
    {
        StartChainEntryNav(first);
    }
    else
    {
        navActiveRequested = false;
        chainWaitingZone = true;
        status = "Chain: waiting to zone: " + first.zone;
    }

    mypaths::Output(fmt::format("\ag[MyPaths]\ax Chain started ({} entries).", chain.size()));
}

void MyPathsEngine::AdvanceChain()
{
    int next = curChainIndex + 1;

    if (next < static_cast<int>(chain.size()))
    {
        curChainIndex = next;
        if (mq::ci_equals(chain[next].zone, CurrentZone()))
        {
            StartChainEntryNav(chain[next]);
        }
        else
        {
            chainWaitingZone = true;
            status = "Chain: waiting to zone: " + chain[next].zone;
        }
        return;
    }

    if (chainLoop && !chain.empty())
    {
        curChainIndex = 0;
        if (mq::ci_equals(chain[0].zone, CurrentZone()))
        {
            StartChainEntryNav(chain[0]);
        }
        else
        {
            chainWaitingZone = true;
            status = "Chain: waiting to zone: " + chain[0].zone;
        }
        return;
    }

    chainActive = false;
    status = "Idle - Chain complete";
}

void MyPathsEngine::OnZoneEnter()
{
    if (chainActive)
    {
        if (m_nav)
        {
            m_nav->ExecuteNavCommand("stop log=off");
        }
        navActiveRequested = false;
        chainWaitingZone = true;
        state = NavState::Idle;
        status = "Zoning...";
    }
    else
    {
        StopNav();
    }
}

void MyPathsEngine::OnZoneChanged()
{
    if (!chainActive || chain.empty())
    {
        return;
    }

    std::string zone = CurrentZone();
    int n = static_cast<int>(chain.size());
    int limit = chainLoop ? n : (n - curChainIndex);

    for (int off = 0; off < limit; ++off)
    {
        int idx = (curChainIndex + off) % n;
        if (mq::ci_equals(chain[idx].zone, zone))
        {
            curChainIndex = idx;
            chainWaitingZone = false;
            StartChainEntryNav(chain[idx]);
            return;
        }
    }

    chainWaitingZone = true;
    status = "Chain: waiting to zone";
}

void MyPathsEngine::AddToChain(const std::string& zone, const std::string& path, const std::string& type)
{
    if (path.empty())
    {
        return;
    }
    ChainEntry e;
    e.zone = zone.empty() ? CurrentZone() : zone;
    e.path = path;
    e.type = type.empty() ? "Normal" : type;
    chain.push_back(e);
}

void MyPathsEngine::ClearChain()
{
    chain.clear();
    chainActive = false;
    chainWaitingZone = false;
    curChainIndex = 0;
}

void MyPathsEngine::RemoveChainEntry(int index)
{
    if (index >= 0 && index < static_cast<int>(chain.size()))
    {
        chain.erase(chain.begin() + index);
        if (curChainIndex >= static_cast<int>(chain.size()))
        {
            curChainIndex = chain.empty() ? 0 : static_cast<int>(chain.size()) - 1;
        }
    }
}

void MyPathsEngine::SetChainType(int index, const std::string& type)
{
    if (index >= 0 && index < static_cast<int>(chain.size()))
    {
        chain[index].type = type;
    }
}

void MyPathsEngine::MoveChainEntry(int index, int direction)
{
    int swap = index + direction;
    if (index < 0 || index >= static_cast<int>(chain.size())
        || swap < 0 || swap >= static_cast<int>(chain.size()))
    {
        return;
    }
    std::swap(chain[index], chain[swap]);
}

void MyPathsEngine::LoadChains()
{
    if (database)
    {
        database->LoadAllChains(savedChains);
    }
}

void MyPathsEngine::SaveChainAs(const std::string& name)
{
    if (name.empty() || chain.empty() || !database)
    {
        return;
    }
    database->SaveChain(name, chain);
    savedChains[name] = chain;
}

void MyPathsEngine::LoadSavedChain(const std::string& name)
{
    auto it = savedChains.find(name);
    if (it != savedChains.end())
    {
        chain = it->second;
        chainActive = false;
        chainWaitingZone = false;
        curChainIndex = 0;
    }
}

void MyPathsEngine::DeleteSavedChain(const std::string& name)
{
    if (database)
    {
        database->DeleteSavedChain(name);
    }
    savedChains.erase(name);
}

void MyPathsEngine::ImportLuaChains(const std::string& luaPath)
{
    if (!database || !std::filesystem::exists(luaPath))
    {
        return;
    }

    std::ifstream in(luaPath);
    if (!in.is_open())
    {
        return;
    }

    std::map<std::string, std::map<int, ChainEntry>> parsed;
    std::string curChain;
    int curIdx = 0;
    ChainEntry curEntry;
    int depth = 0;

    std::string raw;
    while (std::getline(in, raw))
    {
        std::string line = raw;
        mq::trim(line);
        if (line.empty())
        {
            continue;
        }

        bool opens = line.find('{') != std::string::npos;
        bool closes = line.find('}') != std::string::npos;

        if (opens && !closes)
        {
            if (depth == 1)
            {
                size_t a = line.find("['");
                size_t b = (a != std::string::npos) ? line.find("']", a + 2) : std::string::npos;
                if (a != std::string::npos && b != std::string::npos)
                {
                    curChain = line.substr(a + 2, b - (a + 2));
                    parsed[curChain];
                }
            }
            else if (depth == 2)
            {
                size_t a = line.find('[');
                size_t b = (a != std::string::npos) ? line.find(']', a + 1) : std::string::npos;
                curIdx = (a != std::string::npos && b != std::string::npos)
                    ? GetIntFromString(line.substr(a + 1, b - (a + 1)), 0) : 0;
                curEntry = ChainEntry{};
            }
            ++depth;
        }
        else if (closes && !opens)
        {
            if (depth == 3 && !curChain.empty())
            {
                parsed[curChain][curIdx] = curEntry;
            }
            --depth;
        }
        else if (depth == 3)
        {
            size_t a = line.find("['");
            size_t b = (a != std::string::npos) ? line.find("']", a + 2) : std::string::npos;
            if (a == std::string::npos || b == std::string::npos)
            {
                continue;
            }
            std::string field = line.substr(a + 2, b - (a + 2));

            size_t v1 = line.find('\'', b + 2);
            size_t v2 = line.rfind('\'');
            if (v1 == std::string::npos || v2 == std::string::npos || v2 <= v1)
            {
                continue;
            }
            std::string value = line.substr(v1 + 1, v2 - v1 - 1);

            if (mq::ci_equals(field, "Path"))
            {
                curEntry.path = value;
            }
            else if (mq::ci_equals(field, "Zone"))
            {
                curEntry.zone = value;
            }
            else if (mq::ci_equals(field, "Type"))
            {
                curEntry.type = value;
            }
        }
    }

    int imported = 0;
    for (auto& [name, idxMap] : parsed)
    {
        if (name.empty() || idxMap.empty())
        {
            continue;
        }

        ChainList list;
        for (auto& [idx, entry] : idxMap)
        {
            if (!entry.path.empty())
            {
                list.push_back(entry);
            }
        }

        if (!list.empty())
        {
            database->SaveChain(name, list);
            ++imported;
        }
    }

    if (imported > 0)
    {
        mypaths::Output(fmt::format("\ag[MyPaths]\ax Imported {} saved chain(s) from Lua MyPaths.", imported));
    }
}

int MyPathsEngine::ElapsedSeconds() const
{
    if (!navActiveRequested && !chainActive)
    {
        return 0;
    }
    auto elapsed = std::chrono::steady_clock::now() - m_pathStartTime;
    return static_cast<int>(std::chrono::duration_cast<std::chrono::seconds>(elapsed).count());
}
