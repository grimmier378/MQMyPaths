#pragma once

#include "MyPathsData.h"

#include <chrono>
#include <memory>
#include <string>

namespace nav { class NavAPI; }
class MyPathsDatabase;

struct InterruptResult
{
    bool        active = false;
    bool        isInvis = false;
    std::string reason;
};

class MyPathsEngine
{
public:
    void Initialize();
    void Shutdown();

    void LoadCharacterSettings();
    void SaveCharacterSettings();
    void UnloadCharacterSettings();

    void Pulse();

    bool RefreshNavApi();
    bool IsNavReady(bool warn);

    void StartPath(const std::string& pathName, bool loop, bool reverseDir, bool pingpong, bool single, bool startClosest);
    void StopNav();
    void PauseNav();
    void ResumeNav(int stepDelta);

    void RecordWaypoint(const std::string& pathName);
    void RemoveWaypoint(const std::string& pathName, int step);
    void ClearPath(const std::string& pathName);
    void CreatePath(const std::string& pathName);
    void DeletePath(const std::string& pathName);
    void CopyPath(const std::string& fromPath, const std::string& toPath);
    void UpdateWaypointToCurrentLoc(const std::string& pathName, int step);
    void MoveWaypoint(const std::string& pathName, int step, int direction);
    void PersistPath(const std::string& pathName);

    std::string  CurrentZone() const;
    WaypointList* GetWaypoints(const std::string& zone, const std::string& pathName);
    void         ReloadPaths();

    void LoadChains();
    void StartChain();
    void AddToChain(const std::string& zone, const std::string& path, const std::string& type);
    void ClearChain();
    void RemoveChainEntry(int index);
    void SetChainType(int index, const std::string& type);
    void MoveChainEntry(int index, int direction);
    void SaveChainAs(const std::string& name);
    void LoadSavedChain(const std::string& name);
    void DeleteSavedChain(const std::string& name);
    void OnZoneEnter();
    void OnZoneChanged();

    int  ElapsedSeconds() const;

    ZonePathMap                      paths;
    MyPathsSettings                  settings;
    std::unique_ptr<MyPathsDatabase> database;

    std::string charName;
    std::string serverName;
    std::string dbPath;

    NavState    state = NavState::Idle;
    bool        navActiveRequested = false;
    bool        paused = false;
    bool        autoRecord = false;

    bool        doLoop = false;
    bool        doReverse = false;
    bool        doPingPong = false;
    bool        doSingle = false;

    std::string  selectedPath;
    std::string  navZone;
    WaypointList sortedWaypoints;
    int          currentStepIndex = 0;
    int          loopCount = 0;
    std::string  status = "Idle";
    std::string  interruptReason;

    ChainList                          chain;
    std::map<std::string, ChainList>   savedChains;
    bool                               chainActive = false;
    int                                curChainIndex = 0;
    bool                               chainLoop = false;
    bool                               chainWaitingZone = false;

    bool         showMainWindow = false;
    bool         m_lastSavedShowMain = false;

    bool         m_navLoaded = false;

private:
    void  ProcessNavState();
    void  IssueNavCommand(const Waypoint& wp);
    float DistanceToWp(const Waypoint& wp) const;
    int   FindClosestWaypointIndex(const WaypointList& wps) const;
    WaypointList BuildSortedWaypoints(const std::string& pathName, bool reverseDir) const;
    void  ToggleDoor();

    void  ApplyChainType(const std::string& type);
    void  StartChainEntryNav(const ChainEntry& entry);
    void  AdvanceChain();
    void  ImportLuaChains(const std::string& luaPath);

    InterruptResult CheckInterrupts() const;
    int             CountHostileXTargets() const;
    bool            EvalBool(const char* tlo) const;
    int             EvalInt(const char* tlo) const;
    std::string     EvalStr(const char* tlo) const;

    nav::NavAPI* m_nav = nullptr;

    std::chrono::steady_clock::time_point m_lastRecordTime{};
    std::chrono::steady_clock::time_point m_pauseStart{};
    std::chrono::steady_clock::time_point m_lastIssueTime{};
    std::chrono::steady_clock::time_point m_pathStartTime{};
    int m_pauseSeconds = 0;

    NavState m_previousState = NavState::Idle;
    std::chrono::steady_clock::time_point m_interruptClearTime{};
    bool m_interruptClearing = false;
    int  m_interruptResumeDelay = 0;

    bool  m_haveLastRecorded = false;
    float m_lastRecY = 0.0f;
    float m_lastRecX = 0.0f;
};

extern MyPathsEngine* g_pathsEngine;
