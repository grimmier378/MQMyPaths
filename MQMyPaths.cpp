#include <mq/Plugin.h>
#include "mq/base/String.h"

#include "MyPathsEngine.h"
#include "MyPathsDatabase.h"
#include "MyPathsRenderer.h"
#include "ChatBridge.h"

#include <chrono>

PreSetup("MQMyPaths");
PLUGIN_VERSION(0.1);

static MyPathsRenderer s_renderer;

static void PrintHelp()
{
    mypaths::Output("\ay[MyPaths]\ax commands:");
    mypaths::Output("  /mypaths show                         - toggle the window");
    mypaths::Output("  /mypaths go [mode] [path]             - start nav (mode: start|loop|rloop|reverse|pingpong|closest|rclosest)");
    mypaths::Output("  /mypaths stop                         - stop navigation");
    mypaths::Output("  /mypaths pause | resume [next|back]   - pause / resume navigation");
    mypaths::Output("  /mypaths list [zone|zones]            - list paths");
    mypaths::Output("  /mypaths gpause <seconds>             - set global waypoint pause");
    mypaths::Output("  /mypaths dointerrupts on|off          - master interrupt toggle");
    mypaths::Output("  /mypaths combat on|off                - toggle stop-for-combat");
    mypaths::Output("  /mypaths xtarg on|off                 - toggle stop-for-xtarget");
    mypaths::Output("  /mypaths chainadd <type> [zone] <path> - add a path to the chain");
    mypaths::Output("  /mypaths chainstart | chainclear | chainloop");
    mypaths::Output("  /mypaths chainsave <name> | chainload <name>");
    mypaths::Output("  /mypaths reload                       - reload paths from database");
    mypaths::Output("  /mypaths debug                        - print current nav status");
}

static bool ParseOnOff(const char* arg, bool current)
{
    if (ci_equals(arg, "on"))
    {
        return true;
    }
    if (ci_equals(arg, "off"))
    {
        return false;
    }
    return !current;
}

static void MyPathsCommand(PlayerClient*, const char* szLine)
{
    if (!g_pathsEngine)
    {
        return;
    }

    char arg[MAX_STRING] = {};
    GetArg(arg, szLine, 1);

    if (arg[0] == '\0' || ci_equals(arg, "show"))
    {
        g_pathsEngine->showMainWindow = !g_pathsEngine->showMainWindow;
        return;
    }

    if (ci_equals(arg, "help"))
    {
        PrintHelp();
        return;
    }

    if (ci_equals(arg, "stop"))
    {
        g_pathsEngine->StopNav();
        mypaths::Output("\ay[MyPaths]\ax Navigation stopped.");
        return;
    }

    if (ci_equals(arg, "pause"))
    {
        g_pathsEngine->PauseNav();
        return;
    }

    if (ci_equals(arg, "resume"))
    {
        char dir[MAX_STRING] = {};
        GetArg(dir, szLine, 2);
        if (ci_equals(dir, "next"))
        {
            g_pathsEngine->ResumeNav(1);
        }
        else if (ci_equals(dir, "back"))
        {
            g_pathsEngine->ResumeNav(-1);
        }
        else
        {
            g_pathsEngine->ResumeNav(0);
        }
        return;
    }

    if (ci_equals(arg, "reload"))
    {
        g_pathsEngine->ReloadPaths();
        mypaths::Output("\ay[MyPaths]\ax Paths reloaded from database.");
        return;
    }

    if (ci_equals(arg, "debug"))
    {
        mypaths::Output(fmt::format("\ay[MyPaths]\ax Status: {} | Path: {} | Nav: {}",
            g_pathsEngine->status,
            g_pathsEngine->selectedPath.empty() ? "<none>" : g_pathsEngine->selectedPath,
            g_pathsEngine->navActiveRequested ? "active" : "idle"));
        return;
    }

    if (ci_equals(arg, "gpause"))
    {
        char val[MAX_STRING] = {};
        GetArg(val, szLine, 2);
        if (val[0] != '\0')
        {
            g_pathsEngine->settings.pauseStops = GetIntFromString(val, g_pathsEngine->settings.pauseStops);
            g_pathsEngine->SaveCharacterSettings();
            mypaths::Output(fmt::format("\ay[MyPaths]\ax Global waypoint pause set to {} seconds.", g_pathsEngine->settings.pauseStops));
        }
        return;
    }

    if (ci_equals(arg, "dointerrupts"))
    {
        char val[MAX_STRING] = {};
        GetArg(val, szLine, 2);
        g_pathsEngine->settings.interruptsOn = ParseOnOff(val, g_pathsEngine->settings.interruptsOn);
        g_pathsEngine->SaveCharacterSettings();
        mypaths::Output(fmt::format("\ay[MyPaths]\ax Interrupts: {}", g_pathsEngine->settings.interruptsOn ? "\agON" : "\arOFF"));
        return;
    }

    if (ci_equals(arg, "combat"))
    {
        char val[MAX_STRING] = {};
        GetArg(val, szLine, 2);
        g_pathsEngine->settings.stopForCombat = ParseOnOff(val, g_pathsEngine->settings.stopForCombat);
        g_pathsEngine->SaveCharacterSettings();
        mypaths::Output(fmt::format("\ay[MyPaths]\ax Stop for combat: {}", g_pathsEngine->settings.stopForCombat ? "\agON" : "\arOFF"));
        return;
    }

    if (ci_equals(arg, "xtarg"))
    {
        char val[MAX_STRING] = {};
        GetArg(val, szLine, 2);
        g_pathsEngine->settings.stopForXtarget = ParseOnOff(val, g_pathsEngine->settings.stopForXtarget);
        g_pathsEngine->SaveCharacterSettings();
        mypaths::Output(fmt::format("\ay[MyPaths]\ax Stop for xtarget: {}", g_pathsEngine->settings.stopForXtarget ? "\agON" : "\arOFF"));
        return;
    }

    if (ci_equals(arg, "chainadd"))
    {
        char typeArg[MAX_STRING] = {}, a3[MAX_STRING] = {}, a4[MAX_STRING] = {};
        GetArg(typeArg, szLine, 2);
        GetArg(a3, szLine, 3);
        GetArg(a4, szLine, 4);

        std::string type = "Normal";
        if (ci_equals(typeArg, "loop"))
        {
            type = "Loop";
        }
        else if (ci_equals(typeArg, "reverse"))
        {
            type = "Reverse";
        }
        else if (ci_equals(typeArg, "pingpong"))
        {
            type = "PingPong";
        }

        std::string zone, path;
        if (a4[0] != '\0')
        {
            zone = a3;
            path = a4;
        }
        else
        {
            zone = g_pathsEngine->CurrentZone();
            path = a3;
        }

        if (path.empty())
        {
            mypaths::Output("\ay[MyPaths]\ax Usage: /mypaths chainadd <normal|loop|reverse|pingpong> [zone] <path>");
            return;
        }

        g_pathsEngine->AddToChain(zone, path, type);
        mypaths::Output(fmt::format("\ay[MyPaths]\ax Added {}:{} ({}) to chain.", zone, path, type));
        return;
    }

    if (ci_equals(arg, "chainclear"))
    {
        g_pathsEngine->ClearChain();
        mypaths::Output("\ay[MyPaths]\ax Chain cleared.");
        return;
    }

    if (ci_equals(arg, "chainloop"))
    {
        g_pathsEngine->chainLoop = !g_pathsEngine->chainLoop;
        mypaths::Output(fmt::format("\ay[MyPaths]\ax Chain loop: {}", g_pathsEngine->chainLoop ? "\agON" : "\arOFF"));
        return;
    }

    if (ci_equals(arg, "chainstart"))
    {
        g_pathsEngine->StartChain();
        return;
    }

    if (ci_equals(arg, "chainsave"))
    {
        char name[MAX_STRING] = {};
        GetArg(name, szLine, 2);
        if (name[0] != '\0')
        {
            g_pathsEngine->SaveChainAs(name);
            mypaths::Output(fmt::format("\ay[MyPaths]\ax Saved chain '{}'.", name));
        }
        return;
    }

    if (ci_equals(arg, "chainload"))
    {
        char name[MAX_STRING] = {};
        GetArg(name, szLine, 2);
        if (name[0] != '\0')
        {
            g_pathsEngine->LoadSavedChain(name);
            mypaths::Output(fmt::format("\ay[MyPaths]\ax Loaded chain '{}'.", name));
        }
        return;
    }

    if (ci_equals(arg, "list"))
    {
        char zoneArg[MAX_STRING] = {};
        GetArg(zoneArg, szLine, 2);

        if (zoneArg[0] == '\0' || ci_equals(zoneArg, "zones"))
        {
            mypaths::Output("\ay[MyPaths]\ax Zones with paths:");
            for (const auto& [zone, pathMap] : g_pathsEngine->paths)
            {
                if (!zone.empty() && !pathMap.empty())
                {
                    mypaths::Output(fmt::format("  \at{}\ax ({} paths)", zone, pathMap.size()));
                }
            }
            return;
        }

        std::string lookup = ci_equals(zoneArg, "here") ? g_pathsEngine->CurrentZone() : std::string(zoneArg);
        auto zit = g_pathsEngine->paths.find(lookup);
        if (zit == g_pathsEngine->paths.end() || zit->second.empty())
        {
            mypaths::Output(fmt::format("\ay[MyPaths]\ax No paths found in zone '{}'.", lookup));
            return;
        }
        mypaths::Output(fmt::format("\ay[MyPaths]\ax Paths in '{}':", lookup));
        for (const auto& [name, wps] : zit->second)
        {
            mypaths::Output(fmt::format("  \ag{}\ax ({} waypoints)", name, wps.size()));
        }
        return;
    }

    if (ci_equals(arg, "go"))
    {
        char mode[MAX_STRING] = {};
        char path[MAX_STRING] = {};
        GetArg(mode, szLine, 2);
        GetArg(path, szLine, 3);

        std::string pathName = (path[0] != '\0') ? std::string(path) : g_pathsEngine->selectedPath;
        if (pathName.empty())
        {
            mypaths::Output("\ar[MyPaths]\ax No path specified and none selected.");
            return;
        }

        bool loop = false, reverse = false, pingpong = false, single = false, closest = false;
        if (ci_equals(mode, "loop"))
        {
            loop = true;
        }
        else if (ci_equals(mode, "rloop"))
        {
            loop = true;
            reverse = true;
        }
        else if (ci_equals(mode, "reverse"))
        {
            reverse = true;
        }
        else if (ci_equals(mode, "pingpong"))
        {
            pingpong = true;
        }
        else if (ci_equals(mode, "closest"))
        {
            closest = true;
        }
        else if (ci_equals(mode, "rclosest"))
        {
            closest = true;
            reverse = true;
        }
        else if (mode[0] != '\0' && !ci_equals(mode, "start"))
        {
            pathName = mode;
        }

        g_pathsEngine->StartPath(pathName, loop, reverse, pingpong, single, closest);
        return;
    }

    mypaths::Output(fmt::format("\ar[MyPaths]\ax Unknown command: {}. Try /mypaths help", arg));
}

PLUGIN_API void InitializePlugin()
{
    DebugSpewAlways("MQMyPaths::Initializing version %f", MQ2Version);

    g_pathsEngine = new MyPathsEngine();
    g_pathsEngine->Initialize();

    AddCommand("/mypaths", MyPathsCommand);
    AddSettingsPanel("plugins/MyPaths", []() { if (g_pathsEngine) s_renderer.RenderSettingsPanel(*g_pathsEngine); });

    if (!g_pathsEngine->m_navLoaded)
    {
        mypaths::Output("\ay[MyPaths]\ax MQ2Nav is not loaded. Path editing works, but you must load MQ2Nav to navigate.");
    }
}

PLUGIN_API void ShutdownPlugin()
{
    DebugSpewAlways("MQMyPaths::Shutting down");

    RemoveSettingsPanel("plugins/MyPaths");
    RemoveCommand("/mypaths");

    if (g_pathsEngine)
    {
        g_pathsEngine->Shutdown();
        delete g_pathsEngine;
        g_pathsEngine = nullptr;
    }
}

PLUGIN_API void SetGameState(int GameState)
{
    if (!g_pathsEngine)
    {
        return;
    }

    if (GameState == GAMESTATE_INGAME)
    {
        g_pathsEngine->LoadCharacterSettings();
    }
    else if (GameState == GAMESTATE_CHARSELECT)
    {
        g_pathsEngine->UnloadCharacterSettings();
    }
}

PLUGIN_API void OnBeginZone()
{
    if (g_pathsEngine)
    {
        g_pathsEngine->OnZoneEnter();
    }
}

PLUGIN_API void OnZoned()
{
    if (g_pathsEngine)
    {
        g_pathsEngine->OnZoneChanged();
    }
}

PLUGIN_API void OnPulse()
{
    if (!g_pathsEngine)
    {
        return;
    }

    static std::chrono::steady_clock::time_point navTimer = std::chrono::steady_clock::now();
    static std::chrono::steady_clock::time_point saveTimer = std::chrono::steady_clock::now();

    auto now = std::chrono::steady_clock::now();

    if (now >= navTimer)
    {
        navTimer = now + std::chrono::milliseconds(100);
        g_pathsEngine->Pulse();
    }

    if (now >= saveTimer)
    {
        saveTimer = now + std::chrono::milliseconds(500);
        if (!g_pathsEngine->charName.empty()
            && g_pathsEngine->m_lastSavedShowMain != g_pathsEngine->showMainWindow)
        {
            g_pathsEngine->SaveCharacterSettings();
        }
    }
}

PLUGIN_API void OnUpdateImGui()
{
    if (g_pathsEngine && GetGameState() == GAMESTATE_INGAME)
    {
        s_renderer.RenderMainWindow(*g_pathsEngine);
        if (g_pathsEngine->settings.showStatusWindow)
        {
            s_renderer.RenderStatusWindow(*g_pathsEngine);
        }
    }
}

PLUGIN_API void OnLoadPlugin(const char* Name)
{
    if (g_pathsEngine)
    {
        g_pathsEngine->RefreshNavApi();
    }
}

PLUGIN_API void OnUnloadPlugin(const char* Name)
{
    if (g_pathsEngine)
    {
        g_pathsEngine->RefreshNavApi();
    }
}
